// The controllers and the skeletal hands. Compact vertices, one matrix per
// instance, drawn with each eye's own unmodified pose.
cbuffer EyeData : register(b0) {
    float4 eyePos,eyeRight,eyeUp,eyeForward,frustum; // eyePos.w is a slow clock in seconds
};
Texture2D<float> letters : register(t0);
SamplerState smooth : register(s0);
struct Point {
    float4 place : POSITION;    // quarter metres
    float4 normal : NORMAL;     // w holds an unsigned shade
    float2 extra : TEXCOORD0;   // letters, or occlusion and stain
    float4 x : LIMB0;
    float4 y : LIMB1;
    float4 z : LIMB2;
    float4 tint : LIMB3;        // glow colour and its strength, or fade and opacity
};
struct Surface {
    float4 pos : SV_Position;
    float3 normal : NORMAL;
    float3 toEye : TEXCOORD0;
    float2 extra : TEXCOORD1;
    float3 local : TEXCOORD2;
    float shade : TEXCOORD3;
    nointerpolation float4 tint : COLOR;
};
Surface VS(Point v) {
    float4 p=float4(v.place.xyz*.25,1);
    float3 world=float3(dot(v.x,p),dot(v.y,p),dot(v.z,p));
    float3 delta=world-eyePos.xyz;
    float z=dot(delta,eyeForward.xyz);
    float2 xy=float2(dot(delta,eyeRight.xyz),dot(delta,eyeUp.xyz));
    Surface o;
    o.pos=float4((2*xy-z*(frustum.xw+frustum.yz))/(frustum.yz-frustum.xw),z-.042,z);
    o.normal=float3(dot(v.x.xyz,v.normal.xyz),dot(v.y.xyz,v.normal.xyz),dot(v.z.xyz,v.normal.xyz));
    o.toEye=-delta;o.extra=v.extra*(32767./8192);o.local=p.xyz;
    float s=round(v.normal.w*127);
    o.shade=(s<0?s+256:s)/255;
    o.tint=v.tint;
    return o;
}
float4 ControllerPS(Surface v) : SV_Target {
    float3 view=normalize(v.toEye),n=normalize(v.normal);
    if(dot(n,view)<0) n=-n;
    // Satin plastic under a high key light, a soft fill and a cool rim.
    float base=v.shade*v.shade;
    bool face=v.shade<.5;
    if(face && all(v.extra>0) && all(v.extra<1)) base=lerp(base,.62,letters.Sample(smooth,v.extra));
    float3 key=normalize(float3(-.42,.80,.43)),fill=normalize(float3(.65,.25,.35));
    float3 half1=normalize(view+key);
    float wrap=saturate((dot(n,key)+.25)/1.25);
    float light=.17+.13*(n.y*.5+.5)+.72*wrap*wrap+.13*saturate(dot(n,fill));
    float gloss=face?28:46;
    float spec=pow(saturate(dot(n,half1)),gloss)*(face?.10:.16)+pow(saturate(dot(n,normalize(view+fill))),gloss)*.05;
    float edge=pow(1-saturate(dot(n,view)),4);
    float3 c=base*light*float3(1,.985,.965)+spec+edge*(face?.05:.10)*float3(.8,.9,1);
    c=lerp(c,v.tint.rgb*(.45+.75*wrap)+spec,v.tint.a);
    return float4(c,1);
}
float veil(float3 p,float t) {
    p+=.011*sin(p.yzx*62+float3(t*.9,-t*.7,t*.8));
    return .5+.5*sin(p.x*96+t)*sin(p.y*82-t*1.3)*sin(p.z*89+t*.6);
}
// Old bone that has half left this world. The relief of pits, joints and dried
// sinew stays readable even when the hand itself is faint.
float4 BonePS(Surface v) : SV_Target {
    float3 view=normalize(v.toEye),n=normalize(v.normal);
    if(dot(n,view)<0) n=-n;
    float open=saturate(v.extra.x),stain=saturate(v.extra.y),t=eyePos.w;
    float3 bone=lerp(float3(.66,.55,.40),float3(.13,.065,.03),stain);
    float3 key=normalize(float3(-.37,.84,.41));
    float wrap=saturate((dot(n,key)+.3)/1.3);
    float light=(.22+.95*wrap)*(.22+.78*open);
    float spec=pow(saturate(dot(n,normalize(view+key))),30)*.16*open*(1-stain);
    float halo=pow(1-saturate(dot(n,view)),2.3);
    float drift=veil(eyePos.xyz-v.toEye,t);
    float3 glow=lerp(float3(.10,.88,.78),float3(1,.80,.42),.55*drift*drift);
    float opacity=v.tint.w,back=1-.88*smoothstep(.022,.105,v.local.z*v.tint.x);
    float3 c=bone*light+spec;
    c=lerp(c,c*float3(.55,1.05,.98)+glow*.10,.55)+glow*(.10*drift+.85*halo*open);
    float a=opacity*(.55+.75*drift)*(.65+.55*light)+(.12+.75*opacity)*halo+(.10+.25*opacity)*(1-open);
    return float4(c,saturate(a)*back);
}
