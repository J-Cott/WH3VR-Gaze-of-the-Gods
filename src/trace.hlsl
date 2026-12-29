// Where does the laser meet the map? One pixel, worked out on the depth of the
// picture that is on show. Both lines are in the units of that picture: a and b
// give its place across and up, how deep in the picture it is, and, in w, that
// depth in the game's own metres, all at a distance t along the laser.
cbuffer Ray : register(b0) {
    float4 a,b;
    float4 range; // first and last t, growth per step, usable
    float4 lens;  // clip depth scale and offset, size of the depth texture
};
Texture2D<float> sceneDepth : register(t1);
static const int steps=220;
// x: 1/distance of the laser, y: of the surface in the picture there, z: seen
float3 look(float t) {
    float4 q=a+b*t;
    if(q.z<=1e-4 || q.w<=1e-4) return 0;
    float2 ndc=q.xy/q.z;
    if(any(abs(ndc)>=1)) return 0;
    int2 at=int2(clamp((.5+float2(.5,-.5)*ndc)*lens.zw,0,lens.zw-1));
    return float3(1/q.w,max(0,(sceneDepth.Load(int3(at,0))-lens.x)/lens.y),1);
}
// x: distance along the laser. y: 1 on a surface, 2 on the edge of something
// which hides the rest, 0 nowhere. z: the distance to what lies straight along
// the same direction from the eye itself, or 0.
float4 TracePS() : SV_Target {
    float4 result=0;
    float t=range.x,before=t;
    bool front=false;
    [loop] for(int i=0;i<steps && result.y!=1;++i) {
        float3 s=look(t);
        if(s.z==0) front=false;
        else if(s.y<s.x) front=true;
        else if(front) {
            // In front one step ago and behind now. Close in on the place.
            float near=before,far=t;
            [loop] for(int k=0;k<12;++k) {
                float middle=.5*(near+far);
                float3 m=look(middle);
                if(m.y<m.x) near=middle; else far=middle;
            }
            float3 on=look(far);
            // On open ground both now agree. At the edge of a hill they do
            // not: the laser passes behind it. Follow it to what lies beyond.
            if(on.y<on.x*1.02) result=float4(far,1,0,0);
            else if(result.y==0) result=float4(far,2,0,0);
            front=false;
        }
        before=t;t*=range.z;
        if(t>range.y) break;
    }
    if(b.z>1e-4 && b.w>1e-4 && all(abs(b.xy/b.z)<1)) {
        int2 at=int2(clamp((.5+float2(.5,-.5)*b.xy/b.z)*lens.zw,0,lens.zw-1));
        float w=(sceneDepth.Load(int3(at,0))-lens.x)/lens.y;
        if(w>1e-5) result.z=1/(w*b.w);
    }
    return result;
}
// How much of the interface is painted in one of 240 by 135 cells, given its
// cover for every pixel of the picture.
float PaintPS(float4 pos : SV_Position) : SV_Target {
    uint w,h;
    sceneDepth.GetDimensions(w,h);
    float2 cell=float2(w,h)/float2(240,135),from=floor(pos.xy)*cell;
    float most=0;
    [loop] for(int i=0;i<64;++i) most=max(most,sceneDepth.Load(int3(from+(float2(i&7,i>>3)+.5)*cell*.125,0)));
    return most;
}
