// The same millimetre-scale mesh instances are projected with each eye's
// unmodified pose. Rows 4 and 5 are the two equators of a rounded segment.
cbuffer EyeData : register(b0) {
    float4 eyePos,eyeRight,eyeUp,eyeForward,frustum; // eyePos.w is a slow clock in seconds
};
struct Shape {
    float3 centre : POSITION;
    float3 x : TEXCOORD0;
    float3 y : TEXCOORD1;
    float3 z : TEXCOORD2;
    float extent : TEXCOORD3;
    float3 colour : COLOR;
    float emission : TEXCOORD4;
    float4 unit : TEXCOORD5;
};
struct Surface {
    float4 pos : SV_Position;
    float3 normal : NORMAL;
    float3 colour : COLOR;
    float3 toEye : TEXCOORD0;
    float emission : TEXCOORD1;
};
Surface VS(Shape shape,uint id : SV_VertexID) {
    float3 q=shape.unit.xyz;
    float taper=(shape.emission>1 && shape.unit.w>0) ? shape.emission-1 : 1;
    float3 world=shape.centre+(shape.x*q.x+shape.y*q.y)*taper+shape.z*(q.z+shape.unit.w*shape.extent);
    float2 uv=float2(id&1,(id>>1)&1)*2-1;
    if(shape.extent<0) world=shape.centre+shape.x*uv.x+shape.y*uv.y;
    float3 delta=world-eyePos.xyz;
    float z=dot(delta,eyeForward.xyz);
    float2 xy=float2(dot(delta,eyeRight.xyz),dot(delta,eyeUp.xyz));
    Surface o;
    o.pos=float4((2*xy-z*(frustum.xw+frustum.yz))/(frustum.yz-frustum.xw),z-.042,z);
    o.normal=shape.x*(q.x/dot(shape.x,shape.x))+shape.y*(q.y/dot(shape.y,shape.y))+shape.z*(q.z/dot(shape.z,shape.z));
    o.colour=shape.colour;o.emission=shape.emission;o.toEye=-delta;
    if(shape.extent<0) {o.normal=float3(uv,0);o.toEye=shape.z;}
    return o;
}
Texture2D mapPointer : register(t15);
SamplerState window : register(s0);
float4 ReticlePS(Surface v) : SV_Target {
    float2 xy=abs(v.normal.xy);
    float r=length(xy);
    float style=v.toEye.x;
    [branch] if(style>6.5) {
        float4 icon=mapPointer.SampleLevel(window,float2(.5,.5)+v.normal.xy*float2(.5,-.5),0);
        clip(icon.a-.005);
        return icon;
    }
    float stroke=v.toEye.y;
    float l=max(xy.x,xy.y);
    [branch] if(style>3.5) {
        // The mark on the campaign map: a ring on the ground with four short
        // arms towards the middle, and a dot which always faces the eye.
        const float3 dark=float3(.004,.008,.014);
        float2 g=fwidth(v.normal.xy);
        float soft=max(length(g),1e-4);
        if(style>5.5) {
            float a=1-smoothstep(.95-soft,.95,r);
            return float4(lerp(v.colour,dark,smoothstep(.56-soft,.56,r)),a);
        }
        float wide=.052*stroke;
        float d=abs(r-.80);
        // Shift, Alt and Ctrl colour the ring as they do elsewhere.
        float key=v.toEye.z;
        float3 tone=key>2.5?float3(.06,.54,1):key>1.5?float3(.025,1,.065):key>.5?float3(1,.84,.18):v.colour;
        // Blocked: a cross instead of the arms.
        float2 q=style>4.5?abs(float2(v.normal.x+v.normal.y,v.normal.x-v.normal.y))*.7071:xy;
        float arm=max(min(q.x,q.y),max(.30-max(q.x,q.y),max(q.x,q.y)-(style>4.5?.80:.62)));
        d=min(d,arm);
        float edge=min(soft,wide);
        float stripe=1-smoothstep(wide-edge*.5,wide+edge*.5,d);
        float rim=1-smoothstep(wide+.045-edge*.5,wide+.045+edge*.5,d);
        clip(rim-.02);
        return float4(lerp(dark,tone,stripe),rim*lerp(.75,1,stripe));
    }
    float sdf=style<.5 ? abs(r-.50) :
          style<1.5 ? max(min(xy.x,xy.y),max(.20-l,l-.60)) : 2;
    float radius=style>2.5?.29:style>1.5?.175:.105;
    float3 ink=float3(.004,.01,.018);
    float3 gold=float3(1,.84,.18);
    float band=abs(r-.82);
    float3 modifierColour=v.toEye.z>2.5?float3(.06,.54,1):v.toEye.z>1.5?float3(.025,1,.065):gold;
    if(v.toEye.z>.5 && band<.092) return float4(band<.049?modifierColour:ink,1);
    if(r<radius+.047) return float4(r<radius?gold:ink,1);
    clip(.091*stroke-sdf);
    return float4(sdf<.05*stroke?v.colour:ink,1);
}
// A cheap flowing pattern, fixed in the room, so moving hands pass through it.
float veil(float3 p,float t) {
    p+=.011*sin(p.yzx*62+float3(t*.9,-t*.7,t*.8));
    return .5+.5*sin(p.x*96+t)*sin(p.y*82-t*1.3)*sin(p.z*89+t*.6);
}
// Thin drifting vapour and a few glowing motes around the hands. One small
// quad each. The vapour is torn into strands that curl as they rise.
float4 MistPS(Surface v) : SV_Target {
    float2 p=v.normal.xy;
    float r=dot(p,p);
    clip(1-r);
    float seed=v.toEye.x,t=v.toEye.y;
    if(seed>.8) {
        float core=(1-r)*(1-r);
        return float4(v.colour*(.6+core),core*core*v.toEye.z);
    }
    float2 q=p*1.5+seed*37;
    q+=.75*sin(q.yx*1.9+float2(t*.8,-t*.6));
    q+=.38*sin(q.yx*3.7+float2(-t,t*.7)+seed*9);
    float strand=1-abs(sin(q.x*2.3+1.4*sin(q.y*1.1+t*.4)));
    float fine=1-abs(sin(q.y*4.1-q.x*2.2-t*.5));
    float density=strand*strand*(.62+.38*fine)+.10;
    float soft=1-r;
    return float4(v.colour,soft*soft*density*v.toEye.z);
}
// A window onto the wheel, seen from outside. The ring has the colours of
// the magic hourglass: slow smoke from black over dark teal to pale blue.
Texture2D wheel : register(t0);
float hash(float2 p) {
    float3 q=frac(p.xyx*float3(.1031,.1030,.0973));
    q+=dot(q,q.yzx+33.33);
    return frac((q.x+q.y)*q.z);
}
float grain(float2 p) {
    float2 i=floor(p),f=frac(p);
    f=f*f*(3-2*f);
    return lerp(lerp(hash(i),hash(i+float2(1,0)),f.x),lerp(hash(i+float2(0,1)),hash(i+1),f.x),f.y);
}
float smoke(float2 p) {
    float sum=0,part=.5;
    [unroll] for(int i=0;i<4;++i) {sum+=part*grain(p);p=mul(float2x2(1.6,1.2,-1.2,1.6),p)+7.3;part*=.5;}
    return sum/.9375;
}
float3 magicBlue(float n) {
    const float3 night=float3(.0006,.0030,.0040),deep=float3(.003,.075,.080),mid=float3(.040,.400,.390),pale=float3(.50,.86,.92);
    float3 c=lerp(night,deep,smoothstep(.22,.42,n));
    c=lerp(c,mid,smoothstep(.42,.60,n));
    return lerp(c,pale,smoothstep(.62,.80,n));
}
float4 PortalPS(Surface v) : SV_Target {
    float2 p=v.normal.xy;
    float r=length(p);
    clip(1-r);
    float fade=abs(v.toEye.x),gaze=v.toEye.y,t=eyePos.w;
    bool filled=v.toEye.x>0;
    float2 at=p/max(r,.001);
    // Move the smoke along the ring and let it curl.
    float seed=v.toEye.z*19;
    float turn=t*.16*(v.toEye.z>.5?-1:1);
    float2 spun=float2(at.x*cos(turn)-at.y*sin(turn),at.x*sin(turn)+at.y*cos(turn));
    float2 q=spun*2.1+seed+float2(0,r*2.4);
    float curl=smoke(q+float2(t*.11,-t*.08));
    float n=smoke(q*1.35+curl*1.5+float2(-t*.09,t*.05));
    // Stretch the middle of the range so that every shade turns up.
    n=saturate((n-.5)*1.75+.455);
    const float edge=.80;
    float wobble=(curl-.5)*.055;
    float off=abs(r-edge-wobble*.5),wide=.048+.030*curl+.016*gaze;
    float ring=1-smoothstep(wide*.62,wide,off);
    float3 ringColour=magicBlue(n+.16*gaze);
    // A bright thread keeps the ring readable against dark ground.
    float thread=1-smoothstep(.006,.022,abs(r-edge-wobble));
    ringColour+=magicBlue(saturate(n*.62+.28))*thread*(.40+.6*gaze);
    float glow=exp(-max(0,off-wide*.6)*(r>edge?26:15))*(.20+.30*gaze)*(.4+.9*n);
    // Inside: thin smoke, and the wheel itself small and see-through.
    float inner=1-smoothstep(edge-.07,edge-.015,r);
    float haze=smoke(p*1.9+seed+float2(t*.07,t*.05));
    float mist=inner*(.18+.26*haze);
    float3 colour=magicBlue(.22+.50*haze);
    float alpha=mist;
    if(filled && v.colour.z>0) {
        float2 uv=v.colour.xy+(.5+p*float2(.5,-.5)/edge)*float2(v.colour.z,v.emission);
        float3 seen=wheel.SampleLevel(window,uv,0).rgb;
        float shown=inner*(.42+.40*gaze);
        colour=lerp(colour,seen*float3(.82,1,1.02),shown/max(shown+alpha*(1-shown),.001));
        alpha=shown+alpha*(1-shown);
    }
    float halo=saturate(glow);
    colour=lerp(colour,magicBlue(.62+.1*gaze),halo/max(halo+alpha*(1-halo),.001));
    alpha=halo+alpha*(1-halo);
    float solid=saturate(max(ring*.94,thread*.9));
    colour=lerp(colour,ringColour,solid/max(solid+alpha*(1-solid),.001));
    alpha=solid+alpha*(1-solid);
    alpha*=1-smoothstep(.93,1,r);
    return float4(colour,alpha*fade*(filled?1:.38));
}
float4 PS(Surface v) : SV_Target {
    if(v.emission>=1) return float4(v.colour,1);
    float3 n=normalize(v.normal),view=normalize(v.toEye);
    float3 light=normalize(float3(-.37,.84,.41));
    float rim=pow(1-saturate(dot(n,view)),3);
    float spec=pow(saturate(dot(n,normalize(view+light))),38);
    float3 c=v.colour*(.32+.68*saturate(dot(n,light)))+.17*spec+.035*rim;
    if(v.emission<0) {
        // Spectral bone. Nearly clear face on, lit along the silhouette.
        // Slow veils pass through it and turn the glow towards gold.
        float halo=pow(1-saturate(abs(dot(n,view))),2.1);
        float drift=veil(eyePos.xyz-v.toEye,eyePos.w);
        float3 glow=lerp(float3(.10,.90,.80),float3(1,.80,.42),.55*drift*drift);
        float body=-v.emission;
        c=c*.45+glow*(.16+.30*drift+1.05*halo);
        return float4(c,saturate(body*(.45+.9*drift)+(.16+.75*body)*halo));
    }
    else c=lerp(c,v.colour,saturate(v.emission));
    return float4(c,1);
}
