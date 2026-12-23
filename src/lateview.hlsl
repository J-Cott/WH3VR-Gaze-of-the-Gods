// Rotate the scene about the actual camera origin. Keep perspective, jitter,
// near/far planes and all non-camera data. Only the private working copy is written.
cbuffer Original : register(b0) {float4 rows[66];}
cbuffer Target : register(b1) {float4 aim; float4 lens;}
RWBuffer<float4> result : register(u0);

[numthreads(1,1,1)]
void CS() {
    [loop] for(uint k=0;k<66;++k) result[k]=rows[k];
    float4 x=rows[10]*lens.x, y=rows[11]*lens.y, z=rows[13];
    float3 f=aim.xyz;
    if(!(abs(dot(x.xyz,x.xyz)-1)<.015 && abs(dot(y.xyz,y.xyz)-1)<.015 &&
         abs(dot(z.xyz,z.xyz)-1)<.002 && abs(dot(x.xyz,y.xyz))<.003 &&
         abs(dot(x.xyz,z.xyz))<.008 && abs(dot(y.xyz,z.xyz))<.008 &&
         abs(z.y)<.999 && abs(f.y)<.999 && dot(z.xyz,f)>.9848 &&
         abs(dot(f,f)-1)<.001)) return;

    // Keep the scene upright and let XR handle head roll.
    float3 a=normalize(z.xyz);
    float3 r=normalize(float3(a.z,0,-a.x)), u=cross(a,r);
    float3 nr=normalize(float3(f.z,0,-f.x)), nu=cross(f,nr);
    float3x3 before=float3x3(r,u,a), after=float3x3(nr,nu,f);
    float3x3 rot=mul(transpose(after),before);
    float3 cyz=cross(y.xyz,z.xyz);
    float3 centre=-(x.w*cyz+y.w*cross(z.xyz,x.xyz)+z.w*cross(x.xyz,y.xyz))/dot(x.xyz,cyz);
    if(!all(abs(centre)<100000)) return;
    // Update the rigid view only if its orientation and translation match.
    bool rigid=abs(dot(rows[2].xyz,a))>.9999 && abs(dot(rows[0].xyz,r))>.9999 &&
               abs(dot(rows[1].xyz,u))>.9999 &&
               abs(dot(rows[0],float4(centre,1)))<.02 &&
               abs(dot(rows[1],float4(centre,1)))<.02 &&
               abs(dot(rows[2],float4(centre,1)))<.02;
    [unroll] for(int i=0;i<4;i++) {
        float4 p=rows[10+i];
        float3 q=mul(rot,p.xyz);
        result[10+i]=float4(q,p.w+dot(p.xyz-q,centre));
        if(rigid && i<3) {
            p=rows[i];
            q=mul(rot,p.xyz);
            result[i]=float4(q,p.w+dot(p.xyz-q,centre));
        }
    }
}
