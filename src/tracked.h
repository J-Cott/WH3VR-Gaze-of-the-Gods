#pragma once
#include "wrist.h"
#include "tracked_vs.h"
#include "tracked_ps.h"
#include "marker.h"
#include "mist.h"
#include "portal.h"
#include "mesh_vs.h"
#include "controller_ps.h"
#include "bone_ps.h"
#include "meshes.h"
#include <wrl/client.h>
#include <vector>

namespace bvr {
struct Shape {
    V centre,x,y,z;
    float extent;
    V colour;
    float emission;
};
struct TrackedScene {
    std::vector<Shape> parts;
    V beamStart{},beamEnd{},indexTip{},indexBase{};
    // The unit that the player controls: its sword, shield and strength.
    struct Fighter {
        bool on=false,sword=false,beam=false,block=false,heavy=false;
        float health=1,stamina=1,ammo=-1;
    } fighter;
    int marker=0;
    UINT ghosts=0,handParts=0;
    bool beam=false,iconMarker=false;
    // Vapour that stays behind in the room for a moment as a hand moves on.
    struct Wisp {V pos{},drift{};float age=0,life=0,size=0,seed=0;};
    static constexpr int wispCount=36;
    Wisp wisps[wispCount]{};
    UINT mist=0,rings=0;
    float clock=0;
    unsigned dice=2463534242u;
    float roll() {dice^=dice<<13;dice^=dice>>17;dice^=dice<<5;return float(dice&0xffffff)/16777216.f;}
    void breathe(const Wrist& wrist,const Controls& cfg,Pose viewer,float dt) {
        mist=0;
        clock=std::fmod(clock+dt,1200.f);
        if(cfg.model!=Controls::Bones) {for(auto& w:wisps) w.life=0;return;}
        const float strength=.10f+.05f*cfg.laser.opacity;
        for(int i=0;i<wispCount;++i) {
            auto& w=wisps[i];
            const int hand=i&1;
            w.age+=dt;
            if(w.age>=w.life) {
                const bool first=w.life<=0;
                w.life=0;
                if(!wrist.tracked[hand]) continue;
                auto b=head(wrist.grips[hand].orientation);
                auto spread=[&](float r) {return (roll()*2-1)*r;};
                w.pos=vec(wrist.grips[hand].position)+b.right*spread(.034f)+b.up*spread(.045f)+b.forward*(roll()*.15f-.07f);
                w.drift={spread(.012f),.012f+.022f*roll(),spread(.012f)};
                w.life=1.5f+1.7f*roll();w.age=first?w.life*roll():0;
                w.seed=roll();
                w.size=w.seed>.8f?.0011f+.0012f*roll():.024f+.022f*roll();
            }
            w.pos=w.pos+w.drift*dt;
            float t=w.age/w.life,fade=std::min(1.f,t*4)*(1-t)*(1-t*.3f);
            const bool mote=w.seed>.8f;
            float size=mote?w.size:w.size*(.7f+1.1f*t);
            const V tint=w.seed<.22f || w.seed>.9f?V{1,.80f,.46f}:V{.42f,.96f,.88f};
            parts.push_back({w.pos,viewer.axes.right*size,viewer.axes.up*(mote?size:size*1.35f),
                             {w.seed,clock*(.5f+w.seed)+w.seed*6,mote?fade*1.6f:strength*fade*2.2f},-1,tint,-3});
            ++mist;
        }
    }
    // The ring behind each hand with a faint small view of its wheel.
    void portals(const Wrist& wrist,Pose viewer) {
        rings=0;
        for(int i=0;i<2;i++) {
            const auto& p=wrist.portals[i];
            if(p.fade<=0) continue;
            const Basis b=level((p.place-viewer.pos).unit());
            const float size=.047f*(.7f+.3f*p.fade)*(1+.22f*p.gaze);
            const auto& c=p.crop;
            parts.push_back({p.place,b.right*size,b.up*size,{p.filled?p.fade:-p.fade,p.gaze,float(i)},-1,{c.x,c.y+c.rise,c.dx},c.dy-c.rise});
            ++rings;
        }
    }
    void oval(V c,V x,V y,V z,V color,float light=0) {
        parts.push_back({c,x,y,z,0,color,light});
    }
    void segment(V a,V b,float r,V color,float light=0) {
        V axis=b-a;
        float len=std::sqrt(axis.dot(axis));
        if(len<.00001f) return;
        V z=axis*(1/len);
        V x=z.cross(std::abs(z.y)<.98f?V{0,1,0}:V{1,0,0}).unit();
        parts.push_back({(a+b)*.5f,x*r,z.cross(x)*r,z*r,len/(2*r),color,light});
    }
    // Position comes from the grip, but align both models to the same
    // physical forward axis as the working laser. Trim in local space only.
    static Basis aligned(XrQuaternionf orientation,const Laser& l,bool rightHand) {
        auto b=head(orientation);
        constexpr float deg=.01745329252f;
        float mirror=rightHand?1.f:-1.f;
        float c=std::cos(l.pitch*deg),s=std::sin(l.pitch*deg);
        b={b.right,b.up*c-b.forward*s,b.forward*c+b.up*s};
        c=std::cos(l.yaw*deg);s=mirror*std::sin(l.yaw*deg);
        return tilt({b.right*c-b.forward*s,b.up,b.forward*c+b.right*s},mirror*l.roll*deg);
    }
    // One rigid piece of a model: a range of indices and its place in the room.
    struct Limb {float row[3][4];float tint[4];};
    enum Kind {LeftPart,RightPart=LeftPart+6,Bone=RightPart+6,Kinds=Bone+4};
    std::vector<Limb> limbs[Kinds];
    int limbCount() const {int n=0;for(auto& l:limbs) n+=int(l.size());return n;}
    static Limb place(V origin,V x,V y,V z,V color={},float strength=0) {
        return {{{x.x,y.x,z.x,origin.x},{x.y,y.y,z.y,origin.y},{x.z,y.z,z.z,origin.z}},{color.x,color.y,color.z,strength}};
    }
    static Limb moved(const Limb& a,const float (&m)[12],float amount) {
        // Small travel and tilt. Interpolate from rest towards the pressed pose.
        float b[3][4];
        for(int i=0;i<3;i++) for(int j=0;j<4;j++) {
            float rest=i==j?1.f:0.f;b[i][j]=rest+(m[4*i+j]-rest)*amount;
        }
        Limb out=a;
        for(int i=0;i<3;i++) for(int j=0;j<4;j++)
            out.row[i][j]=a.row[i][0]*b[0][j]+a.row[i][1]*b[1][j]+a.row[i][2]*b[2][j]+(j==3?a.row[i][3]:0);
        return out;
    }
    void controller(XrPosef grip,const Laser& l,bool rightHand,float trigger,float squeeze,const Wrist& input) {
        auto b=aligned(grip.orientation,l,rightHand);
        const auto& moves=rightHand?rightMoves:leftMoves;
        const V accent{.03f,.62f,.55f},gold{1,.42f,.06f};
        const auto body=place(vec(grip.position),b.right,b.up,b.forward*-1.f);
        const float press[6]={0,float(rightHand?input.aDown:input.xDown),float(rightHand?input.bDown:input.yDown),
                              std::clamp(squeeze,0.f,1.f),std::clamp(trigger,0.f,1.f),0};
        for(int i=0;i<6;i++) {
            auto part=i && i<5?moved(body,moves[i],press[i]):body;
            const V color=i==3?gold:accent;
            float lit=i==3?(squeeze>.57f?.85f:0.f):i==4?(trigger>.54f?.85f:0.f):i<3?press[i]*.9f:0.f;
            if(i==5) {
                auto axes=input.stickPos[int(rightHand)];
                bool click=rightHand?input.rightClick:input.leftClick;
                if(click) part=moved(part,moves[8],1);
                part=moved(moved(part,moves[6],axes.x),moves[7],-axes.y);
                lit=click?.9f:0.f;
            }
            part.tint[0]=color.x;part.tint[1]=color.y;part.tint[2]=color.z;part.tint[3]=lit;
            limbs[(rightHand?RightPart:LeftPart)+i].push_back(part);
        }
    }
    void skeleton(XrPosef grip,Basis basis,bool rightHand,float trigger,float squeeze,const Wrist& input) {
        // Metres outside this function, local dimensions in millimetres.
        V base=vec(grip.position);
        float sign=rightHand?1.f:-1.f;
        V x=basis.right*(sign*.001f),y=basis.up*.001f,z=basis.forward*(-.001f);
        auto at=[&](float a,float b,float c){return base+x*a+y*b+z*c;};
        trigger=std::clamp(trigger,0.f,1.f);squeeze=std::clamp(squeeze,0.f,1.f);
        limbs[Bone].push_back(place(base,x*1000,y*1000,z*1000,{1,0,0}));
        // kind 0 to 2 from the knuckle outwards, all modelled along -z.
        auto bone=[&](int kind,V a,V b,V side,float girth) {
            V axis=a-b;float length=std::sqrt(axis.dot(axis));
            if(length<1e-5f) return;
            V w=axis*(1/length);
            side=(side-w*side.dot(w)).unit();
            limbs[Bone+1+kind].push_back(place(a,side.cross(w)*(sign*girth),side*girth,w*(length/phalanxLength[kind]),{0,0,0}));
        };
        const V up=y*1000;
        for(int i=0;i<4;i++) {
            float h=27-18*i,len=i==0?1.f:i==1?1.07f:i==2?.98f:.83f;
            V knuckle=at(26-(i-1.5f)*(i-1.5f),h,-10+3*i);
            float curl=i==0?.09f+.91f*trigger:.66f+.34f*squeeze;
            V p=knuckle;
            // Keep the same projected target while lining up the entire
            // active index finger with the beam, even during a trigger drag.
            bool pointing=i==0 && rightHand!=input.beamLeft && beam;
            V toward=pointing?(beamEnd-knuckle).unit():V{};
            if(pointing) indexBase=knuckle;
            for(int j=0;j<3;++j) {
                float angle=.09f+curl*(.61f+1.17f*j);
                float length=(j==0?37.f:j==1?24.f:19.f)*len;
                V end=p+(x*(-std::sin(angle))-z*std::cos(angle)+y*((1.5f-i)*.042f))*length;
                if(pointing) end=p+toward*(length*.001f);
                else if(!i && !rightHand && trigger<.15f && input.oriented[0])
                    end=p+head(input.aims[0].orientation).forward*(length*.001f);
                bone(j,p,end,up,i==3?.88f:1.f);
                p=end;
            }
            if(pointing) {
                indexTip=p;
                if((beamEnd-p).dot(toward)>.01f) beamStart=p;
                else beam=false;
            }
        }
        // The thumb rests against the index finger and follows the grip.
        V joint=at(-10,30,26),middle=at(-23+3*squeeze,38-2*squeeze,-1),tip=at(-16+4*squeeze,35-3*squeeze,-23);
        bone(0,joint,middle,z*1000,1.12f);bone(2,middle,tip,z*1000,1.3f);
    }
    // A leaf blade, thin along the palm and wide along the knuckles.
    void sword(const XrPosef& grip,int tilt) {
        const Basis b=swordPose(grip,tilt);
        const V fist=vec(grip.position),axis=b.forward,edge=b.up,flat=b.right;
        auto at=[&](float along,float across=0) {return fist+axis*along+edge*across;};
        const V steel=fighter.heavy?V{1,.62f,.20f}:V{.60f,.64f,.70f},brass{.42f,.25f,.075f},leather{.16f,.075f,.035f};
        oval(at(.455f),flat*.0042f,edge*.0245f,axis*.40f,steel,fighter.heavy?.55f:0);
        // The ridge along the middle catches the light.
        oval(at(.40f),flat*.0062f,edge*.0050f,axis*.33f,steel*(fighter.heavy?1.15f:.72f),fighter.heavy?.6f:0);
        segment(at(.062f,-.088f),at(.062f,.088f),.0088f,brass);
        segment(at(-.055f),at(.055f),.0135f,leather);
        oval(at(-.072f),flat*.021f,edge*.021f,axis*.017f,brass);
    }
    // While the unit guards: a thin ring of light, so that the view stays free.
    void ward(V middle,Pose viewer) {
        const Basis b=level((middle-viewer.pos).unit());
        constexpr int sides=12;
        constexpr float r=.185f,step=6.28318531f/sides;
        auto at=[&](int i) {return middle+b.right*(r*std::cos(i*step))+b.up*(r*std::sin(i*step));};
        const float pulse=.75f+.25f*std::sin(clock*7);
        for(int i=0;i<sides;i++) segment(at(i),at(i+1),.0036f,V{.10f,.80f,.72f}*pulse,1);
    }
    // Health, stamina and shots left, floating above the left hand.
    void gauges(const XrPosef& grip,Pose viewer) {
        const V place=vec(grip.position)+V{0,.105f,0};
        const Basis b=level((place-viewer.pos).unit());
        auto bar=[&](int row,float amount,V colour) {
            const V left=place-b.right*.062f+b.up*(.0135f*(1-row)),right=left+b.right*.124f;
            segment(left,right,.0046f,{.012f,.012f,.016f},1);
            amount=std::clamp(amount,0.f,1.f);
            // A little nearer, so that the colour lies on the dark groove.
            const V near1=left-b.forward*.0035f;
            if(amount>.01f) segment(near1,near1+b.right*(.124f*amount),.0040f,colour,1);
        };
        bar(0,fighter.health,fighter.health<.3f?V{1,.05f,.02f}:V{.72f,.035f,.03f});
        bar(1,fighter.stamina,fighter.stamina<.25f?V{.55f,.30f,.05f}:V{.95f,.60f,.08f});
        if(fighter.ammo>=0) bar(2,fighter.ammo,{.16f,.42f,.85f});
    }
    // Replace just the facing dot, keeping the ground ring and beam end.
    // The hotspot is shared in world space by both eyes.
    void placeIcon(Pose viewer,float hotX,float hotY) {
        if(!beam || !marker || iconMarker) return;
        auto& quad=parts[parts.size()-rings-mist-1];
        V delta=beamEnd-viewer.pos;
        float size=.032f*std::sqrt(delta.dot(delta));
        V x=viewer.axes.right*size,y=viewer.axes.up*size;
        quad={beamEnd+x*(1-2*hotX)+y*(2*hotY-1),x,y,{7,1,0},-1,{1,1,1},-2};
        iconMarker=true;
    }
    // ground: where the laser meets the map. blocked: the game cannot be clicked there.
    void build(const Wrist& wrist,const Controls& cfg,Pose viewer,bool targetValid,float reach=0,float dt=0,const V* ground=nullptr,bool blocked=false) {
        shape(wrist,cfg,viewer,targetValid,reach,ground,blocked);
        breathe(wrist,cfg,viewer,std::clamp(dt,0.f,.05f));
        portals(wrist,viewer);
    }
    void shape(const Wrist& wrist,const Controls& cfg,Pose viewer,bool targetValid,float reach,const V* ground,bool blocked) {
        parts.clear();iconMarker=false;beam=false;marker=ghosts=0;
        for(auto& l:limbs) l.clear();
        const auto& l=cfg.laser;
        if(!reach) reach=l.distance();
        beamStart=wrist.rayStart;
        V ray=wrist.ray;
        float denom=ray.dot(viewer.axes.forward);
        bool hit=targetValid;
        if(wrist.aimValid && !wrist.mapVisible && (cfg.touch||wrist.open) && denom>.001f) {
            float t=(reach-(beamStart-viewer.pos).dot(viewer.axes.forward))/denom;
            beam=t>0;
            beamEnd=beamStart+ray*t;
            if(fighter.on && !fighter.beam) beam=false;
            if(wrist.visible) ground=nullptr;
            if(ground) {beamEnd=*ground;beam=true;}
            if(wrist.visible) {
                const auto& p=wrist.panel;
                bool onPanel=p.u>=0 && p.v>=0 && p.u<1 && p.v<1;
                if(onPanel) beamEnd=p.origin+p.right*(p.u-.5f)+p.up*(.5f-p.v);
                hit=onPanel && (wrist.magic?wrist.spell.x>=0:p.hover!=Command::None);
            }
        }
        if(cfg.model!=Controls::Hidden) for(int i=0;i<2;i++) {
            if(!wrist.tracked[i]) continue;
            auto orientation=wrist.oriented[i]?wrist.aims[i].orientation:wrist.grips[i].orientation;
            const bool grips=i?fighter.sword:fighter.block;
            const float pull=grips?1.f:i?wrist.rightPull:wrist.leftPull,hold=grips?1.f:i?wrist.rightHold:wrist.leftGrip;
            if(cfg.model==Controls::Bones) skeleton(wrist.grips[i],aligned(orientation,l,i!=0),i!=0,pull,hold,wrist);
            else controller(wrist.grips[i],l,i!=0,pull,hold,wrist);
        }
        handParts=UINT(limbCount());
        if(cfg.model==Controls::Bones) {
            ghosts=handParts;
            for(int k=Bone;k<Kinds;k++) for(auto& limb:limbs[k]) limb.tint[3]=Laser::ghost(l.opacity);
        }
        if(fighter.on) {
            if(fighter.sword && wrist.tracked[1]) sword(wrist.grips[1],cfg.swordTilt);
            // In front of the left hand, or around the sword held across.
            if(fighter.block) {
                const int hand=wrist.leftGrip>.5f || !fighter.sword?0:1;
                const Basis b=swordPose(wrist.grips[hand],cfg.swordTilt);
                if(wrist.tracked[hand]) ward(vec(wrist.grips[hand].position)+(hand?b.forward*.36f:viewer.axes.forward*.09f),viewer);
            }
            if(wrist.tracked[0]) gauges(wrist.grips[0],viewer);
        }
        V line=beamEnd-beamStart;
        if(!beam || line.dot(line)<.000025f) {beam=false;return;}
        V color=hit?(wrist.order?V{1,.28f,.05f}:(wrist.beamLeft?wrist.leftDown:wrist.select)?V{1,.81f,.11f}:Laser::palette[l.colour]):V{.44f,.46f,.51f};
        float farScale=wrist.visible?1.f:reach*.5f;
        float thickness=l.thickness();
        if(ground) farScale=std::sqrt((beamEnd-viewer.pos).dot(beamEnd-viewer.pos))*.5f;
        // Taper the beam so its far end stays visible at long range.
        segment(beamStart,beamEnd,.00145f*thickness,color,1+std::max(1.f,.62f*farScale));
        if(ground && (hit || blocked)) {
            // A ring lying on the map around the exact place, and a dot which
            // keeps its size when the map is seen at a shallow angle.
            const float away=farScale*2;
            V side{viewer.axes.right.x,0,viewer.axes.right.z};
            side=side.dot(side)>1.e-6f?side.unit():V{1,0,0};
            const V ahead{-side.z,0,side.x};
            const V ink=hit?color:V{.62f,.05f,.035f};
            parts.push_back({beamEnd,side*(.042f*away),ahead*(.042f*away),
                             {hit?4.f:5.f,std::sqrt(thickness),float(wrist.orderRing)},-1,ink,-2});
            parts.push_back({beamEnd,viewer.axes.right*(.0070f*away),viewer.axes.up*(.0070f*away),{6,1,0},-1,hit?V{1,.95f,.80f}:ink,-2});
            marker=2;
        } else if(hit) {
            // One eye-facing quad covers the centre, outlined reticle and
            // queued-order indicator. The pixel shader draws all three.
            float size=wrist.visible?.012f:.038f*farScale;
            int ring=wrist.visible?0:wrist.orderRing;
            parts.push_back({beamEnd,viewer.axes.right*size,viewer.axes.up*size,
                             {wrist.visible?3.f:float(l.reticle),std::sqrt(thickness),float(ring)},-1,color,-2});
            marker=1;
        }
    }
};
struct ModelPass {
    using Buffer=Microsoft::WRL::ComPtr<ID3D11Buffer>;
    Microsoft::WRL::ComPtr<ID3D11VertexShader> vs;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> ps,marker,vapour,portal;
    Microsoft::WRL::ComPtr<ID3D11InputLayout> layout;
    Microsoft::WRL::ComPtr<ID3D11RasterizerState> raster;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilView> depth;
    Microsoft::WRL::ComPtr<ID3D11BlendState> translucent;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilState> nearest,behind;
    Buffer indices,shapes,camera,vertices;
    static constexpr UINT bands=9,sides=14,indexCount=bands*sides*6;
    unsigned width=0,height=0;
    static constexpr UINT maxParts=64,maxLimbs=64;
    // The models: left and right controller, then the bones of a hand.
    Microsoft::WRL::ComPtr<ID3D11VertexShader> meshVs;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> plastic,bone;
    Microsoft::WRL::ComPtr<ID3D11InputLayout> meshLayout;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> letters[2];
    Microsoft::WRL::ComPtr<ID3D11SamplerState> smooth;
    Buffer meshVertices[3],meshIndices[3],limbs;
    bool initMeshes(ID3D11Device* dev) {
        D3D11_INPUT_ELEMENT_DESC f[]={
            {"POSITION",0,DXGI_FORMAT_R16G16B16A16_SNORM,0,0,D3D11_INPUT_PER_VERTEX_DATA,0},
            {"NORMAL",0,DXGI_FORMAT_R8G8B8A8_SNORM,0,8,D3D11_INPUT_PER_VERTEX_DATA,0},
            {"TEXCOORD",0,DXGI_FORMAT_R16G16_SNORM,0,12,D3D11_INPUT_PER_VERTEX_DATA,0},
            {"LIMB",0,DXGI_FORMAT_R32G32B32A32_FLOAT,1,0,D3D11_INPUT_PER_INSTANCE_DATA,1},
            {"LIMB",1,DXGI_FORMAT_R32G32B32A32_FLOAT,1,16,D3D11_INPUT_PER_INSTANCE_DATA,1},
            {"LIMB",2,DXGI_FORMAT_R32G32B32A32_FLOAT,1,32,D3D11_INPUT_PER_INSTANCE_DATA,1},
            {"LIMB",3,DXGI_FORMAT_R32G32B32A32_FLOAT,1,48,D3D11_INPUT_PER_INSTANCE_DATA,1}};
        if(FAILED(dev->CreateVertexShader(bvr_mesh_vs,sizeof(bvr_mesh_vs),nullptr,&meshVs)) ||
           FAILED(dev->CreatePixelShader(bvr_controller,sizeof(bvr_controller),nullptr,&plastic)) ||
           FAILED(dev->CreatePixelShader(bvr_bone,sizeof(bvr_bone),nullptr,&bone)) ||
           FAILED(dev->CreateInputLayout(f,7,bvr_mesh_vs,sizeof(bvr_mesh_vs),&meshLayout))) return false;
        auto fixed=[&](Buffer& out,const void* data,UINT bytes,UINT type) {
            D3D11_BUFFER_DESC b{};b.ByteWidth=bytes;b.BindFlags=type;b.Usage=data?D3D11_USAGE_IMMUTABLE:D3D11_USAGE_DEFAULT;
            D3D11_SUBRESOURCE_DATA src{data,0,0};
            return SUCCEEDED(dev->CreateBuffer(&b,data?&src:nullptr,&out));
        };
        constexpr UINT V=D3D11_BIND_VERTEX_BUFFER,I=D3D11_BIND_INDEX_BUFFER;
        if(!fixed(meshVertices[0],leftVertices,sizeof leftVertices,V) || !fixed(meshIndices[0],leftIndices,sizeof leftIndices,I) ||
           !fixed(meshVertices[1],rightVertices,sizeof rightVertices,V) || !fixed(meshIndices[1],rightIndices,sizeof rightIndices,I) ||
           !fixed(meshVertices[2],handVertices,sizeof handVertices,V) || !fixed(meshIndices[2],handIndices,sizeof handIndices,I) ||
           !fixed(limbs,nullptr,sizeof(TrackedScene::Limb)*maxLimbs,V)) return false;
        for(int i=0;i<2;i++) {
            D3D11_TEXTURE2D_DESC t{};t.Width=markWidth;t.Height=markHeight;t.MipLevels=t.ArraySize=t.SampleDesc.Count=1;
            t.Format=DXGI_FORMAT_R8_UNORM;t.BindFlags=D3D11_BIND_SHADER_RESOURCE;t.Usage=D3D11_USAGE_IMMUTABLE;
            D3D11_SUBRESOURCE_DATA src{i?rightMarks:leftMarks,markWidth,0};
            Microsoft::WRL::ComPtr<ID3D11Texture2D> tex;
            if(FAILED(dev->CreateTexture2D(&t,&src,&tex)) || FAILED(dev->CreateShaderResourceView(tex.Get(),nullptr,&letters[i]))) return false;
        }
        D3D11_SAMPLER_DESC s{};s.Filter=D3D11_FILTER_MIN_MAG_MIP_LINEAR;s.ComparisonFunc=D3D11_COMPARISON_NEVER;
        s.AddressU=s.AddressV=s.AddressW=D3D11_TEXTURE_ADDRESS_CLAMP;
        return SUCCEEDED(dev->CreateSamplerState(&s,&smooth));
    }
    void drawMeshes(ID3D11DeviceContext* ctx,ID3D11RenderTargetView* target,const TrackedScene& scene) {
        std::vector<TrackedScene::Limb> all;all.reserve(maxLimbs);
        UINT start[TrackedScene::Kinds]{};
        for(int k=0;k<TrackedScene::Kinds;k++) {
            start[k]=UINT(all.size());
            for(auto& l:scene.limbs[k]) if(all.size()<maxLimbs) all.push_back(l);
        }
        if(all.empty()) return;
        D3D11_BOX region{0,0,0,UINT(all.size()*sizeof all[0]),1,1};
        ctx->UpdateSubresource(limbs.Get(),0,&region,all.data(),0,0);
        ctx->IASetInputLayout(meshLayout.Get());
        ctx->VSSetShader(meshVs.Get(),nullptr,0);
        ctx->PSSetSamplers(0,1,smooth.GetAddressOf());
        auto issue=[&](int k) {
            const int mesh=k<TrackedScene::RightPart?0:k<TrackedScene::Bone?1:2;
            const int* range=mesh==0?leftRanges[k]:mesh==1?rightRanges[k-TrackedScene::RightPart]:handRanges[k-TrackedScene::Bone];
            ID3D11Buffer* streams[]={meshVertices[mesh].Get(),limbs.Get()};
            UINT strides[]={16,sizeof(TrackedScene::Limb)},offsets[]={0,0};
            ctx->IASetVertexBuffers(0,2,streams,strides,offsets);
            ctx->IASetIndexBuffer(meshIndices[mesh].Get(),DXGI_FORMAT_R16_UINT,0);
            ctx->DrawIndexedInstanced(UINT(range[1]),UINT(scene.limbs[k].size()),UINT(range[0]),0,start[k]);
        };
        ctx->PSSetShader(plastic.Get(),nullptr,0);
        for(int k=0;k<TrackedScene::Bone;k++) if(!scene.limbs[k].empty()) {
            ctx->PSSetShaderResources(0,1,letters[k>=TrackedScene::RightPart].GetAddressOf());
            issue(k);
        }
        if(!scene.ghosts) return;
        // Lay down the nearest surface first, so that rear faces and
        // overlapping joints cannot add up to opaque blobs.
        ctx->OMSetRenderTargets(0,nullptr,depth.Get());
        ctx->PSSetShader(nullptr,nullptr,0);
        for(int k=TrackedScene::Bone;k<TrackedScene::Kinds;k++) if(!scene.limbs[k].empty()) issue(k);
        ctx->OMSetRenderTargets(1,&target,depth.Get());
        ctx->PSSetShader(bone.Get(),nullptr,0);
        ctx->OMSetDepthStencilState(nearest.Get(),0);
        ctx->OMSetBlendState(translucent.Get(),nullptr,~0u);
        for(int k=TrackedScene::Bone;k<TrackedScene::Kinds;k++) if(!scene.limbs[k].empty()) issue(k);
        ctx->OMSetBlendState(nullptr,nullptr,~0u);
        ctx->OMSetDepthStencilState(nullptr,0);
    }
    bool init(ID3D11Device* dev) {
        if(!initMeshes(dev)) return false;
        if(FAILED(dev->CreateVertexShader(bvr_tracked_vs,sizeof(bvr_tracked_vs),nullptr,&vs)) ||
           FAILED(dev->CreatePixelShader(bvr_mist,sizeof(bvr_mist),nullptr,&vapour)) ||
           FAILED(dev->CreatePixelShader(bvr_portal,sizeof(bvr_portal),nullptr,&portal)) ||
           FAILED(dev->CreatePixelShader(bvr_marker,sizeof(bvr_marker),nullptr,&marker)) ||
           FAILED(dev->CreatePixelShader(bvr_tracked_ps,sizeof(bvr_tracked_ps),nullptr,&ps))) return false;
        D3D11_RASTERIZER_DESC rd{};rd.FillMode=D3D11_FILL_SOLID;rd.CullMode=D3D11_CULL_NONE;rd.DepthClipEnable=TRUE;
        if(FAILED(dev->CreateRasterizerState(&rd,&raster))) return false;
        D3D11_BLEND_DESC blend{};
        auto& rt=blend.RenderTarget[0];rt.BlendEnable=TRUE;
        rt.SrcBlend=D3D11_BLEND_SRC_ALPHA;rt.DestBlend=D3D11_BLEND_INV_SRC_ALPHA;
        rt.SrcBlendAlpha=D3D11_BLEND_ONE;rt.DestBlendAlpha=D3D11_BLEND_INV_SRC_ALPHA;
        rt.BlendOp=rt.BlendOpAlpha=D3D11_BLEND_OP_ADD;rt.RenderTargetWriteMask=D3D11_COLOR_WRITE_ENABLE_ALL;
        D3D11_DEPTH_STENCIL_DESC dd{};
        dd.DepthEnable=TRUE;dd.DepthFunc=D3D11_COMPARISON_EQUAL;dd.DepthWriteMask=D3D11_DEPTH_WRITE_MASK_ZERO;
        if(FAILED(dev->CreateBlendState(&blend,&translucent)) ||
           FAILED(dev->CreateDepthStencilState(&dd,&nearest))) return false;
        dd.DepthFunc=D3D11_COMPARISON_LESS_EQUAL;
        if(FAILED(dev->CreateDepthStencilState(&dd,&behind))) return false;
        D3D11_INPUT_ELEMENT_DESC fields[8]{};
        for(UINT i=0;i<7;i++) {
            fields[i]={i==0?"POSITION":i==5?"COLOR":"TEXCOORD",i==0||i==5?0:i==6?4:i-1,
                       i==4||i==6?DXGI_FORMAT_R32_FLOAT:DXGI_FORMAT_R32G32B32_FLOAT,
                       0,D3D11_APPEND_ALIGNED_ELEMENT,D3D11_INPUT_PER_INSTANCE_DATA,1};
        }
        fields[7]={"TEXCOORD",5,DXGI_FORMAT_R32G32B32A32_FLOAT,1,0,D3D11_INPUT_PER_VERTEX_DATA,0};
        if(FAILED(dev->CreateInputLayout(fields,8,bvr_tracked_vs,sizeof(bvr_tracked_vs),&layout))) return false;
        std::vector<unsigned short> elements;
        struct Vertex {V normal;float sign;};
        std::vector<Vertex> directions;
        for(int i=0;i<=bands;i++) {
            float phi=((i-(i>4))*3.14159265f/(bands-1))-1.570796327f;
            for(int j=0;j<=sides;j++) {
                float a=j*6.283185307f/sides;
                directions.push_back({{std::cos(phi)*std::cos(a),std::cos(phi)*std::sin(a),std::sin(phi)},i>4?1.f:-1.f});
            }
        }
        for(int i=0;i<bands;i++) for(int j=0;j<sides;j++) {
            int k=i*(sides+1)+j;
            for(int n:{0,1,int(sides+1),int(sides+1),1,int(sides+2)}) elements.push_back((unsigned short)(k+n));
        }
        auto buffer=[&](Buffer& out,UINT bytes,UINT type,const void* data=nullptr) {
            D3D11_BUFFER_DESC b{};b.ByteWidth=bytes;b.BindFlags=type;
            D3D11_SUBRESOURCE_DATA src{data,0,0};
            return SUCCEEDED(dev->CreateBuffer(&b,data?&src:nullptr,&out));
        };
        return buffer(indices,UINT(elements.size()*2),D3D11_BIND_INDEX_BUFFER,elements.data()) &&
               buffer(vertices,UINT(directions.size()*sizeof(Vertex)),D3D11_BIND_VERTEX_BUFFER,directions.data()) &&
               buffer(shapes,sizeof(Shape)*maxParts,D3D11_BIND_VERTEX_BUFFER) &&
               buffer(camera,80,D3D11_BIND_CONSTANT_BUFFER);
    }
    bool draw(ID3D11Device* dev,ID3D11DeviceContext* ctx,ID3D11RenderTargetView* target,
              const TrackedScene& scene,const XrView& view,const Projection& p,UINT w,UINT h,
              ID3D11ShaderResourceView* picture=nullptr) {
        if(scene.parts.empty() && !scene.handParts) return true;
        if(scene.parts.size()>maxParts) return false;
        if(scene.handParts && (!depth || width!=w || height!=h)) {
            D3D11_TEXTURE2D_DESC d{};d.Width=w;d.Height=h;
            d.ArraySize=d.MipLevels=d.SampleDesc.Count=1;
            d.Format=DXGI_FORMAT_D32_FLOAT;d.BindFlags=D3D11_BIND_DEPTH_STENCIL;
            Microsoft::WRL::ComPtr<ID3D11Texture2D> tex;
            if(FAILED(dev->CreateTexture2D(&d,nullptr,&tex)) ||
               FAILED(dev->CreateDepthStencilView(tex.Get(),nullptr,depth.ReleaseAndGetAddressOf()))) return false;
            width=w;height=h;
        }
        auto b=head(view.pose.orientation);
        struct Data {V pos;float a;V right;float b;V up;float c;V forward;float d;float frustum[4];};
        Data data{vec(view.pose.position),scene.clock,b.right,0,b.up,0,b.forward,0};
        memcpy(data.frustum,p.tangents,sizeof(data.frustum));
        ctx->UpdateSubresource(camera.Get(),0,nullptr,&data,0,0);
        if(!scene.parts.empty()) {
            D3D11_BOX region{0,0,0,UINT(scene.parts.size()*sizeof(Shape)),1,1};
            ctx->UpdateSubresource(shapes.Get(),0,&region,scene.parts.data(),0,0);
        }
        auto ds=scene.handParts?depth.Get():nullptr;
        if(ds) ctx->ClearDepthStencilView(ds,D3D11_CLEAR_DEPTH,1,0);
        ctx->OMSetRenderTargets(1,&target,ds);
        ctx->RSSetState(raster.Get());
        ctx->VSSetConstantBuffers(0,1,camera.GetAddressOf());
        ctx->PSSetConstantBuffers(0,1,camera.GetAddressOf());
        drawMeshes(ctx,target,scene);
        if(scene.parts.empty()) return true;
        UINT stride=sizeof(Shape),offset=0;
        ctx->IASetInputLayout(layout.Get());
        ctx->IASetIndexBuffer(indices.Get(),DXGI_FORMAT_R16_UINT,0);
        ctx->IASetVertexBuffers(0,1,shapes.GetAddressOf(),&stride,&offset);
        stride=16;
        ctx->IASetVertexBuffers(1,1,vertices.GetAddressOf(),&stride,&offset);
        ctx->VSSetShader(vs.Get(),nullptr,0);ctx->PSSetShader(ps.Get(),nullptr,0);
        UINT count=UINT(scene.parts.size())-scene.rings-scene.mist-UINT(scene.marker);
        if(count) ctx->DrawIndexedInstanced(indexCount,count,0,0,0);
        if(scene.marker) {
            ctx->PSSetShader(marker.Get(),nullptr,0);
            ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
            if(scene.marker>1 || scene.iconMarker) ctx->OMSetBlendState(translucent.Get(),nullptr,~0u);
            ctx->DrawInstanced(4,UINT(scene.marker),0,count);
            if(scene.marker>1 || scene.iconMarker) ctx->OMSetBlendState(nullptr,nullptr,~0u);
            ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        }
        if(scene.mist) {
            ctx->PSSetShader(vapour.Get(),nullptr,0);
            ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
            ctx->OMSetBlendState(translucent.Get(),nullptr,~0u);
            ctx->OMSetDepthStencilState(ds?behind.Get():nullptr,0);
            ctx->DrawInstanced(4,scene.mist,0,UINT(scene.parts.size())-scene.rings-scene.mist);
            ctx->OMSetBlendState(nullptr,nullptr,~0u);
            ctx->OMSetDepthStencilState(nullptr,0);
            ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        }
        if(scene.rings) {
            ctx->PSSetShader(portal.Get(),nullptr,0);
            ctx->PSSetShaderResources(0,1,&picture);
            ctx->PSSetSamplers(0,1,smooth.GetAddressOf());
            ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
            ctx->OMSetBlendState(translucent.Get(),nullptr,~0u);
            ctx->OMSetDepthStencilState(ds?behind.Get():nullptr,0);
            ctx->DrawInstanced(4,scene.rings,0,UINT(scene.parts.size())-scene.rings);
            ctx->OMSetBlendState(nullptr,nullptr,~0u);
            ctx->OMSetDepthStencilState(nullptr,0);
            ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        }
        return true;
    }
};
}
