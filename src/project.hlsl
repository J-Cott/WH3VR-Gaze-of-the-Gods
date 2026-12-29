// Reproject an upright game camera into the asymmetric, rolled headset frustum.
// The source is an SDR game image. Both the input and output views use sRGB.
cbuffer Camera : register(b0) {
    float4 right, up, forward, tangents, coverage;
    float4 cursor, surface, disparity, panel, framing;
    float4 board, boardRight, boardUp, magic, timer, cards, info;
    float4 worldRight, worldUp, worldForward, expected;
    float4 sideTools[5];
    float4 live, regions[8], previous[8];
    float4 tip;
    float4 layout, shown[8];
    float4 groups, groupState;
    float4 mapIcon;
    float4 away;
};
Texture2D campaignIcon : register(t15);
Texture2D<float> digits : register(t13);
Texture2D image : register(t0);
Texture2D<float> sceneDepth : register(t1);
Texture2D menu : register(t2);
Texture2D liveImage : register(t3);
Texture2D<float> panelMask : register(t8);
// The spell wheel from just before a tooltip opened over it.
Texture2D wheelImage : register(t9);
// The game's tooltip, kept steady for the wrist.
Texture2D tipImage : register(t14);
SamplerState linearClamp : register(s0);
cbuffer Scene : register(b1) {float4 gameRows[18];}
struct Vertex {
    float4 pos : SV_Position; float2 uv : TEXCOORD;
    nointerpolation float3 r : TEXCOORD1;
    nointerpolation float3 u : TEXCOORD2;
    nointerpolation float3 f : TEXCOORD3;
#ifdef BVR_SYNC
    nointerpolation float nearest : TEXCOORD4;
#endif
};
float3 matrixAxis(int row,int i,bool transpose) {
    float3 a=gameRows[row+i].xyz;
    float3 b=float3(gameRows[row][i],gameRows[row+1][i],gameRows[row+2][i]);
    return transpose?b:a;
}
#ifdef BVR_SYNC
Texture2D<float2> reachGrid : register(t4);
#endif
Vertex VS(uint id : SV_VertexID) {
    Vertex v;
#ifdef BVR_SYNC
    // The nearest surface in view limits how far a see-through effect, which
    // has no depth of its own, can stand in front of its background.
    uint gw,gh;reachGrid.GetDimensions(gw,gh);
    v.nearest=0;
    [loop] for(uint gy=0;gy<12;++gy) [loop] for(uint gx=0;gx<20;++gx)
        v.nearest=max(v.nearest,reachGrid.Load(int3((gx*2+1)*gw/40,(gy*2+1)*gh/24,0)).y);
#endif
    v.uv=float2((id<<1)&2,id&2);
    v.pos=float4(v.uv*float2(2,-2)+float2(-1,1),0,1);
    v.r=right.xyz;v.u=up.xyz;v.f=forward.xyz;
    // Read the view-projection from the exact draw that produced this colour.
    // Keep the CPU fallback if this is a different pass, lens or projection.
    if(expected.w!=0) {
        int row=abs(expected.w)>12?14:10;
        float3 f=matrixAxis(row,3,expected.w<0);
        float3 x=matrixAxis(row,0,expected.w<0)*coverage.x;
        float3 y=matrixAxis(row,1,expected.w<0)*coverage.y;
        if(abs(dot(f,f)-1)<.002 && abs(dot(x,x)-1)<.015 && abs(dot(y,y)-1)<.015 &&
           abs(dot(f,x))<.016 && abs(dot(f,y))<.016 && abs(f.y)<.9999 && dot(f,expected.xyz)>.95) {
            f=normalize(f);
            float3 r=normalize(float3(f.z,0,-f.x));
            float3 u=cross(f,r);
            float3x3 src=float3x3(r*worldRight.w,u,f);
            v.r=mul(src,worldRight.xyz);
            v.u=mul(src,worldUp.xyz);
            v.f=mul(src,worldForward.xyz);
        }
    }
    return v;
}
// Desktop mode draws a small banner only during a status change.
float4 DesktopPS(Vertex v) : SV_Target {
    float3 text=image.SampleLevel(linearClamp,v.uv*float2(1,80./820.),0).rgb;
    return float4(pow(saturate(text),1./2.2),1);
}
// One small disparity map per captured image, reused for both eyes. Average
// bounded proximity, never colour. Thin lines keep their texture detail.
float DepthPS(Vertex v) : SV_Target {
    float2 uv=v.uv;
    if(surface.w>0) uv.y=1-uv.y;
    float sum=0;
    [loop] for(int y=0;y<8;++y) {
        [unroll] for(int x=0;x<8;++x) {
            float2 offset=(float2(x,y)-3.5)*surface.xy;
            float z=sceneDepth.SampleLevel(linearClamp,uv+offset,0);
            float d=saturate(disparity.w>0?z:1-z)*disparity.z;
            sum+=d/(1+d);
        }
    }
    // The interface has no depth. Keep it still, with its numbers and handles,
    // or each eye would shift the picture below them to its own side.
    float2 cell=8*surface.xy;
    [loop] for(int i=0;i<8;++i) {
        float4 box=i<7?regions[i]:float4(groups.xy,groups.x+9*groups.z,groups.y+groups.w);
        if(box.z>box.x && all(v.uv>box.xy-cell) && all(v.uv<box.zw+cell)) sum=0;
    }
    return sum/64;
}
float3 cardTools(float3 scene,float2 uv);
// The place where the game itself draws a tooltip that the wrist shows.
bool tipGone(float2 uv) {
    return away.z>0 && all(uv>away.xy-.005) && all(uv<away.xy+away.zw+.005);
}
#include "split.hlsl"
// One pass at the original game resolution. Estimate staircase coverage
// from both diagonals and leave single-pixel lines and axial edges alone.
// Work in approximate display brightness so bright sand cannot overwhelm
// dark armour when neighbours mix. The RTV encodes back to sRGB.
static bool bareScene=false;
float3 sceneTap(float2 uv) {
    float3 c;
    [branch] if(bareScene) c=cleanImage.SampleLevel(linearClamp,uv,0).rgb;
    else c=image.SampleLevel(linearClamp,uv,0).rgb;
    return sqrt(max(0,c));
}
float intensity(float3 c) {return dot(c,float3(.25,.625,.125));}
float4 ScenePS(Vertex v) : SV_Target {
    float2 dx=float2(1/surface.x,0),dy=float2(0,1/surface.y);
    float2 uv=v.uv;
    // Take the interface out of the 3D picture. splitPanels puts it back.
    bareScene=live.z>1.5 && (plateOutside(uv,false)<=0 || tipGone(uv));
    float3 c=sceneTap(uv),n=sceneTap(uv-dy),s=sceneTap(uv+dy);
    float3 e=sceneTap(uv+dx),w=sceneTap(uv-dx);
    float3 nw=sceneTap(uv-dx-dy),ne=sceneTap(uv+dx-dy);
    float3 sw=sceneTap(uv-dx+dy),se=sceneTap(uv+dx+dy);
    float3 lo=min(c,min(min(n,s),min(w,e))),hi=max(c,max(max(n,s),max(w,e)));
    float2 g=float2(intensity(e-w),intensity(s-n));
    float2 diag=float2(intensity(se-nw),intensity(ne-sw));
    g+=.5*float2(diag.x+diag.y,diag.x-diag.y);
    float2 a=abs(g);
    float oblique=min(a.x,a.y)/max(.001,max(a.x,a.y));
    float edge=smoothstep(.16,.60,max(a.x,a.y));
    // Same-side neighbours on a sharp step are flat. Suppress the
    // cross-edge blend on already antialiased ramps and isolated strokes.
    float3 mean=(n+s+w+e)*.25;
    float range=intensity(hi-lo);
    float endpoint=saturate(2*abs(intensity(c-(hi+lo)*.5))/(range+.001));
    float blend=.47*oblique*edge*endpoint;
    float3 detail=c-(mean*.625+(nw+ne+sw+se)*.09375);
    float gain=surface.z*1.9*(1-edge)*smoothstep(.008,.045,range);
    // A hard min/max clamp would cancel all sharpening on texture peaks.
    // Permit at most ~5 display levels at the default strength, fading
    // out completely at silhouettes, on flat fills and on high contrast text.
    float3 room=min(.026,(hi-lo)*.30)*gain;
    float3 result=saturate(clamp(lerp(c,mean,blend)+gain*detail,lo-room,hi+room));
    return float4(result*result,1);
}
// Five bilinear taps approximate a Catmull-Rom reconstruction without
// snapping to texel centres. Omit the four corner taps and renormalise.
float3 reconstruct(float2 uv) {
    float2 texel=1/surface.xy;
    float2 p=uv*surface.xy-.5;
    float2 f=frac(p),base=floor(p)+.5;
    float2 left=-.5*f*(1-f)*(1-f),right=-.5*f*f*(1-f);
    float2 mid=1-left-right;
    float2 axis=base+(.5*f+2*f*f-1.5*f*f*f)/mid;
    float2 centre=axis*texel;
    float3 c=image.SampleLevel(linearClamp,centre,0).rgb;
    float3 l=image.SampleLevel(linearClamp,float2(base.x-1,axis.y)*texel,0).rgb;
    float3 r=image.SampleLevel(linearClamp,float2(base.x+2,axis.y)*texel,0).rgb;
    float3 t=image.SampleLevel(linearClamp,float2(axis.x,base.y-1)*texel,0).rgb;
    float3 b=image.SampleLevel(linearClamp,float2(axis.x,base.y+2)*texel,0).rgb;
    float3 result=(c*mid.x*mid.y+(l*left.x+r*right.x)*mid.y+(t*left.y+b*right.y)*mid.x)
                  /(mid.x+mid.y-mid.x*mid.y);
    float3 lo=min(c,min(min(l,r),min(t,b))),hi=max(c,max(max(l,r),max(t,b)));
    // Restrain overshoot on bright silhouettes and small black lettering.
    float3 contrast=c-.25*(l+r+t+b);
    return clamp(result+.27*surface.z*contrast,lo,hi);
}
float3 classic(float2 uv,float2 size,float2 footprint) {
    float2 f=frac(uv*size-.5);
    float2 weight=saturate((1-footprint)*2)*surface.z;
    float2 pos=uv+(smoothstep(0,1,f)-f)*weight/size;
    float3 c=image.SampleLevel(linearClamp,pos,0).rgb;
    [branch] if(surface.z>0) {
        float2 texel=1/size;
        float3 a=image.SampleLevel(linearClamp,pos+float2(texel.x,0),0).rgb;
        float3 b=image.SampleLevel(linearClamp,pos-float2(texel.x,0),0).rgb;
        float3 d=image.SampleLevel(linearClamp,pos+float2(0,texel.y),0).rgb;
        float3 e=image.SampleLevel(linearClamp,pos-float2(0,texel.y),0).rgb;
        float3 lo=min(min(a,b),min(d,e)),hi=max(max(a,b),max(d,e));
        c=clamp(c+surface.z*(c-.25*(a+b+d+e)),min(lo,c),max(hi,c));
    }
    return c;
}
float3 sharpen(float2 uv,float2 du,float2 dv) {
    float2 footprint=(abs(du)+abs(dv))*surface.xy;
    // Use the lengths of the actual pixel gradients for the new pass.
    // The old L1 bound made a rolled image jump to a softer filter.
    if(panel.w>0) {
        float2 x=du*surface.xy,y=dv*surface.xy;
        footprint=sqrt(x*x+y*y);
    }
    float3 colour=0;
    [branch] if(panel.w>0 || (coverage.w>0 && surface.z>0)) {
        // Supersample when shrinking the desktop into the HUD or a small eye region.
        [branch] if(max(footprint.x,footprint.y)>1.1) {
            float2 a=du*.25,b=dv*.25;
            colour=.25*(image.SampleLevel(linearClamp,uv+a+b,0).rgb+image.SampleLevel(linearClamp,uv+a-b,0).rgb+
                        image.SampleLevel(linearClamp,uv-a+b,0).rgb+image.SampleLevel(linearClamp,uv-a-b,0).rgb);
        } else if(panel.w>1.5) colour=image.SampleLevel(linearClamp,uv,0).rgb;
        else colour=reconstruct(uv);
    } else colour=classic(uv,surface.xy,footprint);
    return colour;
}
float3 pointerAt(float3 col,float2 uv) {
    if(cursor.x<0 || cursor.z<=0) return col;
    [branch] if(mapIcon.z>0) {
        float2 iconUV=(uv-cursor.xy)*surface.xy/mapIcon.z+mapIcon.xy;
        [branch] if(all(iconUV>=0) && all(iconUV<1)) {
            float4 icon=campaignIcon.SampleLevel(linearClamp,iconUV,0);
            return lerp(col,icon.rgb,icon.a);
        }
        return col;
    }
    float2 p=(uv-cursor.xy)*surface.xy/cursor.z;
    float r=length(p);
    // Dark outer keyline, hollow centre, and a one-pixel hotspot.
    float ring=abs(r-.68);
    float arm=max(min(abs(p.x),abs(p.y)),abs(r-.90)-.19);
    float mark=min(min(ring,arm),r);
    float button=fmod(cursor.w,10);
    float3 ink=button>1.5?float3(1,.26,.06):(button>.5?float3(.05,1,.73):float3(1,.87,.22));
    // On the flat screen the tens hold Shift, Alt or Ctrl, in the colours of
    // the ring that the laser has in full VR.
    [branch] if(panel.x<0) {
        float key=floor(cursor.w/10);
        float3 tone=key>2.5?float3(.06,.54,1):key>1.5?float3(.025,1,.065):float3(1,.66,.02);
        if(button<.5) ink=key>.5?tone:float3(1,.95,.84);
        if(key>.5) {
            float band=abs(r-1.34);
            col=lerp(col,float3(.003,.006,.012),1-smoothstep(.20,.26,band));
            col=lerp(col,tone,1-smoothstep(.10,.15,band));
        }
    }
    col=lerp(col,float3(.003,.006,.012),1-smoothstep(.145,.21,mark));
    return lerp(col,ink,1-smoothstep(.04,.102,mark));
}
// Project grab and lock controls in exactly the same unwarped UI
// coordinates as the Touch hit test. Keep the plain Touch shader available.
float3 hudStrip(float3 scene,float2 uv,float4 bar) {
    float3 outputColour=scene;
    float tall=bar.z*surface.x/surface.y;
    [branch] if(bar.w>0 && uv.y<bar.y && uv.y>=bar.y-tall && uv.x<bar.x) {
        float2 p=(bar.xy-uv)/float2(bar.z,tall);
        [branch] if(p.x<(bar.w==1?1:bar.w>5?4:6)) {
            bool lock=p.x<1, grip=p.x>=1 && p.x<4;
            float lengthX=grip?3:1;
            float x=grip?p.x-1:frac(p.x);
            float edge=min(min(x,lengthX-x),min(p.y,1-p.y));
            float3 gold=float3(1,.64,.22);
            float3 ink=lerp(float3(.045,.004,.003),float3(.23,.012,.005),p.y);
            float2 q=float2(x-.5,p.y-.56);
            bool body=abs(q.x)<.25 && q.y<0 && q.y>-.37;
            bool hole=abs(q.x)<.045 && abs(q.y+.17)<.102;
            bool arch=abs(length(q)-.156)<.046 && q.y>=0 && (bar.w==1 || q.x>-.10);
            bool handle=abs(p.x-2.5)<.98 && abs(p.y-.5)<.24 && abs(frac((p.y-.5)*5+.5)-.5)<.15;
            float2 b=abs(float2(x,p.y)-.5);
            bool signMark=(b.x<.28 && b.y<.052) || (p.x<5 && b.x<.052 && b.y<.28);
            bool mark=lock?((body&&!hole)||arch):grip?handle:signMark;
            float2 hover=(bar.xy-cursor.xy)/float2(bar.z,tall);
            bool hot=hover.y>=0 && hover.y<1 && hover.x>=p.x-x && hover.x<p.x-x+lengthX;
            float3 color=edge<.016?0:edge<.055?gold*(.44+.47*p.y):
                mark?(hot?float3(1,.94,.69):gold):ink*((hot || (grip && (bar.w==3 || bar.w==7)))?2.3:1);
            outputColour=lerp(scene,color,bar.w==1&&!hot?.72:.96);
        }
    }
    return outputColour;
}
// Unit group numbers. Brown like the game's own buttons, green once the
// group exists. Holding X lights the rims, because a click then assigns.
float3 groupBoxes(float3 scene,float2 uv) {
    [branch] if(groups.z>0 && uv.y>=groups.y && uv.y<groups.y+groups.w && uv.x>=groups.x && uv.x<groups.x+9*groups.z) {
        float along=(uv.x-groups.x)/groups.z,n=min(8,floor(along));
        float2 p=float2((along-n-.5)*1.12+.5,(uv.y-groups.y)/groups.w);
        float2 e=min(p,1-p);
        float edge=min(e.x,e.y);
        [branch] if(edge>0 && e.x+e.y>.13) {
            bool on=((uint(groupState.x+.5)>>uint(n))&1)!=0,hot=abs(groupState.w-1-n)<.5;
            float3 plate=on?lerp(float3(.035,.20,.030),float3(.010,.075,.012),p.y):lerp(float3(.115,.058,.024),float3(.040,.018,.008),p.y);
            float3 rim=on?float3(.24,.62,.17):float3(.52,.32,.11);
            if(groupState.z>0) rim=float3(.33,.95,.25);
            rim*=lerp(1.15,.6,p.y);
            float3 ink=on?float3(.74,1,.60):float3(.90,.74,.47);
            if(hot) {plate*=2.4;ink=float3(1,.97,.84);}
            float cut=min(edge,(e.x+e.y-.13)*.7071);
            float3 colour=cut<.035?float3(.006,.004,.003):cut<.10?rim:cut<.135?plate*.35:plate;
            float2 at=float2((n+p.x)/9,p.y);
            float shadow=digits.SampleLevel(linearClamp,at-float2(.045/9,.05),0),glyph=digits.SampleLevel(linearClamp,at,0);
            colour=lerp(colour,colour*.15,shadow*.8);
            colour=lerp(colour,ink,glyph);
            scene=lerp(scene,colour,hot?1:groupState.y);
        }
    }
    return scene;
}
float3 cardTools(float3 scene,float2 uv) {
    scene=groupBoxes(scene,uv);
    [branch] if(sideTools[0].w+sideTools[1].w+sideTools[2].w+sideTools[3].w+sideTools[4].w>0) {
        [unroll] for(int i=4;i>=0;--i) scene=hudStrip(scene,uv,sideTools[i]);
    }
    return hudStrip(scene,uv,cards);
}
// The input is already composited. Keep the stereo image in the empty
// corners of the round instruments and soften their rim over a few pixels.
// The army abilities have their own narrow footprint above the magic wheel.
float panelDistance(float2 p,float4 box,int index) {
    float2 outside=max(box.xy-p,p-box.zw)*surface.xy;
    float edge=max(outside.x,outside.y);
    if(index==1 || index==2 || index==4) {
        float2 size=max(0,box.zw-box.xy)*surface.xy;
        float radius=min(size.x,size.y)*(index==4?.06:.29);
        float2 q=outside+radius;
        edge=length(max(q,0))+min(max(q.x,q.y),0)-radius;
    }
    return edge;
}
// Zero on a panel, one where the battlefield shows through. See MaskPS.
float worldBehind(float2 uv) {
    // Protect a thin border so the edge of a panel never breaks up.
    float2 t=6/surface.xy;
    float m=panelMask.SampleLevel(linearClamp,uv,0);
    [unroll] for(int i=0;i<4;++i)
        m=min(m,panelMask.SampleLevel(linearClamp,uv+float2((i&1)?t.x:-t.x,(i&2)?t.y:-t.y),0));
    return smoothstep(.15,.6,m);
}
static float panelInScene=-1;
#include "sync.hlsl"
// Without the separate interface layer: judge by the panel boxes and mask.
float3 maskedPanels(float3 scene,float2 uv,float2 flat) {
    float barShown=panelDistance(flat,regions[0],0),barBaked=panelDistance(uv,previous[0],0);
    float shown=1e6,baked=1e6;
    [unroll] for(int i=1;i<8;i++) {
        shown=min(shown,panelDistance(flat,regions[i],i));
        baked=min(baked,panelDistance(uv,previous[i],i));
    }
    // A faded unit bar is nearly all battlefield. Leave it in the 3D scene
    // and bring back the flat bar as it lights up.
    float2 solid=float2(shown<surface.y*.005,baked<surface.y*.005);
    solid=max(solid,live.w);
    shown=min(shown,barShown);baked=min(baked,barBaked);
    float dist=min(shown,baked);
    [branch] if(dist<surface.y*.005 && all(flat>=0) && all(flat<=1)) {
        float weight=1-smoothstep(.0005,.005,dist/surface.y);
        [branch] if(live.z>0) {
            // Leave see-through areas to the stereo scene. Cover the scene
            // only by a panel here or where it would repeat a panel.
            // The unit bar fades as a whole, so never take it apart.
            float bar=1-smoothstep(.0005,.005,barShown/surface.y);
            float a=(1-smoothstep(.0005,.005,shown/surface.y))*max(bar,1-worldBehind(flat));
            float b=panelInScene>=0?panelInScene:(1-smoothstep(.0005,.005,baked/surface.y))*(1-worldBehind(uv));
            weight=max(a*solid.x,b*solid.y);
        } else weight*=max(shown<=baked?solid.x:solid.y,0);
        scene=lerp(scene,liveImage.SampleLevel(linearClamp,flat,0).rgb,weight);
    }
    return cardTools(scene,flat);
}
float3 livePanels(float3 scene,float2 uv,float2 flat) {
    float3 result;
    [branch] if(live.z>1.5) result=splitPanels(scene,flat);
    else result=maskedPanels(scene,uv,flat);
    return result;
}
float4 PS(Vertex v) : SV_Target {
    float2 screen=float2(lerp(tangents.x,tangents.y,v.uv.x),lerp(tangents.z,tangents.w,v.uv.y));
#ifndef BVR_PLAIN
    [branch] if(panel.x<0) return float4(pointerAt(image.SampleLevel(linearClamp,v.uv,0).rgb,v.uv),1);
    // Native eye rays keep the wrist and temporary readout independent of
    // the game lens, stereo disparity, roll override and HUD overview.
    [branch] if(board.w>0) {
        float3 dir=float3(screen,1);
        float3 n=cross(boardRight.xyz,boardUp.xyz);
        float denom=dot(dir,n);
        float t=abs(denom)>1e-5 ? dot(board.xyz,n)/denom : -1;
        float3 d=dir*t-board.xyz;
        float2 p=.5+float2(dot(d,boardRight.xyz),-dot(d,boardUp.xyz));
        // The game's tooltip for the icon under the laser or gaze, above the
        // wheel at a readable size.
        // The window over the wheel can be taller than wide.
        float high=magic.z>0 && timer.w>=0?magic.w*surface.y/(magic.z*surface.x):1;
        [branch] if(t>0 && tip.z>0 && p.y<0) {
            float tall=tip.w*surface.y/max(tip.z*surface.x,.0000001);
            float wide=min(1.3,1.5/max(tall,.001));
            float2 q=float2(.5+(p.x-.5)/wide,1+(p.y*high+.03)/(wide*tall));
            if(all(q>=0) && all(q<=1)) return float4(tipImage.SampleLevel(linearClamp,q,0).rgb,1);
        }
        // The read-only unit details sit beside the left portrait. Preserve
        // the game's aspect ratio and keep the clickable wheel at full size.
        if(t>0 && info.z>0 && p.x<0) {
            float aspect=info.z*magic.w/max(info.w*magic.z,.0000001);
            float h=min(1.25,.77/max(aspect,.001));
            float2 q=float2(1+(p.x+.025)/(h*aspect),.5+(p.y-.5)/h);
            if(all(q>=0) && all(q<=1)) {
                float3 stat=liveImage.SampleLevel(linearClamp,info.xy+q*info.zw,0).rgb;
                return float4(any(q<.007)||any(q>.993)?float3(.74,.43,.13):stat,1);
            }
        }
        // Reveal the radar between moving spindles. Outside them, continue
        // into the regular scene shader. Never stretch or crop the radar.
        if(t>0 && timer.w<0) {
            float2 droll=abs(p-.5);
            float extent=.035+.465*timer.z;
            float edge=droll.x-extent;
            if(droll.y<.55 && abs(edge-.014)<(droll.y>.495?.032:.019)) {
                float glint=saturate(1-abs(edge-.009)*43);
                float3 rod=lerp(float3(.067,.016,.006),float3(.92,.53,.12),glint*glint);
                if(droll.y>.49) rod*=.6+.45*cos(300*droll.y);
                return float4(rod,1);
            }
            if(edge<0 && droll.y<=.517) {
                if(droll.y>.5) return float4(.77,.51,.21,1);
                float3 chart=liveImage.SampleLevel(linearClamp,magic.xy+p*magic.zw,0).rgb;
                return float4(chart*lerp(.56,1,saturate(-edge*25)),1);
            }
        } else if(t>0 && all(p>=0) && all(p<=1)) {
            float3 tint;
            if(magic.z>0) {
                float2 at=magic.xy+p*magic.zw;
                tint=liveImage.SampleLevel(linearClamp,at,0).rgb;
                [branch] if(tipGone(at)) {
                    float4 kept=wheelImage.SampleLevel(linearClamp,p,0);
                    if(kept.a>0) tint=kept.rgb;
                }
                if(any(p*float2(1,high)<.008) || any((1-p)*float2(1,high)<.008)) tint=float3(.26,.86,.71);
            } else tint=menu.SampleLevel(linearClamp,float2(p.x,p.y*board.w),0).rgb;
            float r=length((p-float2(boardRight.w,boardUp.w))*float2(magic.z>0?600:703,600*high));
            if(r<11) tint=r<7 ? float3(1,.8,.27) : float3(.003,.01,.01);
            if(timer.x>=0 && timer.y>=0 && magic.z>0) {
                float2 offset=(p-timer.xy)*float2(1,high);
                float radius=length(offset);
                if(timer.w>0 && abs(radius-.096)<.012) {
                    float phase=frac(atan2(offset.x,-offset.y)/6.2831853+1);
                    tint=abs(radius-.096)>.008 ? float3(.003,.008,.012) :
                         phase<timer.z ? float3(.09,1,.67) : float3(.13,.19,.23);
                    if(abs(phase-timer.z)<.018) tint=float3(1,.88,.46);
                } else if(radius<.032) {
                    tint=radius<.011 || (radius>.019 && radius<.027) ? float3(.25,1,.98) : float3(.003,.012,.016);
                }
            }
            return float4(tint,1);
        }
    }
#endif
    // Work in eye angles, independent of the asymmetric eye texture bounds.
    // Side compression is opt-in. The default maps the full view linearly.
    float2 view=screen*framing.x;
#ifndef BVR_PLAIN
    float outer=max(abs(view.x)-.45,0);
    view.x+=sign(view.x)*outer*outer*framing.z;
#endif
    // Preserve a fixed crop while accounting for the current camera lens
    // when applying the rotation since capture.
    view*=framing.w;
    float3 ray=v.f + v.r*view.x + v.u*view.y;
    ray.y-=coverage.z*ray.z;
    float2 ndc=ray.xy/(max(.0001,ray.z)*coverage.xy);
#ifndef BVR_PLAIN
    if(panel.x>0) {
        ndc=(screen+float2(panel.z,0))/panel.xy;
        if(max(abs(ndc.x),abs(ndc.y))>1) return float4(.005,.007,.010,1);
    }
#endif
    // One perspective transform across the whole scene. A tilted frustum may
    // still overrun a corner. Use a subdued, blurred margin only outside it.
    float outside=max(abs(ndc.x),abs(ndc.y))-1;
    float2 flat=.5+float2(.5,-.5)*(view-float2(0,coverage.z))/(coverage.xy*layout.x);
    // Clamping the final terrain or HUD scanline stretches it into a
    // brown ribbon. Fade the lower seam and never extend that row.
    const float3 margin=float3(.003,.004,.006);
    if(panel.x==0 && ndc.y<=-1) {
        float3 base=margin;
        if(live.x>0) base=pointerAt(livePanels(base,float2(-1,-1),flat),live.y>0?flat:float2(-1,-1));
        return float4(base,1);
    }
    float lowerFade=panel.x>0?1:smoothstep(-1,-.966,ndc.y);
    if(outside>0) {
        float2 border=.5+float2(.5,-.5)*clamp(ndc,-1,1);
        float2 stepSize=min(.035,outside*.2);
        float3 soft=0;
        [unroll] for(int j=0;j<4;++j) {
            float2 d=float2((j&1)?1:-1,(j&2)?1:-1);
            soft+=image.SampleLevel(linearClamp,border*(1-2*stepSize)+stepSize+d*stepSize,0).rgb;
        }
        soft=lerp(margin,soft*.25*lerp(1,.18,smoothstep(0,.10,outside)),lowerFade);
        if(live.x>0) soft=pointerAt(livePanels(soft,float2(-1,-1),flat),live.y>0?flat:float2(-1,-1));
        return float4(soft,1);
    }
    float2 uv=.5+float2(.5,-.5)*ndc;
#ifdef BVR_PLAIN
    float3 scene=lerp(margin,sharpen(uv,ddx(uv),ddy(uv)),lowerFade);
    [branch] if(live.x>0) return float4(livePanels(scene,uv,flat),1);
    return float4(cardTools(scene,uv),1);
#else
    float2 ui=uv;
#ifdef BVR_SYNC
    float3 scene=lerp(margin,otherEye(ndc,uv,ddx(ui),ddy(ui),v.nearest),lowerFade);
#else
    if(disparity.z>0) {
        float depth=sceneDepth.SampleLevel(linearClamp,uv,0);
        float border=1-smoothstep(.80,.96,max(abs(ndc.x),abs(ndc.y)));
        uv+=disparity.xy*depth*border;
    }
    float3 scene=lerp(margin,sharpen(uv,ddx(uv),ddy(uv)),lowerFade);
#endif
    [branch] if(live.x>0) return float4(pointerAt(livePanels(scene,ui,flat),live.y>0?flat:ui),1);
    return float4(pointerAt(cardTools(scene,ui),ui),1);
#endif
}
