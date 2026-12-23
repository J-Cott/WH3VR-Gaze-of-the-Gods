// Both eyes from one game frame. WH3 draws a single camera per frame, so the
// eye it did not draw is rebuilt from the same frame with its real depth and
// measured camera matrix. Areas hidden from the drawn camera, and anything
// that has not moved, come from that eye's own real image one frame earlier.
#ifdef BVR_SYNC
cbuffer Sync : register(b2) {
    float4 syncShift;                  // this eye minus the drawn eye in camera axes, w = pixels per 1/metre
    float4 syncLens;                   // half angle tangents, clip depth row scale and offset
    float4 syncDepth;                  // depth texture size, reach grid size
    float4 syncPast[3],syncPastLens;   // this eye, last real image. z = usable, w = blend
    float4 syncPrev[3],syncPrevLens;   // drawn eye, previous image. z = usable
};
Texture2D<float2> reach : register(t4);
Texture2D pastImage : register(t5);
Texture2D<float> pastDepth : register(t6);
Texture2D prevImage : register(t7);
// Inverse metres are linear in the depth buffer value and in screen space.
float inverseAt(float2 uv) {
    int2 p=int2(clamp(uv*syncDepth.xy,0,syncDepth.xy-1));
    return max(0,(sceneDepth.Load(int3(p,0))-syncLens.z)/syncLens.w);
}
// Where a point seen by this eye at 1/distance w appears in the drawn image.
float2 drawnAt(float2 ndc,float w) {
    float2 p=(ndc*syncLens.xy+syncShift.xy*w)/((1+syncShift.z*w)*syncLens.xy);
    return .5+float2(.5,-.5)*p;
}
// The same point in an earlier image. z returns its expected 1/distance.
float3 earlier(float4 rows[3],float2 ndc,float w) {
    float4 p=float4(ndc*syncLens.xy,1,w);
    float3 q=float3(dot(rows[0],p),dot(rows[1],p),dot(rows[2],p));
    if(q.z<.05) return float3(-1,-1,0);
    return float3(.5+float2(.5,-.5)*q.xy/(q.z*syncLens.xy),w/q.z);
}
struct Hit {float w;float2 uv,side;bool hidden,torn;float cover,back;};
// Walk from the nearest surface which could cover this pixel to the farthest.
// The reach map bounds the walk, so open ground costs only a few reads.
Hit findSurface(float2 ndc,float2 uv) {
    Hit h;h.side=0;h.hidden=h.torn=false;h.cover=h.back=0;
    float2 range=reach.Load(int3(clamp(uv*syncDepth.zw,0,ceil(syncDepth.zw)-1),0));
    float span=(range.y-range.x)*syncShift.w;
    h.w=.5*(range.x+range.y);
    h.uv=drawnAt(ndc,h.w);
    [branch] if(span<.75) {
        h.w=inverseAt(h.uv);
        h.uv=drawnAt(ndc,h.w);
    } else {
    int steps=int(min(span>40?64:28,ceil(span*.7)+1));
    float stepW=(range.y-range.x)/steps;
    float gap=(2*stepW*syncShift.w+1)/syncShift.w;
    float before=range.y,beforeSurface=range.x;
    bool found=false;
    [loop] for(int i=0;i<=steps;++i) {
        float w=range.y-stepW*i;
        float surface=inverseAt(drawnAt(ndc,w));
        if(surface>=w) {
            found=true;
            if(i==0) h.w=surface;
            else if(surface-w>gap) {
                // A nearer edge blocks the drawn camera. Continue the ground
                // or unit behind it, never stretch the edge into the gap.
                h.hidden=true;h.w=beforeSurface;h.cover=surface;
            } else {
                float a=before-beforeSurface,b=surface-w;
                h.w=lerp(before,w,saturate(a/max(a+b,1e-9)));
                float exact=inverseAt(drawnAt(ndc,h.w));
                if(abs(exact-h.w)<gap) h.w=exact;
                // A small step may be a slope or the gap between two units
                // at nearly the same distance. The past image can tell.
                if(i>0 && (surface-before)*syncShift.w>.2 && (surface-beforeSurface)*syncShift.w>1.2) {h.torn=true;h.back=beforeSurface;h.cover=surface;}
            }
            break;
        }
        // The last column of a unit can lie between two steps: one still sees
        // it from too near, the next already looks past its edge.
        [branch] if(i>0 && beforeSurface>=w && beforeSurface<before) {
            float exact=inverseAt(drawnAt(ndc,beforeSurface));
            if(abs(exact-beforeSurface)*syncShift.w<.75) {found=true;h.w=exact;break;}
        }
        before=w;beforeSurface=surface;
    }
    if(!found) h.w=inverseAt(drawnAt(ndc,range.x));
    h.uv=drawnAt(ndc,h.w);
    h.side=h.uv;
    [branch] if(h.hidden || h.torn) {
        // Colour for an unseen gap comes from just beyond the blocking edge.
        // Stay clear of its smoothed rim, which still has some of its colour.
        float2 at=drawnAt(ndc,before),away=(drawnAt(ndc,h.cover)-at)*surface.xy;
        h.side=at+away/max(length(away),1e-3)*max(2,surface.y*.0014)/surface.xy;
        if(h.hidden) h.uv=h.side;
    }
    }
    return h;
}
float3 soft(Texture2D map,float2 uv) {
    float2 t=1/surface.xy;
    return sqrt(.25*(map.SampleLevel(linearClamp,uv+t,0).rgb+map.SampleLevel(linearClamp,uv-t,0).rgb+
        map.SampleLevel(linearClamp,uv+float2(t.x,-t.y),0).rgb+map.SampleLevel(linearClamp,uv+float2(-t.x,t.y),0).rgb));
}
float3 pastColour(float2 uv,float2 du,float2 dv) {
    float2 footprint=float2(length(float2(du.x,dv.x)),length(float2(du.y,dv.y)))*surface.xy;
    float3 colour;
    [branch] if(max(footprint.x,footprint.y)>1.1) {
        float2 a=du*.25,b=dv*.25;
        colour=.25*(pastImage.SampleLevel(linearClamp,uv+a+b,0).rgb+pastImage.SampleLevel(linearClamp,uv+a-b,0).rgb+
                    pastImage.SampleLevel(linearClamp,uv-a+b,0).rgb+pastImage.SampleLevel(linearClamp,uv-a-b,0).rgb);
    } else colour=pastImage.SampleLevel(linearClamp,uv,0).rgb;
    return colour;
}
float inside(float2 uv) {
    float2 edge=min(uv,1-uv);
    return smoothstep(0,.004,min(edge.x,edge.y));
}
// Panels are painted into the game image without depth. Never carry one to a
// shifted position, or it leaves a second edge beside the real panel.
float clearOfHud(float2 uv) {
    if(live.z>1.5) return 1; // The pictures hold no interface at all.
    float dist=1e6;
    [unroll] for(int i=0;i<8;i++) dist=min(dist,panelDistance(uv,previous[i],i));
    // Filtering spreads a panel by a pixel or two beyond its box.
    if(dist>3) return 1;
    return live.z>0?worldBehind(uv):0;
}
float pastInverse(float2 uv) {
    int2 at=int2(clamp(uv*syncDepth.xy,0,syncDepth.xy-1));
    return max(0,(pastDepth.Load(int3(at,0))-syncPastLens.x)/syncPastLens.y);
}
// The 1/distance from this eye of a point which its last image saw at old.
float carried(float2 ndc,float old) {
    float4 row=syncPast[2];
    float along=dot(row.xyz,float3(ndc*syncLens.xy,1));
    return old*along/max(1-old*row.w,.05);
}
// The rim of a unit is smoothed into what is behind it. When the camera moves
// the unit goes elsewhere, and its rim would stay behind as a thin line. Take
// the colour from just outside the rim. scale: pixels of movement per 1/metre.
float2 besideRim(float2 ndc,float2 uv,float w,float scale) {
    float2 toward=0;float moved=0;
    int2 at=int2(clamp(uv*syncDepth.xy,0,syncDepth.xy-1));
    [unroll] for(int i=0;i<8;++i) {
        int2 o=int2(i<4?(i&1?1:-1)*(i<2?2:0):(i&1?1:-1),i<4?(i&1?1:-1)*(i<2?0:2):(i&2?1:-1));
        float near=carried(ndc,max(0,(pastDepth.Load(int3(clamp(at+o,0,int2(syncDepth.xy)-1),0))-syncPastLens.x)/syncPastLens.y));
        float s=(near-w)*scale;
        if(s>.4) {toward+=normalize(float2(o));moved=max(moved,s);}
    }
    float size=length(toward);
    float2 away=uv-toward/max(size,.1)*2.5*smoothstep(.4,1,moved)/syncDepth.xy;
    // Between two units that nearly touch there is no room to step aside.
    if(size<=.1 || (carried(ndc,pastInverse(away))-w)*scale>.4) away=uv;
    return away;
}
// Find this pixel in the eye's own last picture. The camera moved far less
// since then than the eyes are apart, so hardly anything is hidden, and every
// edge is one that the game drew for this eye. False where the movement
// uncovered something new.
bool ownPicture(float2 ndc,float2 uv,inout float3 p) {
    float2 range=reach.Load(int3(clamp(uv*syncDepth.zw,0,ceil(syncDepth.zw)-1),0));
    float3 a=earlier(syncPast,ndc,range.y),b=earlier(syncPast,ndc,range.x);
    p=a;
    if(min(a.x,b.x)<-.5) return false;
    float px=length((a.xy-b.xy)*syncDepth.xy);
    [branch] if(px<.75) {
        p=earlier(syncPast,ndc,.5*(range.x+range.y));
        [unroll] for(int i=0;i<2;++i) p=earlier(syncPast,ndc,carried(ndc,pastInverse(p.xy)));
        return true;
    }
    int steps=int(min(40,ceil(px*1.4)+1));
    float stepW=(range.y-range.x)/steps,gap=2*stepW+(range.y-range.x)/px;
    [loop] for(int n=0;n<=steps;++n) {
        float w=range.y-stepW*n;
        p=earlier(syncPast,ndc,w);
        float found=carried(ndc,pastInverse(p.xy));
        if(found>=w) {
            if(n>0 && found-w>gap) return false;
            p=earlier(syncPast,ndc,found);
            // Just past the edge of a unit nothing of it is left.
            float again=carried(ndc,pastInverse(p.xy));
            if(abs(again-found)*px>1.2*(range.y-range.x)) return false;
            p.xy=besideRim(ndc,p.xy,found,px/(range.y-range.x));
            return true;
        }
    }
    float far=carried(ndc,pastInverse(b.xy));
    p=earlier(syncPast,ndc,far);
    p.xy=besideRim(ndc,p.xy,far,px/(range.y-range.x));
    return true;
}
float3 otherView(float2 ndc,float2 uv,float2 du,float2 dv,float nearest,float most,bool useless) {
    Hit h=findSurface(ndc,uv);
    // Close beside the edge of a unit there is nothing at the distance in
    // between. Treat it as part of the gap when this eye has a past image.
    [branch] if(h.torn && syncPastLens.z>0 && (useless || inside(earlier(syncPast,ndc,h.back).xy)>=1)) {h.hidden=true;h.w=h.back;h.uv=h.side;}
    float2 from=saturate(h.uv);
    // Past the border of the drawn image there is nothing to reproject.
    float seen=h.hidden && !useless?0:inside(h.uv),clear=1;
    [branch] if(live.x>0) {clear=clearOfHud(from);seen*=clear;}
    panelInScene=1-clear;
    float3 colour=sharpen(from,du,dv);
    [branch] if(syncPastLens.z>0 && !useless) {
        float3 p=earlier(syncPast,ndc,h.w);
        float known=inside(p.xy);
        [branch] if(live.x>0) known*=clearOfHud(p.xy);
        [branch] if(known>0) {
            int2 at=int2(clamp(p.xy*syncDepth.xy,0,syncDepth.xy-1));
            float old=max(0,(pastDepth.Load(int3(at,0))-syncPastLens.x)/syncPastLens.y);
            float off=abs(old-p.z)*syncShift.w;
            float steady=1;
            [branch] if(!h.hidden && syncPrevLens.z>0) {
                // Around the edge of a unit one source has to win, or the
                // edge is torn. If nothing moved, this eye's own picture has
                // the right, smooth edge although the depth can miss by a
                // fraction of a pixel. If it moved, the new image has it.
                float close=off,wide=off;
                [unroll] for(int n=0;n<8;++n) {
                    int2 o=int2(n<3?-1:n<6?1:0,n<6?n%3-1:n*2-13);
                    float beside=abs(max(0,(pastDepth.Load(int3(clamp(at+o,0,int2(syncDepth.xy)-1),0))-syncPastLens.x)/syncPastLens.y)-p.z)*syncShift.w;
                    close=min(close,beside);wide=max(wide,beside);
                }
                [branch] if(wide>1) {
                    float3 q=earlier(syncPrev,ndc,h.w),moved=abs(soft(image,from)-soft(prevImage,q.xy));
                    float same=inside(q.xy)*(1-smoothstep(.03,.09,max(moved.r,max(moved.g,moved.b))));
                    off=lerp(off,min(off,close),same);
                    steady=lerp(1,same,smoothstep(1,2,wide));
                }
            }
            [branch] if(h.hidden) {
                // Whatever stands in the gap is not known, only that it is
                // behind the blocking edge. Units stand in front of the
                // ground, so follow the past image to the surface it found.
                float scale=p.z/max(h.w,1e-6),limit=lerp(h.w,h.cover,.85)*scale;
                float found=old/max(scale,1e-6);
                [branch] if(old>p.z && old<limit) {
                    float3 q=earlier(syncPast,ndc,found);
                    int2 there=int2(clamp(q.xy*syncDepth.xy,0,syncDepth.xy-1));
                    float again=max(0,(pastDepth.Load(int3(there,0))-syncPastLens.x)/syncPastLens.y);
                    if(again<limit) p=q;
                    known=min(known,inside(p.xy));
                }
                // Even if the unit itself was here a moment ago: that is a
                // picture this eye really saw, not a colour from elsewhere.
                off=0;
            }
            known*=(1-smoothstep(1,2.5,off))*steady;
            // Spirits, smoke, spells and banners take the depth of whatever is
            // behind them. Rebuilding would throw them far aside on every
            // second frame. Where that jump could be visible keep this eye's
            // own real picture. The camera still moves on every frame.
            float still=smoothstep(2,7,(nearest-h.w)*syncShift.w);
            [branch] if(still<1 && known>0 && seen>0 && syncPastLens.w>0 && syncPrevLens.z>0) {
                float3 q=earlier(syncPrev,ndc,h.w);
                float3 change=abs(soft(image,from)-soft(prevImage,q.xy));
                still=max(still,inside(q.xy)*(1-smoothstep(.018,.05,max(change.r,max(change.g,change.b)))));
            }
            float weight=known*max(1-seen,still*(syncPastLens.w>0?1:0));
            panelInScene=min(panelInScene,1-known);
            [branch] if(weight>0) colour=lerp(colour,pastColour(p.xy,du,dv),weight);
        }
    }
    panelInScene=min(panelInScene,most);
    return colour;
}
float3 otherEye(float2 ndc,float2 uv,float2 du,float2 dv,float nearest) {
    // The eye's own last picture comes first. Its edges match those that it
    // shows on the next frame, so they do not flicker. The view still follows
    // the camera on every frame. Only what moves by itself waits a frame.
    float3 own=0;float mine=0;bool useless=false;
    [branch] if(syncPastLens.w>1.5 && syncPastLens.z>0) {
        float3 p=0;
        [branch] if(ownPicture(ndc,uv,p)) {
            mine=inside(p.xy);
            [branch] if(live.x>0 && mine>0) mine*=clearOfHud(p.xy);
            [branch] if(mine>0) own=pastColour(p.xy,du,dv);
        } else useless=true;
    }
    [branch] if(mine>=1) panelInScene=0;
    else own=lerp(otherView(ndc,uv,du,dv,nearest,1-mine,useless),own,mine);
    return own;
}
// Which parts of the screen are battlefield and which are interface? Compare
// two images from different eyes. Interface repeats at the same place on the
// screen. The battlefield repeats at the place given by its distance. Artwork
// that animates does neither, so it keeps its last answer.
float MaskPS(Vertex v) : SV_Target {
    float2 ndc=float2(2,-2)*v.uv+float2(-1,1);
    float before=prevImage.SampleLevel(linearClamp,v.uv,0).r*.985;
    Hit h=findSurface(ndc,v.uv);
    float3 p=earlier(syncPast,ndc,h.w);
    float3 s=abs(soft(image,v.uv)-soft(pastImage,v.uv)),w=abs(soft(image,h.uv)-soft(pastImage,p.xy));
    float lead=max(s.r,max(s.g,s.b))-max(w.r,max(w.g,w.b));
    if(h.hidden || inside(h.uv)<1 || inside(p.xy)<1) lead=0;
    float world=max(before,smoothstep(.010,.030,lead));
    return world*(1-.6*smoothstep(.010,.030,-lead));
}
// A tiny diagnostic image. Compare this eye's last real picture against the
// rebuilt one, and against the drawn picture with no parallax applied.
float4 CheckPS(Vertex v) : SV_Target {
    float2 ndc=float2(2,-2)*v.uv+float2(-1,1);
    ndc*=.8;
    float2 uv=.5+float2(.5,-.5)*ndc;
    Hit h=findSurface(ndc,uv);
    float3 p=earlier(syncPast,ndc,h.w);
    float valid=!h.hidden && inside(h.uv)>=1 && inside(p.xy)>=1?1:0;
    valid*=clearOfHud(uv)*clearOfHud(h.uv)*clearOfHud(p.xy);
    float3 real=soft(pastImage,p.xy);
    float3 a=abs(soft(image,h.uv)-real),b=abs(soft(image,uv)-real);
    // Judge only where parallax is visible. Plain ground and any remaining
    // screen-fixed interface look identical without a shift and prove nothing.
    if(dot(b,1./3)<.008) valid=0;
    return float4(dot(a,1./3),dot(b,1./3),h.hidden?1:0,1)*float4(valid.xxx,valid)+float4(0,0,h.hidden?1:0,0);
}
#endif
#ifdef BVR_REACH
cbuffer Sync : register(b2) {float4 syncShift,syncLens,syncDepth;};
Texture2D<float2> cells : register(t4);
// The game paints the bright line around a selected unit after the scene, so
// its pixels carry the depth of whatever is behind the unit. Give them the
// depth of the unit, or the line drifts off it and fills the gap beside it.
// disparity: depth row scale and offset, pixels per 1/metre, 1 = known.
int2 depthAt(int2 p,uint2 size) {
    p=clamp(p,0,int2(size)-1);
    if(surface.w>0) p.y=int(size.y)-1-p.y;
    return p;
}
float3 shade(int2 p,float2 size) {
    return sqrt(max(0,image.SampleLevel(linearClamp,(p+.5)/size,0).rgb));
}
float vivid(float3 c) {
    float top=max(c.r,max(c.g,c.b));
    return top<.35?0:1-min(c.r,min(c.g,c.b))/top;
}
float DepthCopyPS(Vertex v) : SV_Target {
    uint2 size;sceneDepth.GetDimensions(size.x,size.y);
    int2 p=int2(v.pos.xy);
    float z=sceneDepth.Load(int3(depthAt(p,size),0));
    [branch] if(disparity.w>0) {
        float3 c=shade(p,size);
        // Smoothed edge pixels mix the colour of a unit with what is behind
        // it, but have the depth of only one of them. The game also moves its
        // depth by a part of a pixel every frame. Go by the colour: a pixel
        // with any of the unit in it belongs to the unit, or it is thrown
        // aside and leaves a thin line beside the edge on every second frame.
        float here=(z-disparity.x)/disparity.y,step1=1.5/disparity.z,hi=here+step1,lo=here-step1,hiZ=z,loZ=z;
        int2 up=0,down=0;
        [unroll] for(int j=0;j<8;++j) {
            int2 o=int2(j<3?-1:j<6?1:0,j<6?j%3-1:j*2-13);
            float n=sceneDepth.Load(int3(depthAt(p+o,size),0)),w=(n-disparity.x)/disparity.y;
            if(w>hi) {hi=w;hiZ=n;up=o;}
            if(w<lo) {lo=w;loZ=n;down=o;}
        }
        [branch] if(any(up!=0)) {
            float3 behind=shade(p-up*2,size);
            float inner=(sceneDepth.Load(int3(depthAt(p+up*2,size),0))-disparity.x)/disparity.y;
            float3 unit=shade(p+up*(inner>here+step1?2:1),size),a=abs(c-behind),b=abs(unit-behind);
            float mixed=max(a.r,max(a.g,a.b)),full=max(b.r,max(b.g,b.b));
            float3 d=abs(c-unit);
            if(full>.04 && mixed>.25*(mixed+max(d.r,max(d.g,d.b)))) return hiZ;
        } else [branch] if(any(down!=0)) {
            float inner=(sceneDepth.Load(int3(depthAt(p-down*2,size),0))-disparity.x)/disparity.y;
            float3 behind=shade(p+down*2,size),unit=shade(p-down*2,size),a=abs(c-behind),b=abs(unit-behind);
            float mixed=max(a.r,max(a.g,a.b)),full=max(b.r,max(b.g,b.b));
            float3 d=abs(c-unit);
            if(inner>lo+step1 && full>.04 && mixed<.2*(mixed+max(d.r,max(d.g,d.b)))) return loZ;
        }
        float bright=vivid(c);
        // The smoothed rim of the line is paler than its middle.
        [unroll] for(int k=0;k<4;++k)
            bright=max(bright,vivid(shade(p+int2(k<2?k*2-1:0,k<2?0:k*2-5),size)));
        [branch] if(bright>.72) {
            float w=(z-disparity.x)/disparity.y,best=w+1.5/disparity.z,bestZ=z;
            float wide=max(2.5,size.y*.0024);int2 to=0;bool found=false;
            // Work outwards and stop at the first ring that meets the unit.
            // A side seen at a steep angle changes depth within a few
            // pixels, and the line belongs to the part that it touches.
            [loop] for(uint ring=1;ring<=5 && !found;++ring) {
                [loop] for(uint i=0;i<8;++i) {
                    float a=i*.7853982+(ring&1)*.3926991;
                    int2 o=int2(round(float2(cos(a),sin(a))*wide*ring*.2));
                    float n=sceneDepth.Load(int3(depthAt(p+o,size),0)),near=(n-disparity.x)/disparity.y;
                    if(near>best) {best=near;bestZ=n;to=o;found=true;}
                }
            }
            // A line has something else behind it. A wall of the same
            // colour, or bright ground beside a unit, does not count.
            [branch] if(found) {
                float2 dir=normalize(float2(to));
                float3 beyond=shade(p-int2(round(dir*(wide+2))),size),d=abs(c-beyond);
                float3 within=abs(c-shade(p+int2(round(dir*(wide+2))),size));
                float differs=min(max(d.r,max(d.g,d.b)),max(within.r,max(within.g,within.b)));
                if(differs>.07) z=bestZ;
            }
        }
    }
    return z;
}
// Nearest and farthest 1/distance in each 16 pixel cell.
float2 ReachPS(Vertex v) : SV_Target {
    int2 cell=int2(v.pos.xy);
    float lo=1e9,hi=0;
    [loop] for(int y=0;y<8;++y) [loop] for(int x=0;x<8;++x) {
        float2 at=(cell*16+int2(x,y)*2+1)/syncDepth.xy;
        float4 z=max(0,(sceneDepth.Gather(linearClamp,at)-syncLens.z)/syncLens.w);
        lo=min(lo,min(min(z.x,z.y),min(z.z,z.w)));
        hi=max(hi,max(max(z.x,z.y),max(z.z,z.w)));
    }
    return float2(lo,hi);
}
// Extend each cell by surfaces close enough to slide over it in this eye.
float2 SpreadPS(Vertex v) : SV_Target {
    int2 cell=int2(v.pos.xy),top=int2(ceil(syncDepth.zw))-1;
    float2 travel=float2(.5,-.5)*syncShift.xy/syncLens.xy*syncDepth.zw;
    float far=length(travel);
    float2 dir=far>0?travel/far:float2(1,0),side=float2(-dir.y,dir.x);
    float2 r=float2(1e9,0);
    [loop] for(int k=-1;k<=40;++k) {
        float2 near=float2(1e9,0);
        [unroll] for(int j=-1;j<=1;++j) {
            float2 c=cells.Load(int3(clamp(cell+int2(round(dir*k+side*j)),0,top),0));
            near=float2(min(near.x,c.x),max(near.y,c.y));
        }
        if(k<2 || near.y*far>=k-2) r=float2(min(r.x,near.x),max(r.y,near.y));
    }
    return float2(r.x,min(r.y,40/max(far,1e-6)));
}
#endif
