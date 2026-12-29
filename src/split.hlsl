// The interface apart from the battlefield. cleanImage is the game picture
// just before its interface was painted, liveImage or image the final one.
// The game blends in display code values, so all of this happens there.
Texture2D cleanImage : register(t10);
float3 toCode(float3 c) {
    c=saturate(c);
    return c<=.0031308?12.92*c:1.055*pow(max(c,1e-6),1/2.4)-.055;
}
float3 fromCode(float3 c) {
    c=saturate(c);
    return c<=.04045?c/12.92:pow((c+.055)/1.055,2.4);
}
// Distance in pixels outside the nearest panel, with some room for glows,
// chains and icons that reach beyond the reported box.
float plateOutside(float2 p,bool shown) {
    float best=1e6;
    [unroll] for(int i=0;i<8;i++) {
        float4 b=shown?regions[i]:previous[i];
        float2 d=max(b.xy-p,p-b.zw)*surface.xy;
        best=min(best,max(d.x,d.y));
    }
    return best-surface.y*.016;
}
float3 splitPanels(float3 scene,float2 flat) {
    // Find the panel shown here and the same place in the game's picture. In a
    // battle both are equal. The campaign panels can be moved and sized.
    float best=1e6;float2 at=flat;
    [unroll] for(int i=0;i<8;i++) {
        float4 s=shown[i],b=regions[i];
        float2 d=max(s.xy-flat,flat-s.zw)*surface.xy;
        float e=max(d.x,d.y);
        if(e<best) {best=e;at=b.xy+(flat-s.xy)*(b.zw-b.xy)/(s.zw-s.xy);}
    }
    best-=surface.y*.016;
    [branch] if(all(at>=0) && all(at<=1)) {
        float inside=tipGone(at)?0:1-smoothstep(-2,0,best);
        [branch] if(inside>0) {
            float3 full=toCode(liveImage.SampleLevel(linearClamp,at,0).rgb);
            float3 bare=toCode(cleanImage.SampleLevel(linearClamp,at,0).rgb);
            float cover=panelMask.SampleLevel(linearClamp,at,0);
            // Swap the battlefield seen through the interface for the one
            // that belongs behind it in this eye at this moment.
            float3 mixed=full+(1-cover)*(toCode(scene)-bare);
            scene=lerp(scene,fromCode(mixed),inside);
        }
    }
    return cardTools(scene,flat);
}
// How opaque is the interface? One picture only gives a lower limit. Two
// pictures tell: the game image comes from alternating eyes, so the clean
// battlefield behind a panel changes, and the final image follows it only as
// far as the panel is clear. Where nothing changes behind it the last answer
// stays, and does not matter either.
Texture2D pastFull : register(t11);
Texture2D pastBare : register(t12);
float SplitAlphaPS(Vertex v) : SV_Target {
    [branch] if(plateOutside(v.uv,false)>0) return 0;
    int3 at=int3(v.pos.xy,0);
    float3 full=toCode(image.Load(at).rgb),c=toCode(cleanImage.Load(at).rgb),d=full-c;
    float3 need=d>0?d/max(1-c,.004):-d/max(c,.004);
    float changed=max(abs(d.r),max(abs(d.g),abs(d.b)));
    float least=changed<.007?0:saturate(max(need.r,max(need.g,need.b))-.006/max(.05,max(c.r,max(c.g,c.b))));
    float cover=panelMask.Load(at);
    [branch] if(surface.z>0) {
        float3 moved=c-toCode(pastBare.Load(at).rgb),followed=full-toCode(pastFull.Load(at).rgb);
        float size=dot(moved,moved);
        float seen=saturate(1-dot(moved,followed)/max(size,1e-5));
        cover=lerp(cover,seen,.7*smoothstep(.0012,.012,size));
    }
    // No change here or beside it means that nothing is painted any more.
    float near=changed;
    [unroll] for(int i=0;i<4;++i) {
        int3 o=at+int3(i<2?i*4-2:0,i<2?0:i*4-10,0);
        float3 e=abs(toCode(cleanImage.Load(o).rgb)-toCode(image.Load(o).rgb));
        near=max(near,max(e.r,max(e.g,e.b)));
    }
    if(near<.007) cover*=.5;
    return max(least,cover);
}
// Does the copy show this battlefield without its interface? r,g: samples
// away from the panels and how many are identical. b,a: samples on the panels
// and how many were painted over.
float4 SplitCheckPS(Vertex v) : SV_Target {
    float2 t=1/surface.xy;
    float3 d=0;
    [unroll] for(int i=0;i<4;++i) {
        float2 p=v.uv+t*float2((i&1)?2:-2,(i&2)?2:-2);
        d+=abs(toCode(image.SampleLevel(linearClamp,p,0).rgb)-toCode(cleanImage.SampleLevel(linearClamp,p,0).rgb));
    }
    float m=max(d.r,max(d.g,d.b))*.25;
    bool panelHere=plateOutside(v.uv,false)<=0;
    return panelHere?float4(0,0,1,m>.025):float4(1,m<.012,0,0);
}
