#pragma once
#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <stdexcept>
#include <string>
#include <windows.h>
#include <d3d11.h>
#define XR_USE_PLATFORM_WIN32
#define XR_USE_GRAPHICS_API_D3D11
#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>

namespace bvr {
struct V {
    float x=0,y=0,z=0;
    V operator+(V b) const {return {x+b.x,y+b.y,z+b.z};}
    V operator-(V b) const {return {x-b.x,y-b.y,z-b.z};}
    V operator*(float s) const {return {x*s,y*s,z*s};}
    float dot(V b) const {return x*b.x+y*b.y+z*b.z;}
    V cross(V b) const {return {y*b.z-z*b.y,z*b.x-x*b.z,x*b.y-y*b.x};}
    V unit() const {float n=std::sqrt(dot(*this));return n>1e-6f ? *this*(1/n):V{};}
};
inline V vec(XrVector3f p) {return {p.x,p.y,p.z};}
inline V rotate(XrQuaternionf q,V p) {
    V u{q.x,q.y,q.z};
    return p + u.cross(u.cross(p)+p*q.w)*2;
}
struct Basis {
    V right,up,forward;
    V local(V p) const {return {p.dot(right),p.dot(up),p.dot(forward)};}
};
inline Basis yawBasis(Basis b,float radians) {
    if(radians==0) return b;
    float c=std::cos(radians),s=std::sin(radians);
    auto turn=[&](V v)->V {return {c*v.x-s*v.z,v.y,s*v.x+c*v.z};};
    return {turn(b.right),turn(b.up),turn(b.forward)};
}
inline Basis level(V look) {
    V right=look.cross({0,1,0}).unit();
    if(right.dot(right)<.9f) right={1,0,0};
    return {right,right.cross(look),look};
}
inline Basis head(XrQuaternionf q) {
    return {rotate(q,{1,0,0}),rotate(q,{0,1,0}),rotate(q,{0,0,-1})};
}
struct Pose { V pos; Basis axes; };
inline Pose centre(const XrView* views) {
    return {(vec(views[0].pose.position)+vec(views[1].pose.position))*.5f,
            level((head(views[0].pose.orientation).forward+head(views[1].pose.orientation).forward).unit())};
}
struct Laser {
    int colour=0,width=1,range=1,reticle=0;
    int pitch=0,yaw=0,roll=0,opacity=1;
    static constexpr const char* colours[]={"Mint","Ice","Amber","Rose","Violet","White"};
    static constexpr V palette[]={{.05f,.94f,.83f},{.08f,.51f,1},{1,.53f,.025f},{1,.055f,.18f},{.62f,.21f,1},{1,1,1}};
    static constexpr const char* widths[]={"Fine","Normal","Bold","Heavy"};
    static constexpr const char* ranges[]={"2 m","20 m","80 m","Terrain"};
    static constexpr const char* sights[]={"Ring","Cross","Dot"};
    static int wrap(int degrees) {return (degrees%360+360)%360;}
    static int signedDegrees(int degrees) {return degrees>180?degrees-360:degrees;}
    int angles() const {return 1000000000+pitch*1000000+yaw*1000+roll;}
    void readAngles(int value) {
        if(value<1000000000 || value>=1360000000 || value/1000%1000>=360 || value%1000>=360) return;
        pitch=value/1000000%1000;yaw=value/1000%1000;roll=value%1000;
    }
    static constexpr const char* levels[]={"8%","18%","35%","60%"};
    static float ghost(int level) {constexpr float v[]={.08f,.18f,.35f,.60f};return v[level];}
    float thickness() const {constexpr float v[]={.62f,1.f,1.55f,2.25f};return v[width];}
    float distance(float terrain=20) const {return range==0?2.f:range==1?20.f:range==2?80.f:terrain;}
    int code() const {
        return 100000000+colour*10000000+width*1000000+range*100000+reticle*10000+(pitch/90)*1000+(yaw/90)*100+(roll/90)*10+opacity;
    }
    void decode(int n) {
        Laser l{n/10000000%10,n/1000000%10,n/100000%10,n/10000%10,n/1000%10,n/100%10,n/10%10,n%10};
        if(n/100000000==1 && l.colour<6 && l.width<4 && l.range<4 && l.reticle<3 &&
           l.pitch<4 && l.yaw<4 && l.roll<4 && l.opacity<4) {
            // Legacy controllers.ini stores quarter turns.
            l.pitch*=90;l.yaw*=90;l.roll*=90;*this=l;
        }
    }
};
struct PanelLayout {
    int x=0,y=0,scale=100;
};
// Unit cards, portrait, magic, stats, battle bar with timer, minimap.
inline constexpr int panelCount=6;
using HudLayout=std::array<PanelLayout,panelCount>;
inline constexpr const wchar_t* panelKeys[][3]={
    {L"CardX",L"CardY",L"CardScale"}, {L"PortraitX",L"PortraitY",L"PortraitScale"},
    {L"MagicX",L"MagicY",L"MagicScale"}, {L"StatsX",L"StatsY",L"StatsScale"},
    {L"TimerX",L"TimerY",L"TimerScale"}, {L"MapX",L"MapY",L"MapScale"}
};
// These keep the game's own size. Their strip has a lock and a grip only.
inline constexpr bool fixedPanel(int i) {return i==0 || i>=4;}
inline constexpr const char* panelNames[]={"Unit cards","Abilities","Magic","Unit stats","Battle timer","Minimap"};
inline constexpr const char* mapPanelNames[]={"Army panel","Info panel","End turn","Missions","Treasury bar","Minimap and lists"};
// Action numbers are persisted. Keep each role in a single digit.
// The blade leaves the top of a closed fist, which is how the runtime defines
// the grip pose. A tilt in degrees leans it back for hands that hold it lower.
inline Basis swordPose(const XrPosef& grip,int tilt) {
    const auto b=head(grip.orientation);
    const float a=tilt*.01745329252f,c=std::cos(a),s=std::sin(a);
    return {b.right,b.up*c-b.forward*s,b.forward*c+b.up*s};
}
struct Controls {
    enum Role {Map,Turn,Disabled};
    enum Modifier {Grip,Trigger,Y,None}; // Trigger and Y reserved for legacy saved layouts.
    int left=Map,right=Turn,altLeft=Turn,altRight=Disabled,modifier=Grip;
    bool touch=true,magic=true;
    enum Model {Quest,Bones,Hidden};
    int model=Quest;
    bool dwell=true,radar=true;
    Laser laser;
    int headSmooth=2,aimSmooth=3;
    HudLayout hud{};
    // The campaign map has its own panels and places. hud holds the set in use.
    static HudLayout mapPlaces() {
        HudLayout l{};
        l[0]={0,-30,100};l[1]={70,-60,100};l[2]={-70,-60,100};l[3]={-70,-60,100};l[4]={0,45,100};l[5]={-70,60,100};
        return l;
    }
    HudLayout away=mapPlaces();
    bool map=false;
    void useMap(bool on) {if(map!=on) {std::swap(hud,away);map=on;}}
    void resetPanels() {hud=map?mapPlaces():HudLayout{};}
    bool locked=true;
    // The unit bar stays solid unless the player wants it to fade.
    bool fadeBar=false,autoStart=false;
    // Left grip + Menu takes control of the unit, and the right hand swings
    // its sword. Off gives the plain unit camera and the trigger alone.
    bool playUnit=true,swordArm=true;
    int swordTilt=0;
    static constexpr const char* strengths[]={"Off","1   Subtle","2   Light","3   Medium","4   Strong","5   Maximum"};
    int extras() const {return 1000+model*100+10*int(dwell)+int(radar);}
    int options() const {return int(fadeBar)+2*int(autoStart)+4*int(playUnit)+8*int(swordArm);}
    static const char* role(int r) {return r==Map?"Move":r==Turn?"Turn + lift":"Off";}
    const char* mod() const {return modifier==Grip?"L grip":"None";}
    int code() const {
        return 10000000+left*1000000+right*100000+altLeft*10000+altRight*1000+modifier*100+int(touch)*10+int(magic);
    }
    bool decode(int n) {
        if(n/10000000!=1 || n/10%10>1 || n%10>1) return false;
        Controls c{n/1000000%10,n/100000%10,n/10000%10,n/1000%10,n/100%10,n/10%10!=0,n%10!=0};
        if(c.left>Disabled||c.right>Disabled||c.altLeft>Disabled||c.altRight>Disabled||c.modifier>None) return false;
        if(c.modifier==Trigger || c.modifier==Y) c.modifier=Grip; // Shift and menu now use these buttons
        *this=c;return true;
    }
    void load(const std::wstring& file) {
        *this={};
        decode(GetPrivateProfileIntW(L"Touch",L"Layout",0,file.c_str()));
        int flags=GetPrivateProfileIntW(L"Touch",L"Visuals",1001,file.c_str());
        if(flags>=1000 && flags<=1211 && flags%10<2 && flags/10%10<2) {
            model=flags/100%10;radar=flags%10!=0;
        }
        // Dwell used to be an intermediate step in the wrist spell switch.
        dwell=GetPrivateProfileIntW(L"Touch",L"HeadSelect",1,file.c_str())==1;
        auto read=[&](const wchar_t* key,int def,int lo,int hi) {
            int value=int(GetPrivateProfileIntW(L"Touch",key,def,file.c_str()));
            return value>=lo && value<=hi?value:def;
        };
        headSmooth=read(L"HeadSmoothing",2,0,5);
        aimSmooth=read(L"PointerSmoothing",3,0,5);
        for(int i=0;i<panelCount;++i) {
            auto& k=panelKeys[i];
            hud[i]={read(k[0],0,-1000,1000),read(k[1],0,-1000,1000),fixedPanel(i)?100:std::max(i==3?85:50,read(k[2],100,50,200))};
        }
        for(int i=0;i<panelCount;++i) {
            const auto name=L"Campaign"+std::to_wstring(i);auto& p=away[i];
            p.x=read((name+L"X").c_str(),p.x,-1000,1000);p.y=read((name+L"Y").c_str(),p.y,-1000,1000);
            p.scale=read((name+L"Scale").c_str(),100,50,200);
        }
        locked=read(L"CardsLocked",1,0,1)!=0;
        fadeBar=read(L"FadeUnitBar",0,0,1)!=0;
        autoStart=read(L"StartInVR",0,0,1)!=0;
        playUnit=read(L"UnitControl",1,0,1)!=0;
        swordArm=read(L"SwordSwings",1,0,1)!=0;
        swordTilt=read(L"SwordTilt",0,-90,90);
        laser.decode(GetPrivateProfileIntW(L"Touch",L"Laser",0,file.c_str()));
        laser.readAngles(GetPrivateProfileIntW(L"Touch",L"HandAngles",0,file.c_str()));
    }
    bool save(const std::wstring& file) const {
        auto put=[&](const wchar_t* key,int value) {
            return WritePrivateProfileStringW(L"Touch",key,std::to_wstring(value).c_str(),file.c_str());
        };
        for(int i=0;i<panelCount;++i) {
            auto& k=panelKeys[i];
            if(map) {
                const auto name=L"Campaign"+std::to_wstring(i);
                if(!put((name+L"X").c_str(),hud[i].x) || !put((name+L"Y").c_str(),hud[i].y) || !put((name+L"Scale").c_str(),hud[i].scale)) return false;
            } else if(!put(k[0],hud[i].x) || !put(k[1],hud[i].y) || !put(k[2],hud[i].scale)) return false;
        }
        return put(L"HeadSmoothing",headSmooth) && put(L"PointerSmoothing",aimSmooth) && put(L"CardsLocked",locked) &&
               put(L"FadeUnitBar",fadeBar) && put(L"StartInVR",autoStart) &&
               put(L"UnitControl",playUnit) && put(L"SwordSwings",swordArm) && put(L"SwordTilt",swordTilt) &&
               WritePrivateProfileStringW(L"Touch",L"Layout",std::to_wstring(code()).c_str(),file.c_str()) &&
               WritePrivateProfileStringW(L"Touch",L"HeadSelect",dwell?L"1":L"0",file.c_str()) &&
               WritePrivateProfileStringW(L"Touch",L"Laser",std::to_wstring(laser.code()).c_str(),file.c_str()) &&
               WritePrivateProfileStringW(L"Touch",L"HandAngles",std::to_wstring(laser.angles()).c_str(),file.c_str()) &&
               WritePrivateProfileStringW(L"Touch",L"Visuals",std::to_wstring(extras()).c_str(),file.c_str());
    }
};
// Adaptive one-pole filter. Use predicted display intervals, and remove lag
// on large movements or tracking gaps. Always leave compositor poses alone.
struct MotionFilter {
    V position{},direction{};
    XrTime previous=0;
    int strength=-1;
    float bank=0;
    void apply(V& pos,V& dir,XrTime time,int amount,bool pointer,float roll=0) {
        float dt=float(time-previous)*1e-9f;
        if(previous && dt>0 && dt<.12f && strength==amount && amount) {
            auto soften=[&](V old,V now,float threshold) {
                V delta=now-old;
                float d2=delta.dot(delta);
                if(pointer) {
                    // Keep the independent controller tuning unchanged.
                    float u=d2/(threshold*threshold);
                    if(u>=1) return now;
                    return old+delta*(1-std::exp(-dt/(.035f*amount*(1-u))));
                }
                // Decay the remaining error continuously. The old filter
                // snapped to raw at 0.03 rad, then slowed the next sample.
                // This residual is monotone with slope in [0, decay]. A
                // constant-rate turn cannot alternate between lag and snap.
                float decay=std::exp(-dt/(.0175f*amount));
                float residual=decay/std::sqrt(1+(1-decay*decay)*d2/(threshold*threshold));
                return now-delta*residual;
            };
            pos=soften(position,pos,pointer?.060f:.006f);
            dir=soften(direction,dir,pointer?.075f:.003f).unit();
            if(!pointer) {
                float change=std::remainder(roll-bank,6.28318531f);
                roll=bank+soften({},{change,0,0},.003f).x;
            }
        }
        bank=std::remainder(roll,6.28318531f);position=pos;direction=dir;previous=time;strength=amount;
    }
};
// Rotate only the game rays into the filtered basis. World-space overlays,
// hand poses and the XR submission still use the actual headset pose.
struct ViewCorrection {
    Basis raw{},smooth{};
    V apply(V v) const {
        if(!raw.forward.dot(raw.forward)) return v;
        V p=raw.local(v);
        return smooth.right*p.x+smooth.up*p.y+smooth.forward*p.z;
    }
    Basis orient(Basis b) const {return {apply(b.right),apply(b.up),apply(b.forward)};}
};
// The campaign camera has one fixed lens of 1.2 rad from top to bottom. Whole
// degrees carry it through every packet and image, so 69 means that lens.
inline constexpr int campaignFov=69;
inline float halfTan(int fov) {return fov==campaignFov?.684137f:std::tan(fov*.00872664626f);}
struct Settings {
    ViewCorrection correction;
    // On the campaign map. Battle panels, unit cards and shortcuts are off.
    bool campaign=false;
    // Draw the flat interface smaller than the game does, once it is separate.
    float hudScale=1;
    int campaignScale=8;
    bool tactical=false;
    Controls controls;
    int scale=10,fov=105,sign=1,delay=0,speed=30;
    // Stereo modes: 0 shared centre, 1 simultaneous depth reprojection, 2 legacy alternating, 3 paired cameras.
    int stereo=1,wheel=3,cursorSize=13,sharp=38,eyePercent=100,roll=100;
    int depthGain=120,depthStrength=10,turnSpeed=60;
    int overviewButton=45,barLift=10,idleAlpha=10,groundClearance=3,eyeLimit=150;
    float hudInset=0,terrain=20;
    float reach() const {return overview?2.f:controls.laser.distance(terrain);}
    bool fresh=true,controllers=true,clean=false;
    int viewPercent=100,hudLift=2,sideFit=0;
    // A detail preset changes the game camera AND the projection together.
    // Bracket zoom remains a separate offset relative to that calibration.
    int initialFov=0,wideFov=105;
    int detail=0;
    static constexpr const char* modes[]={"Wide","Fine","Focus","Clear"};
    void setDetail(int mode) {
        int zoom=initialFov?fov-initialFov:0;
        detail=std::clamp(mode,0,3);
        int limit=detail==1?94:detail==2?84:78;
        initialFov=detail && vertical?std::min(wideFov,limit):wideFov;
        fov=std::clamp(initialFov+zoom,std::min(55,initialFov),std::max(125,initialFov));
    }
    float centreDensity(float width,float height) const {
        return (vertical?height:width)*.00872664626f/std::tan(fov*.00872664626f);
    }
    void zoom(int steps) {viewPercent=std::clamp(viewPercent+5*steps,80,155);}
    void cycleEye(int start) {
        int next=eyeLimit;
        for(int size:{start,125,100,75,60,40}) if(size<eyePercent && (next==eyeLimit || size>next)) next=size;
        eyePercent=next;
    }
    void changeDepth(int steps) {
        depthStrength=std::clamp(depthStrength+steps,1,18);
    }
    void changeFov(int steps) {
        if(!initialFov) initialFov=fov;
        fov=std::clamp(fov+steps*5,std::min(55,initialFov),std::max(125,initialFov));
    }
    bool renderCamera=true;
    bool lateView=false;
    int turnBlendMs=0,activeBlend=0;
    bool poseStream=true,reproject=true,measure=false,liveLook=true,fastEyes=false;
    enum WaitMode {Serial,AfterSubmit,Early};
    int overlap=Serial;
    int poseLag=0;
    bool vertical=true,reverseDepth=false,flipDepth=false,overview=false;
    bool pairFallback=false,rollingEyes=true,liveHud=true,eyeClock=true;
    // Paired only. 1 rebuilds the undrawn eye on every game frame, 2 does so
    // without its own earlier image, 0 waits for alternating views.
    int syncEyes=1;
    // Each camera command takes the newest head position, not a shared pair.
    bool freeEyes=false;
    bool paired() const {return stereo==3 && !overview && !tactical;}
    bool shared() const {return !paired() && (stereo!=2 || overview);}
    void read(const std::wstring& path) {
        auto value=[&](const wchar_t* key,int def,int lo,int hi){
            return std::clamp((int)GetPrivateProfileIntW(L"VR",key,def,path.c_str()),lo,hi);
        };
        scale=value(L"WorldScale",10,1,100);
        campaign=false;hudScale=1;
        campaignScale=value(L"CampaignScale",8,1,40);
        fov=value(L"CameraFov",105,30,165);
        wideFov=initialFov=fov;hudInset=0;
        controllers=value(L"WristMenu",1,0,1)!=0;
        measure=value(L"MeasureFov",0,0,1)!=0;
        overviewButton=value(L"OverviewButton",45,0,45);
        barLift=value(L"BarLift",10,0,18);
        idleAlpha=value(L"IdleCards",10,10,100);
        // 24 was the shipped default until 0.36 and stays in existing files.
        if(idleAlpha==24) idleAlpha=10;
        groundClearance=value(L"GroundClearance",3,0,15);
        fresh=value(L"FreshFrames",1,0,1)!=0;
        vertical=value(L"VerticalFov",1,0,1)!=0;
        setDetail(value(L"SceneDetail",3,0,3));
        clean=value(L"SceneFilter",1,0,1)!=0;
        sign=value(L"RightSign",1,-1,1)<0?-1:1;
        renderCamera=value(L"RenderCamera",1,0,1)!=0;
        lateView=value(L"LateView",0,0,1)!=0;
        turnBlendMs=value(L"TurnBlendMs",0,0,80);activeBlend=0;
        poseStream=value(L"PoseStream",1,0,1)!=0;
        delay=value(L"CaptureDelay",0,0,5);
        speed=value(L"FlySpeed",30,1,200);
        // StereoMode chose the start mode until 0.37. Old files still say depth.
        stereo=value(L"StartStereo",3,0,3);
        pairFallback=value(L"PairedDepthFallback",0,0,1)!=0;
        eyeClock=value(L"EyeClock",1,0,1)!=0;
        rollingEyes=value(L"RollingEyes",1,0,1)!=0;
        syncEyes=value(L"SyncEyes",1,0,3);
        liveHud=value(L"LiveHud",1,0,1)!=0;
        wheel=value(L"WheelStep",3,-25,25);
        cursorSize=value(L"CursorSize",13,0,48);
        sharp=value(L"Sharpness",38,0,100);
        eyePercent=value(L"EyePercent",100,40,150);
        eyeLimit=value(L"MaxEyePercent",150,eyePercent,150);
        roll=value(L"RollPercent",100,-150,150);
        depthStrength=value(L"DepthStrength",10,0,30);
        turnSpeed=value(L"TurnSpeed",60,-180,180);
        viewPercent=value(L"ViewPercent",100,80,155);
        hudLift=value(L"HudLift",2,-12,12);
        sideFit=value(L"SideFit",0,0,100);
        reproject=value(L"Reproject",1,0,1)!=0;
        liveLook=value(L"LiveLook",1,0,1)!=0;
        overlap=value(L"OverlapWait",Early,Serial,Early);
        fastEyes=value(L"FastEyes",1,0,1)!=0;
        poseLag=value(L"PoseLag",0,0,2);
        depthGain=value(L"DepthGain",120,1,2000);
        reverseDepth=value(L"ReverseDepth",0,0,1)!=0;
        flipDepth=value(L"FlipDepth",0,0,1)!=0;
        overview=false;
    }
};
// Hold a stable game view through tiny tracker fluctuations. The native
// eye poses still reproject against these exact axes on every frame.
struct CapturePose {
    Pose anchor{};
    bool valid=false;
    int kept=0;
    Pose select(Pose live,bool enable,bool responsive=false) {
        V d=live.pos-anchor.pos;
        V turn=live.axes.forward-anchor.axes.forward;
        float angle=responsive?.00052f:.00349f; // 0.03 or 0.2 degrees
        float travel=responsive?.00025f:.001f;
        if(valid && enable && d.dot(d)<=travel*travel && turn.dot(turn)<angle*angle) {
            ++kept;
            return anchor;
        }
        valid=enable;
        return anchor=live;
    }
};
// A Lua reply confirms the command, but the engine may have queued an older
// view for this frame. Shift the *metadata* only. Never delay the actual pose,
// send fewer camera commands or hold back the image to test this.
struct CaptureHistory {
    struct Stamp {Basis axes;float yaw;int fov,base;};
    Stamp recent[2]{};
    int count=0;
    Stamp match(Stamp current,int lag) {
        Stamp latest=lag>0 && lag<=count && lag<=2 ? recent[lag-1] : current;
        recent[1]=recent[0];recent[0]=current;
        count=std::min(2,count+1);
        return latest;
    }
};
struct Overview {
    bool latch=false;
    bool update(bool toggle,bool back,bool forward,int buttons,bool focused,bool controller=false) {
        if(toggle) latch=!latch;
        return latch || (focused && (controller || (back && (buttons==4||buttons==45)) ||
                                     (forward && (buttons==5||buttons==45))));
    }
};
struct Pointer {
    float x=-1,y=-1,button=0;
    static Pointer client(int x,int y,int w,int h,int pressed) {
        if(w<1||h<1||x<0||y<0||x>=w||y>=h) return {};
        return {(x+.5f)/w,(y+.5f)/h,float(pressed)};
    }
};
// Lua reports the live dock rectangle in UI coordinates, which may be
// different from the source texture resolution. Offsets use screen thousandths.
struct CardRect {
    float x=0,y=0,w=0,h=0,aspect=1;
    bool valid() const {return w>0 && h>0;}
    bool parse(const char* data) {
        *this={};
        int sw,sh,l,t,a,b;
        if(sscanf_s(data," %*c %d %d %d %d %d %d",&sw,&sh,&l,&t,&a,&b)!=6 ||
           sw<320 || sh<240 || sw>32768 || sh>32768 || a<32 || a>sw || b<10 || b>sh ||
           l<0 || t<0 || l>sw-a || t>sh-b) return false;
        x=float(l)/sw;y=float(t)/sh;w=float(a)/sw;h=float(b)/sh;aspect=float(sw)/sh;
        return true;
    }
    static constexpr float size=.047f;
    // The editor strip follows its panel, within a comfortable aiming size.
    float strip=size;
    // Some panels only move. They have no size buttons.
    bool fixed=false;
    // A panel at the very top of the screen carries its strip below.
    bool hanging=false;
    void resizeStrip(int scale) {strip=size*std::clamp(scale*.01f,.6f,1.3f);}
    float unit() const {return strip/aspect;}
    float edge() const {return std::min(1.f,std::max(6*unit(),x+w));}
    float bottom() const {
        if(hanging && y<strip) return std::min(1.f,y+h+strip);
        return std::max(strip,y);
    }
    // Keep a short tool strip in screen coordinates even on tiny panels.
    int hit(Pointer p,bool locked) const {
        if(!valid() || p.y<bottom()-strip || p.y>=bottom() || p.x>=edge() || p.x<0) return 0;
        float d=(edge()-p.x)/unit();
        if(d<1) return 1;
        if(locked || d>=(fixed?4:6)) return 0;
        return d<4?2:d<5?3:4;
    }
    void project(float* out,bool locked,bool moving) const {
        if(!valid()) return;
        out[0]=edge();out[1]=bottom();out[2]=unit();out[3]=(moving?3.f:locked?1.f:2.f)+(fixed&&!locked?4.f:0.f);
    }
};
using HudRects=std::array<CardRect,panelCount>;
// Nine small number boxes above the unit cards for WH3's unit groups.
struct GroupBar {
    static constexpr int count=9;
    static constexpr float spread=1.12f;       // Box and gap over box
    float x=0,y=0,pitch=0,tall=0;
    bool valid() const {return pitch>0 && tall>0;}
    // Centred over the cards and clear of the lock and grab strip.
    void place(const CardRect& cards,bool strip,bool locked) {
        *this={};
        if(!cards.valid()) return;
        tall=cards.strip*.78f;
        pitch=tall/cards.aspect*spread;
        const float wide=pitch*count,room=pitch*.3f;
        x=std::clamp(cards.x+(cards.w-wide)*.5f,0.f,std::max(0.f,1-wide));
        float bottom=cards.bottom()-cards.strip*.1f;
        if(strip) {
            const float left=cards.edge()-(locked?1:6)*cards.unit()-room;
            if(x+wide>left) {
                // A short bar has no space beside the strip. Go above it.
                if(left-wide>=std::max(0.f,cards.x-cards.w*.1f)) x=left-wide;
                else bottom-=cards.strip;
            }
        }
        y=std::max(0.f,bottom-tall);
    }
    int hit(Pointer p) const {
        if(!valid() || p.x<x || p.x>=x+pitch*count || p.y<y || p.y>=y+tall) return 0;
        return int((p.x-x)/pitch)+1;
    }
};
// Which parts of the game's picture its interface really paints. The panels
// report boxes, and much of a box can be empty, with the map in view.
struct PaintMap {
    static constexpr int w=240,h=135;
    unsigned char cells[w*h]{};
    ULONGLONG when=0;
    bool known=false;
    // Unless it is certain that nothing is there, trust the box.
    bool painted(Pointer p) const {
        if(!known || p.x<0 || p.y<0) return true;
        const int x=int(p.x*w),y=int(p.y*h);
        for(int j=std::max(0,y-1);j<=std::min(h-1,y+1);++j)
            for(int i=std::max(0,x-1);i<=std::min(w-1,x+1);++i) if(cells[j*w+i]>38) return true;
        return false;
    }
};
struct HudRegions {
    // 0 to 3 are the panels, then minimap, army abilities, battle timer and
    // a full-screen menu of the game.
    static constexpr int count=8;
    CardRect boxes[count]{};
    // Campaign map: where the headset shows each box, and the group (0 to 5)
    // that it moves with. Battles move the game's own panels instead.
    CardRect places[count]{};
    int group[count]{};
    bool moved=false;
    void set(const HudRects& panels) {
        std::copy(panels.begin(),panels.begin()+4,boxes);
        boxes[6]=panels[4];
    }
    // The campaign script sends whole boxes instead of named panels.
    bool parse(const char* text) {
        int w=0,h=0,n=0,used=0;
        moved=false;
        if(sscanf_s(text," HUD %d %d %d%n",&w,&h,&n,&used)!=3 || w<320 || h<240 || w>32768 || h>32768 || n<0 || n>count) return false;
        CardRect list[count]{};int ids[count]{};
        for(int i=0;i<n;++i) {
            int g,l,t,a,b,more=0;
            text+=used;
            if(sscanf_s(text," %d %d %d %d %d%n",&g,&l,&t,&a,&b,&more)!=5 || g<0 || g>6 || a<1 || b<1 || l<0 || t<0 || l>w-a || t>h-b) return false;
            used=more;ids[i]=g;
            list[i].x=float(l)/w;list[i].y=float(t)/h;list[i].w=float(a)/w;list[i].h=float(b)/h;list[i].aspect=float(w)/h;
        }
        // Box 1, 2 and 4 are round instruments in a battle. Leave them out
        // while there is room, their corners would be cut off here.
        constexpr int order[count]={0,3,5,6,7,4,1,2};
        for(auto& b:boxes) b={};
        for(int i=0;i<n;++i) {boxes[order[i]]=list[i];group[order[i]]=ids[i];}
        return true;
    }
    // Move and size every group for the headset. A group grows from the screen
    // edge that it touches. Returns the shown panels for their grab strips.
    HudRects arrange(const HudLayout& layout) {
        HudRects panels{};
        moved=true;
        constexpr int order[count]={0,3,5,6,7,4,1,2};
        CardRect first[panelCount]{};
        for(int i:order) if(boxes[i].valid() && group[i]<panelCount && !first[group[i]].valid()) first[group[i]]=boxes[i];
        for(int i=0;i<count;++i) {
            places[i]=boxes[i];
            if(!boxes[i].valid() || group[i]>=panelCount) continue;
            const auto& m=first[group[i]];const auto& l=layout[group[i]];
            const float s=.01f*l.scale;
            auto fixed=[](float a,float b) {return a<.03f?a:b>.97f?b:(a+b)*.5f;};
            const float ax=fixed(m.x,m.x+m.w),ay=fixed(m.y,m.y+m.h);
            auto& p=places[i];
            p.x=ax+(p.x-ax)*s+.001f*l.x;p.y=ay+(p.y-ay)*s+.001f*l.y;p.w*=s;p.h*=s;
        }
        for(int i=count-1;i>=0;--i) {
            const int at=order[i];
            if(places[at].valid() && group[at]<panelCount) panels[group[at]]=places[at];
        }
        return panels;
    }
    // Is a lord, army or settlement open on the campaign map? Without one only
    // a low bar is left of the army panel, about a twenty-fifth of the screen.
    bool somethingOpen() const {
        for(int i=0;i<count;++i) if(boxes[i].valid() && group[i]==0 && boxes[i].h>.10f) return true;
        return false;
    }
    // From a point on the shown panel to the game's own pixel, and back.
    bool find(Pointer p,Pointer& game,const PaintMap* paint=nullptr) const {
        for(int i=0;i<count;++i) {
            const auto &s=places[i],&b=boxes[i];
            if(!s.valid() || p.x<s.x || p.x>=s.x+s.w || p.y<s.y || p.y>=s.y+s.h) continue;
            Pointer at=p;at.x=b.x+(p.x-s.x)*b.w/s.w;at.y=b.y+(p.y-s.y)*b.h/s.h;
            if(paint && !paint->painted(at)) continue;
            game=at;
            return true;
        }
        return false;
    }
    Pointer show(Pointer p) const {
        for(int i=0;i<count;++i) {
            const auto &s=places[i],&b=boxes[i];
            if(!b.valid() || p.x<b.x || p.x>=b.x+b.w || p.y<b.y || p.y>=b.y+b.h) continue;
            p.x=s.x+(p.x-b.x)*s.w/b.w;p.y=s.y+(p.y-b.y)*s.h/b.h;break;
        }
        return p;
    }
    // Use one contiguous card surface including overhanging end caps.
    // Some game layouts expose only the central dock after a resize.
    void cardSurface(CardRect reported,int scale) {
        auto& r=boxes[0];
        if(!r.valid()) return;
        // A measured surface already includes its own safety margin.
        float pad=reported.valid()?0.f:std::max(.022f,r.h*.24f);
        float xpad=reported.valid()?0.f:std::max(pad/r.aspect, .5f*r.w*(100.f/std::max(60,scale)-1));
        float l=r.x-xpad,t=r.y-pad,b=r.y+r.h+pad,right=r.x+r.w+xpad;
        if(reported.valid()) {
            l=std::min(l,reported.x);t=std::min(t,reported.y);
            right=std::max(right,reported.x+reported.w);b=std::max(b,reported.y+reported.h);
        }
        r.x=std::max(l,0.f);r.y=std::max(t,0.f);
        r.w=std::min(1.f,right)-r.x;r.h=std::min(1.f,b)-r.y;
    }
    bool contains(Pointer p) const {
        for(auto& r:boxes) if(r.valid() && p.x>=r.x && p.x<r.x+r.w && p.y>=r.y && p.y<r.y+r.h) return true;
        return false;
    }
    void project(float (&out)[count][4],bool shown=false) const {
        for(int i=0;i<count;i++) {
            auto& r=shown && moved?places[i]:boxes[i];
            if(!r.valid()) {out[i][0]=out[i][1]=2;continue;}
            out[i][0]=r.x;out[i][1]=r.y;out[i][2]=r.x+r.w;out[i][3]=r.y+r.h;
        }
    }
};
struct CardDrag {
    bool down=true,consumed=false,dragging=false;
    int startX=0,startY=0,panel=0,tool=0;
    Pointer anchor;
    CardRect initial;
    // The game cannot shrink its fonts. Stop before the stats overflow.
    static int smallest(int panel,bool map=false) {return panel==3 && !map?85:50;}
    static int pick(const HudRects& bars,Pointer p,bool locked) {
        // Earlier bars are painted last and have input priority.
        for(int i=0;i<panelCount;i++) if(bars[i].hit(p,locked)) return i;
        return -1;
    }
    bool update(Controls& c,const HudRects& bars,Pointer p,bool press,bool allowed,bool& save) {
        bool edge=press && !down;
        down=press;
        if(!allowed || (dragging && !bars[panel].valid()) || p.x<0 || p.y<0 || !press) {
            if(dragging) save=true;
            dragging=false;
            if(!press) consumed=false;
            return consumed;
        }
        if(edge) {
            int i=pick(bars,p,c.locked);
            consumed=i>=0;
            if(!consumed) return false;
            panel=i;
            auto& bar=bars[i];
            auto& pos=c.hud[i];
            tool=bar.hit(p,c.locked);
            if(tool==1) {c.locked=!c.locked;save=true;}
            if(tool==2) {
                dragging=true;anchor=p;initial=bar;startX=pos.x;startY=pos.y;
            }
            if(tool>=3) {
                pos.scale=std::clamp(pos.scale+(tool==3?5:-5),smallest(i,c.map),200);
                save=true;
            }
        }
        if(dragging) {
            auto move=[](float d,float lo,float hi) {
                return int(std::round(1000*std::clamp(d,lo,std::max(lo,hi))));
            };
            auto& pos=c.hud[panel];
            pos.x=std::clamp(startX+move(p.x-anchor.x,-initial.x,1-initial.x-initial.w),-1000,1000);
            pos.y=std::clamp(startY+move(p.y-anchor.y,(panel>=4?0.f:CardRect::size)-initial.y,1-initial.y-initial.h),-1000,1000);
        }
        return consumed;
    }
};
struct SpellMap {
    struct Slot {int x=0,y=0,r=0;};
    int w=0,h=0,count=0,token=0;
    static constexpr int most=15;    // Icons and the wheel's own small buttons
    Slot slots[most]{};
    int extras=0;                    // The last ones only change the wheel
    bool changesWheel(int slot) const {return slot>count-extras && slot<=count;}
    // Icons that cannot be used right now. They only show their tooltip.
    int resting=0;
    static constexpr int rests=12;
    Slot idle[rests]{};
    // More room above the wheel, where the army abilities are. In parts of the
    // whole picture, already counted in y and dy.
    float rise=0;
    float tall() const {return dy>rise && rise>0?dy/(dy-rise):1.f;}
    float x=0,y=0,dx=0,dy=0;
    bool valid() const {return dx>0 && dy>0;}
    Pointer peek(float u,float v,float radius=1) const {
        auto hit=target(u,v,radius);
        if(hit.x>=0 || !valid() || !(u>=0 && u<1 && v>=0 && v<1)) return hit;
        for(int i=0;i<resting;++i) {
            auto a=idle[i];
            float px=(x+dx*u)*w-a.x,py=(y+dy*v)*h-a.y;
            if(px*px+py*py<=float(a.r*a.r)*radius*radius) return {float(a.x)/w,float(a.y)/h,float(i+21)};
        }
        return {};
    }
    // The same icon again, with some room around it so that a small shake does
    // not let go. It may have become unusable or usable meanwhile.
    Pointer stay(Pointer at,float u,float v,float radius) const {
        if(!valid() || at.x<0) return {};
        const auto same=[&](const Slot& a) {
            if(std::abs(float(a.x)/w-at.x)*w>4 || std::abs(float(a.y)/h-at.y)*h>4) return false;
            const float px=(x+dx*u)*w-a.x,py=(y+dy*v)*h-a.y;
            return px*px+py*py<=float(a.r*a.r)*radius*radius;
        };
        for(int i=0;i<count;++i) if(same(slots[i])) return {float(slots[i].x)/w,float(slots[i].y)/h,float(i+1)};
        for(int i=0;i<resting;++i) if(same(idle[i])) return {float(idle[i].x)/w,float(idle[i].y)/h,float(i+21)};
        return {};
    }
    Pointer target(float u,float v,float radius=1) const {
        if(!valid() || !(u>=0 && u<1 && v>=0 && v<1)) return {};
        for(int i=0;i<count;++i) {
            auto a=slots[i];
            float px=(x+dx*u)*w-a.x,py=(y+dy*v)*h-a.y;
            if(px*px+py*py<=float(a.r*a.r)*radius*radius) return {float(a.x)/w,float(a.y)/h,float(i+1)};
        }
        return {};
    }
    bool parse(const char* text) {
        *this={};
        bool left=!strncmp(text," L ",3);
        if(!left && strncmp(text," S ",3)) return false;
        text+=3;
        const char* end=text+strlen(text);
        auto field=[&](int& n){
            while(text!=end && *text==' ') ++text;
            auto parsed=std::from_chars(text,end,n);
            text=parsed.ptr;
            return parsed.ec==std::errc{} && (text==end || *text==' ' || *text=='\r' || *text=='\n');
        };
        int cx,cy,side;
        if(!field(w)||!field(h)||!field(cx)||!field(cy)||!field(side)||!field(count)) return false;
        if(w<320 || h<240 || w>32768 || h>32768 || cx<0 || cx>=w || cy<0 || cy>=h ||
           side<40 || side>std::min(w,h) || count<0 || count>most) return false;
        for(int i=0;i<count;i++) {
            auto& a=slots[i];
            if(!field(a.x)||!field(a.y)||!field(a.r) ||
               a.x<0 || a.x>=w || a.y<0 || a.y>=h || a.r<1 || a.r>side/3 ||
               std::abs(a.x-cx)>side/2 || a.y-cy>side/2) return false;
        }
        if(!strncmp(text," K ",3)) {
            text+=3;
            if(!field(token)||token<1||token>16000000) return false;
        }
        if(!strncmp(text," G ",3)) {
            text+=3;
            int n=0;
            if(!field(n) || n<1 || n>rests) return false;
            for(int i=0;i<n;i++) {
                auto& a=idle[i];
                if(!field(a.x)||!field(a.y)||!field(a.r) ||
                   a.x<0 || a.x>=w || a.y<0 || a.y>=h || a.r<1 || a.r>side/3) return false;
            }
            resting=n;
        }
        if(!strncmp(text," X ",3)) {
            text+=3;
            if(!field(extras) || extras<0 || extras>count) return false;
        }
        int above=0;
        if(!strncmp(text," Y ",3)) {
            text+=3;
            if(!field(above) || above<1 || above>side*3/2) return false;
        }
        for(int i=0;i<count;i++) if(cy-slots[i].y>side/2+above) return false;
        if(!left && !count && !resting) return false;
        x=float(std::clamp(cx-side/2,0,w-side))/w;y=float(std::clamp(cy-side/2,0,h-side))/h;
        dx=float(side)/w;dy=float(side)/h;
        rise=std::min(y,float(above)/h);
        y-=rise;dy+=rise;
        return true;
    }
};
struct UnitInfo {
    float x=0,y=0,dx=0,dy=0,aspect=1;
    bool valid() const {return dx>0 && dy>0;}
    // The game's own tooltip can be far wider or taller than a stats pane.
    bool parseTip(const char* text) {
        *this={};
        int w,h,l,t,a,b;
        if(sscanf_s(text," H %d %d %d %d %d %d",&w,&h,&l,&t,&a,&b)!=6 ||
           w<320 || h<240 || w>32768 || h>32768 || a<48 || b<24 || a>w || b>h ||
           l<0 || t<0 || l>w-a || t>h-b) return false;
        x=float(l)/w;y=float(t)/h;dx=float(a)/w;dy=float(b)/h;aspect=float(a)/b;
        return true;
    }
    bool parse(const char* text) {
        *this={};
        int w,h,l,t,a,b;
        if(sscanf_s(text," I %d %d %d %d %d %d",&w,&h,&l,&t,&a,&b)!=6 ||
           w<320 || h<240 || w>32768 || h>32768 || a<48 || b<48 || a>w || b>h ||
           l<0 || t<0 || l>w-a || t>h-b || a>b*2 || b>a*5) return false;
        x=float(l)/w;y=float(t)/h;dx=float(a)/w;dy=float(b)/h;aspect=float(a)/b;
        return true;
    }
};
struct Radar {
    float x=0,y=0,dx=0,dy=0,aspect=1;
    bool valid() const {return dx>0 && dy>0;}
    bool parse(const char* text) {
        *this={};
        int w,h,l,t,a,b;
        if(sscanf_s(text," M %d %d %d %d %d %d",&w,&h,&l,&t,&a,&b)!=6 ||
           w<320||h<240||w>32768||h>32768||l<0||t<0||a<32||b<32||a>w||b>h||
           l>w-a||t>h-b||a>b*2||b>a*2) return false;
        x=float(l)/w;y=float(t)/h;dx=float(a)/w;dy=float(b)/h;aspect=float(a)/b;
        return true;
    }
};
// Only accepted Touch button transitions belong here. Save the down point
// before the trigger springs back. Lua matches card IDs across completed taps.
struct TouchTaps {
    enum Result {None,First,Next};
    ULONGLONG start=0,previous=0;
    Pointer anchor{};
    Result update(int before,int held,Pointer point,ULONGLONG now) {
        if(before==0 && held==1) {start=now;anchor=point;}
        if(!start) return None;
        // Allow tremor within a pull, cancel sustained holds and selection drags.
        if(now-start>350 || std::abs(point.x-anchor.x)>.016f || std::abs(point.y-anchor.y)>.030f) {
            *this={};
            return None;
        }
        if(before!=1 || held!=0) return None;
        bool next=previous && start-previous<=600;
        previous=start;
        start=0;
        return next?Next:First;
    }
};
struct DoubleClick {
    ULONGLONG last=0;
    int px=0,py=0;
    bool down=false;
    bool press(bool pressed,bool held,ULONGLONG now,int x,int y,int limit,int dx,int dy) {
        bool edge=pressed || (held && !down);
        down=held;
        // The Win32 button and ReShade's press can arrive in adjacent frames.
        if(!edge || (last && now-last<35)) return false;
        bool twice=last && now-last<=ULONGLONG(limit) && std::abs(x-px)<=dx && std::abs(y-py)<=dy;
        last=twice?0:now;px=x;py=y;
        return twice;
    }
};
struct Rig {
    V origin,offset;
    Basis basis;
    float wheelPending=0,yaw=0;
    void reset(Pose ref) {
        origin=ref.pos;
        // Preserve gravity. Looking down physically aims at the battlefield.
        V f=ref.axes.forward;
        if(std::abs(f.y)>.995f) throw std::runtime_error("Face the horizon to recenter");
        basis=level(V{f.x,0,f.z}.unit());
        offset={};wheelPending=yaw=0;
    }
    V local(V world) const {
        V v=basis.local(world);
        float c=std::cos(yaw),s=std::sin(yaw);
        return {c*v.x+s*v.z,v.y,c*v.z-s*v.x};
    }
    void turn(float angle,V pivot,int scale) {
        // Keep a seated player who leaned off-centre at the same game position.
        V delta=(pivot-origin)*float(scale);
        V before=local(delta);
        yaw=std::remainder(yaw+angle,6.28318531f);
        offset=offset+(before-local(delta));
    }
    void scroll(int detents, int metres, float seconds,float lift=0) {
        // A fresh reversal takes priority over an old eased wheel impulse.
        if(detents*metres*wheelPending>0 || lift*wheelPending<0) wheelPending=0;
        wheelPending=std::clamp(wheelPending-std::clamp(detents,-12,12)*float(metres),-150.f,150.f);
        float step=wheelPending*(1.f-std::exp(-std::min(.08f,seconds)*16.f));
        offset.y=std::clamp(offset.y+step,-4500.f,4500.f);
        wheelPending-=step;
    }
    Pose command(Pose pose,int scale) const {
        return {offset+local(pose.pos-origin)*float(scale),
            {local(pose.axes.right),local(pose.axes.up),local(pose.axes.forward)}};
    }
};
inline V battlefield(V base,V local,int sign) {
    return {base.z*sign*local.x+base.x*local.z,local.y,-base.x*sign*local.x+base.z*local.z};
}
struct alignas(16) Projection {
    float right[4],up[4],forward[4],tangents[4],coverage[4];
    float cursor[4],surface[4],disparity[4],panel[4],framing[4];
    float board[4],boardRight[4],boardUp[4],magic[4],timer[4],cards[4],info[4];
    float worldRight[4],worldUp[4],worldForward[4],expected[4];
    float sideTools[panelCount-1][4];
    float live[4],regions[HudRegions::count][4],previous[HudRegions::count][4];
    float tip[4];
    float layout[4]={1,0,0,0};         // Size of the flat interface
    float shown[HudRegions::count][4];  // Where each region appears in it
    float groups[4],groupState[4];     // left, top, pitch, height / assigned bits, opacity, assigning, aimed at
    float mapIcon[4];
    float away[4];                     // left, top, size: the game's tooltip, which the wrist shows instead
};
inline float rollAngle(Basis eye) {
    Basis flat=level(eye.forward);
    return std::atan2(eye.right.dot(flat.up),eye.right.dot(flat.right));
}
// The measured left-to-right baseline rotates with the skull, independent
// of the individual display cant. Use the quaternion on runtimes with fixed IPD axes.
inline float stereoRoll(const XrView* eyes) {
    Basis b=centre(eyes).axes;
    V line=vec(eyes[1].pose.position)-vec(eyes[0].pose.position);
    const float n=line.dot(line);
    float measured=std::atan2(line.dot(b.up),line.dot(b.right));
    float q=rollAngle(head(eyes[0].pose.orientation));
    if(n<.0016f || n>.01f || (std::abs(measured)<.002f && std::abs(q)>.05f)) return q;
    return measured;
}
inline Basis tilt(Basis eye,float radians) {
    float c=std::cos(radians),s=std::sin(radians);
    return {eye.right*c+eye.up*s,eye.up*c-eye.right*s,eye.forward};
}
// Separate the pose requested from WH3 from the rays displayed in the
// headset. With live rotation a held or filtered source never delays look.
// Both projection and controller picking use the same correction.
inline Pose headMotion(MotionFilter& filter,Settings& cfg,const XrView* views,
                       XrTime time,bool active) {
    Pose raw=centre(views),mid=raw;
    cfg.correction={};
    if(!active || cfg.overview || !cfg.controls.headSmooth) {filter={};return raw;}
    float bank=stereoRoll(views)*cfg.roll*.01f;
    filter.apply(mid.pos,mid.axes.forward,time,cfg.controls.headSmooth,false,bank);
    mid.axes=level(mid.axes.forward);
    if(!cfg.liveLook) cfg.correction={tilt(raw.axes,bank),tilt(mid.axes,filter.bank)};
    else if(!cfg.shared() || !cfg.reproject) mid.axes=raw.axes;
    return mid;
}
inline Basis rolled(Basis eye,int percent) {
    if(percent==100) return eye;
    Basis flat=level(eye.forward);
    float angle=rollAngle(eye)*percent*.01f;
    return tilt(flat,angle);
}
// The campaign camera cannot look level from high up: it always aims at a
// point on the map. Ask for the nearest angle it can have and let the headset
// view turn the picture the rest of the way.
inline Basis campaignLook(Basis look,float height) {
    float reach=std::max(50.f,3*height);
    float down=std::clamp(-look.forward.y,height/std::sqrt(height*height+reach*reach),.9992f);
    V flat{look.forward.x,0,look.forward.z};
    if(flat.dot(flat)<1.e-6f) flat=look.up*(look.forward.y<0?1.f:-1.f);
    flat.y=0;flat=flat.unit();
    if(flat.dot(flat)<.9f) return look;
    return level((flat*std::sqrt(1-down*down)+V{0,-down,0}).unit());
}
inline float sideInset(const XrView* eyes,float aspect,const Settings& cfg) {
    float reach=2.f;
    for(int i=0;i<2;++i) {
        const auto& f=eyes[i].fov;
        reach=std::min({reach,-std::tan(f.angleLeft),std::tan(f.angleRight)});
    }
    float coverage=std::tan(cfg.initialFov*3.141592654f/360.f)*(cfg.vertical?aspect:1.f);
    return std::clamp(.5f-.45f*reach*cfg.viewPercent*.01f/std::max(.1f,coverage),
                      .12f,.34f);
}
// Brackets change the scene FoV in WH3. Keep the headset calibration fixed.
inline float calibration(const Settings& settings) {
    return halfTan(settings.initialFov?settings.initialFov:settings.fov);
}
inline float fitLimit(const XrView* views,float aspect,const Settings& cfg) {
    float t=calibration(cfg);
    float x=cfg.vertical?t*aspect:t, y=x/aspect, limit=1.55f;
    for(int i=0;i<2;++i) {
        const auto& f=views[i].fov;
        float tx=std::max(-std::tan(f.angleLeft),std::tan(f.angleRight));
        float top=std::tan(f.angleUp),bottom=-std::tan(f.angleDown);
        if(tx<=0 || top<=0 || bottom<=0) continue;
        float lift=.02f*cfg.hudLift;
        limit=std::min({limit,.99f*x/tx,(.99f+lift)*y/top,(.99f-lift)*y/bottom});
    }
    // A large headset FoV should never cause a sudden extra zoom-in.
    return std::max(1.f,limit);
}
inline Projection projection(const Basis& source, const XrView& dst,float aspect, Settings settings,
                             Pointer pointer={},float width=1,float height=1,V eyeOffset={},bool depth=false,
                             float pairRoll=10.f) {
    const Basis physical=head(dst.pose.orientation);
    // The tracked pose already contains roll. Only rebuild axes for explicit
    // comfort overrides. The XR compositor receives the unmodified poses.
    const Basis eye=settings.roll==100 ? physical :
                  std::abs(pairRoll)<3.15f ? tilt(level(physical.forward),pairRoll*settings.roll*.01f)
                                             : rolled(physical,settings.roll);
    auto axis=[&](V axis,float* dstRow) {
        V v=source.local(axis);
        dstRow[0]=v.x;dstRow[1]=v.y;dstRow[2]=v.z;
    };
    Projection p{};
    auto scene=settings.correction.orient(eye);
    axis(scene.right,p.right);axis(scene.up,p.up);axis(scene.forward,p.forward);
    p.tangents[0]=std::tan(dst.fov.angleLeft);p.tangents[1]=std::tan(dst.fov.angleRight);
    p.tangents[2]=std::tan(dst.fov.angleUp);p.tangents[3]=std::tan(dst.fov.angleDown);
    float t=calibration(settings);
    float scale=halfTan(settings.fov)/t;
    p.framing[3]=scale;
    p.coverage[3]=settings.detail>0?1.f:0.f;
    p.coverage[0]=settings.vertical?t*aspect:t;
    p.coverage[1]=settings.vertical?t:t/aspect;
    p.framing[0]=.01f*settings.viewPercent;
    p.framing[1]=.02f*settings.hudLift*p.coverage[1];
    // Apply the image lift on the source vertical, independent of the headset
    // tilt. Translating in rolled eye space makes the scene swing sideways.
    p.coverage[2]=p.framing[1]*scale;
    p.framing[2]=.015f*settings.sideFit;
    p.coverage[0]*=scale;p.coverage[1]*=scale;
    p.cursor[0]=pointer.x;p.cursor[1]=pointer.y;
    p.cursor[2]=settings.cursorSize*height/1080.f;p.cursor[3]=pointer.button;
    p.surface[0]=width;p.surface[1]=height;p.surface[2]=.01f*settings.sharp;
    p.surface[3]=settings.flipDepth?1.f:0.f;
    if(depth && settings.stereo==1 && !settings.overview) {
        // Keep disparity along the displayed eye baseline, even with inverted roll.
        const V offset=physical.local(eyeOffset);
        const V local=source.local(eye.right*offset.x+eye.up*offset.y+eye.forward*offset.z);
        // Keep the angular disparity stable between the 4:3 and 16:9 profiles.
        const float gain=settings.depthStrength*.001f/.032f*
            (settings.vertical?std::min(1.f,(4.f/3.f)/aspect):1.f);
        p.disparity[0]=gain*local.x;p.disparity[1]=-gain*local.y*aspect;
        p.disparity[2]=float(settings.depthGain);p.disparity[3]=settings.reverseDepth?1.f:0.f;
    }
    if(settings.overview) {
        // The full desktop fits in a head-relative plane about two metres away.
        p.panel[0]=.68f*std::min(1.f,aspect);
        p.panel[1]=p.panel[0]/aspect;
        p.panel[2]=eyeOffset.dot(physical.right)*.5f;
    }
    return p;
}
inline const char* rollName(int roll) {return roll>0?"Tracked":roll<0?"Reverse":"Locked";}
inline void cycleRoll(Settings& cfg) {cfg.roll=cfg.roll>0?0:cfg.roll==0?-100:100;}
}
