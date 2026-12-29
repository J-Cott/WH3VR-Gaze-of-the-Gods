#pragma once
#include "shortcuts.h"

namespace bvr {
enum class Command { None, Overview, Centre, Wider, Closer, Weaker, Stronger, Stereo, Quality, Roll, Fresh,
    CameraTab,ControllerTab,Cursor,Magic,Left,Right,AltLeft,AltRight,Modifier,Restore,Model,Radar,
    LaserTab,Colour,Width,Range,Reticle,Pitch,Yaw,HandRoll,Opacity,HeadSelect,ResetLaser,PitchDown,YawDown,RollDown,HeadSmooth,AimSmooth,LockCards,ResetCards,GuideTab,ToggleVR,Detail,Filter,Compare,LiveLook,DebugTab,DebugItem,OptionsTab,FadeBar,AutoStart,BothEyes,LivePanels,GameMenu,PlayUnit,SwordSwing };
inline bool angleEdit(Command c) {
    return c==Command::Pitch || c==Command::Yaw || c==Command::HandRoll ||
           c==Command::PitchDown || c==Command::YawDown || c==Command::RollDown;
}
inline bool configure(Controls& c,Command command) {
    switch(command) {
        case Command::HeadSmooth:c.headSmooth=(c.headSmooth+1)%6;break;
        case Command::AimSmooth:c.aimSmooth=(c.aimSmooth+1)%6;break;
        case Command::LockCards:c.locked=!c.locked;break;
        case Command::ResetCards:c.resetPanels();c.locked=true;break;
        case Command::FadeBar:c.fadeBar=!c.fadeBar;break;
        case Command::AutoStart:c.autoStart=!c.autoStart;break;
        case Command::PlayUnit:c.playUnit=!c.playUnit;break;
        case Command::SwordSwing:c.swordArm=!c.swordArm;break;
        case Command::Cursor:c.touch=!c.touch;break;
        case Command::Magic:c.magic=!c.magic;break;
        case Command::HeadSelect:
            c.dwell=!c.dwell;
            if(c.dwell) c.magic=c.touch=true;
            break;
        case Command::Colour:c.laser.colour=(c.laser.colour+1)%6;break;
        case Command::Width:c.laser.width=(c.laser.width+1)%4;break;
        case Command::Range:c.laser.range=(c.laser.range+1)%4;break;
        case Command::Reticle:c.laser.reticle=(c.laser.reticle+1)%3;break;
        case Command::Pitch:c.laser.pitch=Laser::wrap(c.laser.pitch+1);break;
        case Command::PitchDown:c.laser.pitch=Laser::wrap(c.laser.pitch-1);break;
        case Command::Yaw:c.laser.yaw=Laser::wrap(c.laser.yaw+1);break;
        case Command::YawDown:c.laser.yaw=Laser::wrap(c.laser.yaw-1);break;
        case Command::HandRoll:c.laser.roll=Laser::wrap(c.laser.roll+1);break;
        case Command::RollDown:c.laser.roll=Laser::wrap(c.laser.roll-1);break;
        case Command::Opacity:c.laser.opacity=(c.laser.opacity+1)%4;break;
        case Command::ResetLaser:c.laser={};break;
        case Command::Model:c.model=(c.model+1)%3;break;
        case Command::Radar:c.radar=!c.radar;break;
        case Command::Left:c.left=(c.left+1)%3;break;
        case Command::Right:c.right=(c.right+1)%3;break;
        case Command::AltLeft:c.altLeft=(c.altLeft+1)%3;break;
        case Command::AltRight:c.altRight=(c.altRight+1)%3;break;
        case Command::Modifier:c.modifier=c.modifier==Controls::Grip?Controls::None:Controls::Grip;break;
        case Command::Restore:{
            Controls defaults;
            defaults.laser=c.laser;defaults.hud=c.hud;defaults.away=c.away;defaults.map=c.map;defaults.locked=c.locked;
            defaults.fadeBar=c.fadeBar;defaults.autoStart=c.autoStart;
            defaults.playUnit=c.playUnit;defaults.swordArm=c.swordArm;defaults.swordTilt=c.swordTilt;
            defaults.headSmooth=c.headSmooth;defaults.aimSmooth=c.aimSmooth;c=defaults;break;
        }
        default:return false;
    }
    return true;
}

// Panel geometry and hit testing share top-left pixel coordinates. The board
// faces the viewer while its anchor follows the physical left grip in LOCAL.
struct Board {
    static constexpr int width=960,height=820,top=98,pitch=106;
    static constexpr int margin=132,gap=14,tile=(width-margin-20-gap)/2;
    static constexpr int tabPitch=pitch,tabs=6;
    static constexpr int listTop=132,listPitch=35,listRows=(shortcutCount+1)/2;
    bool controls=false,laser=false,guide=false,options=false,debug=false;
    int item=-1;
    int tab() const {return debug?5:options?4:guide?3:laser?2:int(controls);}
    static Command tabCommand(int i) {
        constexpr Command all[]={Command::CameraTab,Command::ControllerTab,Command::LaserTab,Command::GuideTab,Command::OptionsTab,Command::DebugTab};
        return all[i];
    }
    V origin{},right{},up{};
    float u=-1,v=-1;
    Command hover=Command::None;
    static Command button(int row,int col,bool controls=false,bool laser=false,bool options=false) {
        if(row==5) return col?Command::AimSmooth:Command::HeadSmooth;
        if(options) {
            static constexpr Command choices[5][2]={
                {Command::FadeBar,Command::AutoStart},{Command::LockCards,Command::ResetCards},
                {Command::PlayUnit,Command::SwordSwing},{Command::Detail,Command::Filter},
                {Command::LivePanels,Command::BothEyes}};
            return choices[row][col];
        }
        if(laser) {
            static constexpr Command options[5][2]={
                {Command::Colour,Command::Width},{Command::Range,Command::Reticle},
                {Command::Pitch,Command::Yaw},{Command::HandRoll,Command::Opacity},
                {Command::ResetLaser,Command::Restore}};
            return options[row][col];
        }
        if(controls) {
            static constexpr Command options[5][2]={
                {Command::Cursor,Command::Magic},{Command::Left,Command::Right},
                {Command::Modifier,Command::HeadSelect},{Command::AltLeft,Command::AltRight},
                {Command::Model,Command::Radar}};
            return options[row][col];
        }
        static constexpr Command actions[5][2]={
            {Command::Overview,Command::Centre},{Command::Wider,Command::Closer},
            {Command::Weaker,Command::Stronger},{Command::Stereo,Command::Quality},
            {Command::Roll,Command::Fresh}};
        return actions[row][col];
    }
    void place(V grip,V viewer) {
        origin=grip+V{0,.15f,0};
        const Basis b=level((origin-viewer).unit());
        right=b.right*.48f;up=b.up*.41f;
    }
    void aim(V start,V ray) {
        hover=Command::None;u=v=-1;item=-1;
        V normal=right.cross(up).unit();
        float denom=normal.dot(ray);
        if(denom>=-.001f) return;
        float t=normal.dot(origin-start)/denom;
        if(t<0 || t>3) return;
        V hit=start+ray*t-origin;
        u=.5f+hit.dot(right)/right.dot(right);
        v=.5f-hit.dot(up)/up.dot(up);
        float x=u*width-margin,y=v*height-top;
        if(u*width>=20 && u*width<116 && y>=0 && y<tabs*tabPitch && int(y)%tabPitch<tabPitch-gap) {
            hover=tabCommand(int(y)/tabPitch);
            return;
        }
        if(guide) return;
        if(debug) {
            float row=v*height-listTop;
            if(x<0 || x>=2*tile+gap || row<0 || row>=listRows*listPitch) return;
            int col=int(x)/(tile+gap),i=col*listRows+int(row)/listPitch;
            if(x-col*(tile+gap)<tile && i<shortcutCount && shortcuts[i].run) {item=i;hover=Command::DebugItem;}
            return;
        }
        if(!controls && !laser && !options && u*width>=20 && u*width<266 && v*height>=751 && v*height<801) {
            hover=Command::LiveLook;return;
        }
        if(!controls && !laser && !options && u*width>=276 && u*width<476 && v*height>=751 && v*height<801) {
            hover=Command::GameMenu;return;
        }
        if(!controls && !laser && !options && u*width>=716 && u*width<940 && v*height>=751 && v*height<801) {
            hover=Command::Compare;return;
        }
        if(x<0 || y<0 || x>=2*tile+gap || y>=6*pitch) return;
        int col=int(x)/(tile+gap),row=int(y)/pitch;
        float within=x-col*(tile+gap);
        if(within<tile && y-row*pitch<pitch-gap) {
            hover=button(row,col,controls,laser,options);
            if(within<tile*.5f && angleEdit(hover))
                hover=hover==Command::Pitch?Command::PitchDown:hover==Command::Yaw?Command::YawDown:Command::RollDown;
        }
    }
};

// The desktop gamepad bridge and OpenXR hand over on different frames.
// Each input source must see a released stick before accepting a press.
struct DesktopChord {
    bool ready=false;
    bool update(bool connected,bool grip,bool click) {
        bool fire=ready && connected && grip && click;
        ready=connected && !click;
        return fire;
    }
};
struct Dwell {
    XrTime start=0,last=0,miss=0;
    int token=0,slot=0;
    float progress=0,u=-1,v=-1;
    bool fired=false;
    bool update(XrTime time,int current,int index) {
        if(!current || !index) {*this={};return false;}
        if(token!=current || index!=slot || time<last || time-last>220000000 || (miss && time-miss>120000000)) {
            start=time;token=current;slot=index;fired=false;
        } else if(miss) start+=time-last;
        miss=0;last=time;
        progress=std::min(1.f,float(time-start)/1000000000.f);
        if(progress<1 || fired) return false;
        return fired=true;
    }
};
struct Wrist {
    XrActionSet set{};
    XrAction leftX{},grip{},aim{},trigger{},move{},turn{};
    XrAction leftSqueeze{},leftTrigger{},leftY{},travelClick{},rightSqueeze{};
    XrAction rightGrip{},leftAim{},orderButton{},hudStick{},rightB{},menuButton{};
    bool aDown=false,bDown=false,yDown=false,gripOrder=false;
    int orderRing=0;
    bool leftClick=false,rightClick=false,previousLeft=true,previousRight=true,cinemaTap=false;
    bool followTap=false;                 // Left grip + Menu: the unit camera
    // One unit is under control. The sticks and buttons belong to it, so the
    // wrist wheels, the maps and the grip chords stay away.
    bool fighting=false;
    XrAction pulseLeft{},pulseRight{};
    void pulse(XrSession session,bool rightHand,float strength,float seconds) const {
        const XrAction action=rightHand?pulseRight:pulseLeft;
        if(!action || !ready) return;
        XrHapticActionInfo info{XR_TYPE_HAPTIC_ACTION_INFO};info.action=action;
        XrHapticVibration shake{XR_TYPE_HAPTIC_VIBRATION};
        shake.amplitude=std::clamp(strength,0.f,1.f);shake.duration=XrDuration(seconds*1e9);shake.frequency=XR_FREQUENCY_UNSPECIFIED;
        xrApplyHapticFeedback(session,&info,reinterpret_cast<const XrHapticBaseHeader*>(&shake));
    }
    bool bothDown=false;                  // Both sticks belong to Virtual Desktop
    XrTime hudSince=0;
    XrVector2f stickPos[2]{};
    Command repeating=Command::None;
    XrTime repeatAfter=0;
    MotionFilter aimFilter;
    bool mapTap=false,hudHold=false,triggerDown=false,leftDown=false;
    bool abilities=false,beamLeft=false;
    int candidate=-1;
    float reveal=1;
    UnitInfo info;
    XrSpace left{},right{},rightHand{},leftPointer{};
    XrPosef aims[2]{};
    bool oriented[2]{},stickReady[2]{},laserTab=false,guideTab=false,optionsTab=false,debugTab=false;
    bool menuDown=true,menuTap=false;  // The left Menu button on its own
    // It holds WH3's Space bar down. A short tap keeps it down until the next
    // tap, because Virtual Desktop leaves VR on a long press.
    bool menuHeld=false,menuStays=false;
    XrTime menuSince=0;
    int item=-1;       // Shortcut tapped on the Debug page
    Pointer tip{};     // Icon under the laser or the gaze
    Pointer tipHeld{}; // The same, over the gaps between icons
    XrTime tipSeen=0,tipAimed=0;
    float travelSpeed() const {return leftClick && !bothDown && !open && leftGrip<=.50f ? 2.5f : 1.f;}
    void resetSticks() {stickReady[0]=stickReady[1]=sticksReady=false;}
    XrPosef grips[2]{};
    bool tracked[2]{};
    bool mapVisible=false;
    XrTime mapGlance=0;
    Radar mapCrop;
    Dwell dwell;
    int cast=0;
    // A small ring behind each controller shows its wheel. Looking at it
    // opens the full size wheel above the hand.
    struct Portal {
        V place{};
        bool filled=false;   // There is a wheel to open
        float fade=0,gaze=0;
        SpellMap crop{};
    } portals[2];
    XrTime portalTime=0;
    static V portalAt(const XrPosef& grip) {
        const Basis b=head(grip.orientation);
        return vec(grip.position)-b.forward*.115f-b.up*.022f;
    }
    // Below one while the head points at it. The eyes look further down than
    // the head does, so allow more room underneath.
    static float missed(V place,V viewer,V look) {
        const Basis b=level(look);
        const V d=place-viewer;
        const float z=d.dot(look),apart=d.dot(d);
        if(z<.05f || apart<.02f || apart>1.44f) return 9;
        const float x=d.dot(b.right)/z/.25f;
        float y=d.dot(b.up)/z;y=y>0?y/.19f:y/.32f;
        return x*x+y*y;
    }
    float leftPull=0,leftGrip=0,rightPull=0,rightHold=0;
    XrResult result=XR_SUCCESS;
    bool ready=false,open=false,visible=false,xDown=false,armed=false,sticksReady=false;
    bool controlsTab=false,modifier=false,aimValid=false,select=false,order=false;
    bool magic=false,awayRequired=false;
    XrTime glance=0;
    V rayStart{},ray{};
    Pointer spell{};
    SpellMap crop{};
    void sticks(XrVector2f l,XrVector2f r,const Controls& c) {
        travel=rotateStick={};
        auto add=[&](int role,XrVector2f input) {
            if(role==Controls::Disabled) return;
            auto& out=role==Controls::Map?travel:rotateStick;
            out.x=std::clamp(out.x+input.x,-1.f,1.f);out.y=std::clamp(out.y+input.y,-1.f,1.f);
        };
        add(modifier?c.altLeft:c.left,l);add(modifier?c.altRight:c.right,r);
    }
    XrVector2f travel{},rotateStick{};
    Board panel;
    void close() {
        if(left) xrDestroySpace(left);
        if(right) xrDestroySpace(right);
        if(rightHand) xrDestroySpace(rightHand);
        if(leftPointer) xrDestroySpace(leftPointer);
        if(set) xrDestroyActionSet(set);
        *this={};
    }
    bool ok(XrResult r) {result=r;return r==XR_SUCCESS;}
    bool init(XrInstance instance,XrSession session) {
        XrActionSetCreateInfo ci{XR_TYPE_ACTION_SET_CREATE_INFO};
        strcpy_s(ci.actionSetName,"battlefield");
        strcpy_s(ci.localizedActionSetName,"WH3VR - Gaze of the Gods");
        if(!ok(xrCreateActionSet(instance,&ci,&set))) return false;
        XrActionSuggestedBinding bindings[19]{};
        uint32_t count=0;
        auto bind=[&](XrAction& action,const char* name,const char* label,XrActionType type,const char* path) {
            XrActionCreateInfo ai{XR_TYPE_ACTION_CREATE_INFO};
            ai.actionType=type;
            strcpy_s(ai.actionName,name);strcpy_s(ai.localizedActionName,label);
            XrPath input{};
            if(!ok(xrStringToPath(instance,path,&input)) || !ok(xrCreateAction(set,&ai,&action))) return false;
            bindings[count++]={action,input};
            return true;
        };
        XrInteractionProfileSuggestedBinding profile{XR_TYPE_INTERACTION_PROFILE_SUGGESTED_BINDING};
        if(!ok(xrStringToPath(instance,"/interaction_profiles/oculus/touch_controller",&profile.interactionProfile)) ||
           !bind(leftX,"multi_select","Hold Ctrl for unit selection",XR_ACTION_TYPE_BOOLEAN_INPUT,"/user/hand/left/input/x/click") ||
           !bind(grip,"anchor","Left grip",XR_ACTION_TYPE_POSE_INPUT,"/user/hand/left/input/grip/pose") ||
           !bind(aim,"pointer","Right aim",XR_ACTION_TYPE_POSE_INPUT,"/user/hand/right/input/aim/pose") ||
           !bind(trigger,"apply","Select wrist control",XR_ACTION_TYPE_FLOAT_INPUT,"/user/hand/right/input/trigger/value") ||
           !bind(move,"move","Move camera",XR_ACTION_TYPE_VECTOR2F_INPUT,"/user/hand/left/input/thumbstick") ||
           !bind(turn,"turn","Turn and change height",XR_ACTION_TYPE_VECTOR2F_INPUT,"/user/hand/right/input/thumbstick") ||
           !bind(leftSqueeze,"left_grip","Left grip modifier",XR_ACTION_TYPE_FLOAT_INPUT,"/user/hand/left/input/squeeze/value") ||
           !bind(leftTrigger,"left_trigger","Queue or select magic",XR_ACTION_TYPE_FLOAT_INPUT,"/user/hand/left/input/trigger/value") ||
           !bind(leftY,"left_y","VR menu or grip cinematic",XR_ACTION_TYPE_BOOLEAN_INPUT,"/user/hand/left/input/y/click") ||
           !bind(travelClick,"travel_boost","Hold to move faster",XR_ACTION_TYPE_BOOLEAN_INPUT,"/user/hand/left/input/thumbstick/click") ||
           !bind(rightSqueeze,"order","Right click",XR_ACTION_TYPE_FLOAT_INPUT,"/user/hand/right/input/squeeze/value") ||
           !bind(rightGrip,"right_grip","Right grip pose",XR_ACTION_TYPE_POSE_INPUT,"/user/hand/right/input/grip/pose") ||
           !bind(leftAim,"left_aim","Left aim",XR_ACTION_TYPE_POSE_INPUT,"/user/hand/left/input/aim/pose") ||
           !bind(orderButton,"order_a","Order with A",XR_ACTION_TYPE_BOOLEAN_INPUT,"/user/hand/right/input/a/click") ||
           !bind(hudStick,"hud_stick","Hold full HUD",XR_ACTION_TYPE_BOOLEAN_INPUT,"/user/hand/right/input/thumbstick/click") ||
           !bind(rightB,"button_b","Select or drag",XR_ACTION_TYPE_BOOLEAN_INPUT,"/user/hand/right/input/b/click") ||
           !bind(menuButton,"game_menu","Game menu",XR_ACTION_TYPE_BOOLEAN_INPUT,"/user/hand/left/input/menu/click") ||
           !bind(pulseLeft,"pulse_left","Left vibration",XR_ACTION_TYPE_VIBRATION_OUTPUT,"/user/hand/left/output/haptic") ||
           !bind(pulseRight,"pulse_right","Right vibration",XR_ACTION_TYPE_VIBRATION_OUTPUT,"/user/hand/right/output/haptic")) return false;
        profile.countSuggestedBindings=count;profile.suggestedBindings=bindings;
        if(!ok(xrSuggestInteractionProfileBindings(instance,&profile))) return false;
        XrSessionActionSetsAttachInfo attach{XR_TYPE_SESSION_ACTION_SETS_ATTACH_INFO};
        attach.countActionSets=1;attach.actionSets=&set;
        if(!ok(xrAttachSessionActionSets(session,&attach))) return false;
        XrActionSpaceCreateInfo space{XR_TYPE_ACTION_SPACE_CREATE_INFO};
        space.poseInActionSpace.orientation.w=1;
        space.action=grip;
        if(!ok(xrCreateActionSpace(session,&space,&left))) return false;
        space.action=aim;
        if(!ok(xrCreateActionSpace(session,&space,&right))) return false;
        space.action=rightGrip;
        if(!ok(xrCreateActionSpace(session,&space,&rightHand))) return false;
        space.action=leftAim;
        ready=ok(xrCreateActionSpace(session,&space,&leftPointer));
        return ready;
    }
    void suspend() {
        aimFilter={};mapTap=hudHold=triggerDown=leftDown=beamLeft=abilities=false;candidate=-1;
        open=visible=armed=false;resetSticks();
        oriented[0]=oriented[1]=false;leftPull=-1;
        xDown=false;previousLeft=previousRight=true;travel=rotateStick={};
        yDown=menuDown=true;menuTap=menuHeld=menuStays=followTap=false;for(auto& p:portals) p={};portalTime=0;bothDown=true;hudSince=0;orderRing=0;aDown=bDown=leftClick=rightClick=cinemaTap=gripOrder=false;
        repeating=Command::None;
        aimValid=select=order=modifier=magic=awayRequired=false;glance=0;
        tracked[0]=tracked[1]=mapVisible=false;mapGlance=0;cast=0;dwell={};
        tip=tipHeld={};tipSeen=tipAimed=0;
    }
    static float axis(float x) {
        return std::copysign(std::clamp((std::abs(x)-.25f)/.75f,0.f,1.f),x);
    }
    Command poll(XrSession session,XrSpace base,XrTime time,V viewer,bool focused,
                 const Controls& cfg={},V look={0,0,-1},const SpellMap& spells={},const Radar& radar={},
                 const SpellMap& portrait={},const UnitInfo& stats={},bool flatScreen=false) {
        visible=aimValid=false;travel=rotateStick={};panel={};spell={};
        cast=0;cinemaTap=mapTap=menuTap=followTap=false;tip={};item=-1;
        XrActiveActionSet active{set,XR_NULL_PATH};
        XrActionsSyncInfo si{XR_TYPE_ACTIONS_SYNC_INFO};
        si.countActiveActionSets=1;si.activeActionSets=&active;
        if(!ready || !focused || !ok(xrSyncActions(session,&si))) {suspend();return Command::None;}
        XrActionStateGetInfo get{XR_TYPE_ACTION_STATE_GET_INFO};
        auto button=[&](XrAction action) {
            get.action=action;
            XrActionStateBoolean value{XR_TYPE_ACTION_STATE_BOOLEAN};
            return ok(xrGetActionStateBoolean(session,&get,&value)) && value.isActive && value.currentState;
        };
        auto squeeze=[&](XrAction a) {
            XrActionStateFloat f{XR_TYPE_ACTION_STATE_FLOAT};
            get.action=a;
            return ok(xrGetActionStateFloat(session,&get,&f)) && f.isActive?f.currentState:-1.f;
        };
        leftClick=button(travelClick);rightClick=button(hudStick);
        bool leftEdge=leftClick && !previousLeft;
        bool stickEdge=rightClick && !previousRight && !open && !leftEdge;
        previousLeft=leftClick;previousRight=rightClick;
        // Both sticks together show the frame rate in Virtual Desktop. Neither
        // stick keeps its own job until both are up again.
        if(leftClick && rightClick) bothDown=true;
        if(!leftClick && !rightClick) bothDown=false;
        if(bothDown) {stickEdge=leftEdge=false;hudHold=false;hudSince=0;}
        bool wasY=yDown;
        const bool menuNow=button(menuButton);
        const bool menuEdge=menuNow && !menuDown && !flatScreen;menuDown=menuNow;
        if(open || (!menuNow && menuHeld && !menuStays && time-menuSince>=350000000)) menuHeld=false;
        if(!menuNow && menuHeld) menuStays=true;
        if(menuEdge) {
            if(menuHeld) menuHeld=false;
            else if(open) {open=false;awayRequired=true;}
            else if(squeeze(leftSqueeze)>.50f) followTap=true;
            else if(fighting) menuTap=true;
            else {menuTap=menuHeld=true;menuStays=false;menuSince=time;}
        }
        xDown=button(leftX);
        aDown=button(orderButton);bDown=button(rightB);yDown=button(leftY);
        leftPull=squeeze(leftTrigger);leftGrip=squeeze(leftSqueeze);
        // Always reserve the physical grip chord, even after a stick-role remap.
        if(leftEdge && leftGrip>.50f && !fighting) return Command::ToggleVR;
        // Latch Y at press time. Releasing grip before Y cannot open the menu.
        if(!flatScreen && yDown && !wasY && !leftEdge && !rightClick) {
            if(leftGrip>.50f && !fighting) cinemaTap=!open && !xDown;
            else {
                open=!open;armed=magic=false;resetSticks();glance=0;awayRequired=true;
            }
        }
        float mod=cfg.modifier==Controls::Grip?leftGrip:0;
        modifier=mod>(modifier?.35f:.68f);
        auto locate=[&](XrAction a,XrSpace space,XrPosef& out) {
            get.action=a;
            XrActionStatePose p{XR_TYPE_ACTION_STATE_POSE};
            XrSpaceLocation loc{XR_TYPE_SPACE_LOCATION};
            constexpr auto valid=XR_SPACE_LOCATION_POSITION_VALID_BIT|XR_SPACE_LOCATION_ORIENTATION_VALID_BIT;
            if(!ok(xrGetActionStatePose(session,&get,&p)) || !p.isActive ||
               !ok(xrLocateSpace(space,base,time,&loc)) || (loc.locationFlags&valid)!=valid) return false;
            out=loc.pose;return true;
        };
        oriented[0]=locate(leftAim,leftPointer,aims[0]);
        oriented[1]=locate(aim,right,aims[1]);
        bool held=select||order;
        float pull=squeeze(trigger),grasp=squeeze(rightSqueeze);
        rightPull=pull;rightHold=grasp;
        triggerDown=pull>(triggerDown?.24f:.54f);
        gripOrder=grasp>(gripOrder?.25f:.57f);
        leftDown=leftPull>(leftDown?.24f:.54f);
        select=triggerDown || bDown;
        order=gripOrder || aDown;
        // Latch the role on the down edge. Releasing the modifier first
        // must never flash the HUD or send another Tab.
        if(!rightClick || open) {hudHold=false;hudSince=0;}
        if(stickEdge && !held && !select && !order && !fighting) {
            mapTap=leftGrip>.50f;
            if(!mapTap) hudSince=time;
        }
        // Wait a moment in case the left stick follows.
        if(hudSince && time-hudSince>=90000000) hudHold=true;
        stickPos[0]=stickPos[1]={};
        // One sleeping stick must not inhibit the other. Only an explicit
        // menu or focus change requires a return to neutral. Intentional
        // movement dismisses a glance instead of locking out vertical travel.
        if(!open) {
            auto stick=[&](int i,XrAction action)->XrVector2f {
                XrActionStateVector2f value{XR_TYPE_ACTION_STATE_VECTOR2F};
                get.action=action;
                if(!ok(xrGetActionStateVector2f(session,&get,&value)) || !value.isActive) {
                    stickReady[i]=false;return {};
                }
                stickPos[i]=value.currentState;
                XrVector2f out{axis(value.currentState.x),axis(value.currentState.y)};
                if(!out.x && !out.y) stickReady[i]=true;
                return stickReady[i]?out:XrVector2f{};
            };
            auto l=stick(0,move),r=stick(1,turn);
            sticks(bothDown?XrVector2f{}:l,rightClick?XrVector2f{}:r,cfg);
            sticksReady=stickReady[0] || stickReady[1];
        }
        bool moving=travel.x || travel.y || rotateStick.x || rotateStick.y;
        tracked[0]=locate(grip,left,grips[0]);tracked[1]=locate(rightGrip,rightHand,grips[1]);
        const bool idle=!fighting && !open && !xDown && !rightClick && !leftEdge && !cinemaTap && !moving && !order;
        const bool released=!held && !select && leftPull<.15f;
        // Both wrists must be raised together in the forward field of view.
        // Relax the limits after opening so small tremors don't rewind the scroll.
        V a=vec(grips[0].position)-viewer,b=vec(grips[1].position)-viewer;
        V mid=(a+b)*.5f;
        auto high=[&](V d) {
            return d.y>(mapVisible?-.20f:-.12f) && d.y<.34f && d.dot(look)>.16f &&
                   d.dot(d)<(mapVisible?.90f:.69f) && d.unit().dot(look)>(mapVisible?.60f:.70f);
        };
        bool scroll=idle && released && cfg.radar && radar.valid() && tracked[0] && tracked[1] &&
                    high(a) && high(b) && mid.unit().dot(look)>(mapVisible?.81f:.91f);
        if(!scroll) {mapVisible=false;mapGlance=0;}
        else {
            if(!mapGlance || time<mapGlance) mapGlance=time;
            XrTime elapsed=time-mapGlance;
            mapVisible=elapsed>=160000000;
            float t=std::clamp(float(elapsed-160000000)/230000000.f,0.f,1.f);
            reveal=t*t*(3-2*t);
        }

        // Choose the most directly viewed wrist until activation. Keep that
        // owner while the opposite controller moves in to point at an icon.
        Board boards[2];
        bool watch=idle && !scroll && cfg.magic && cfg.touch;
        int choice=-1;
        float best=1;
        const V lens=look.unit();
        for(int i=0;i<2;i++) {
            if(!tracked[i] || (magic && (i==0)!=abilities)) continue;
            boards[i].place(vec(grips[i].position),viewer);
            if(!(i?spells:portrait).valid()) continue;
            const V place=portalAt(grips[i]);
            if(!magic) {
                // Only the ring opens the wheel, not any raised hand.
                const float off=missed(place,viewer,lens);
                if(off<best) {choice=i;best=off;}
                continue;
            }
            V d=boards[i].origin-viewer;
            if(d.dot(d)<.04f || d.dot(d)>1.44f) continue;
            // Stay open from the ring up to the top of the wheel.
            float facing=std::max(d.unit().dot(lens),(place-viewer).unit().dot(lens));
            // Keep the portrait open while the player reads details to its left.
            if(abilities && stats.dx>0)
                facing=std::max(facing,(d-boards[i].right*.45f).unit().dot(lens));
            if(facing>=.84f) choice=i;
        }
        if(!open && (!cfg.touch || !cfg.magic || (choice<0 && !held && !select && !leftDown))) awayRequired=false;
        if(!watch || choice<0 || awayRequired || (!magic && !released) ||
           (magic && abilities && leftPull>=.15f)) {
            magic=false;glance=0;candidate=-1;
        } else if(!magic) {
            if(choice!=candidate || !glance || time<glance) {glance=time;candidate=choice;}
            if(time-glance>=240000000) {magic=true;abilities=choice==0;armed=false;}
        }
        const float passed=portalTime && time>portalTime?std::min(.1f,float(time-portalTime)*1e-9f):0.f;
        portalTime=time;
        for(int i=0;i<2;i++) {
            auto& p=portals[i];
            const auto& map=i?spells:portrait;
            const bool shown=!fighting && tracked[i] && cfg.magic && cfg.touch && !open && !magic && !mapVisible && !flatScreen;
            if(tracked[i]) p.place=portalAt(grips[i]);
            p.filled=map.valid();
            if(p.filled) p.crop=map;
            p.fade=std::clamp(p.fade+(shown?passed*4:-passed*9),0.f,1.f);
            const float seen=shown && candidate==i && glance?std::clamp(float(time-glance)/240000000.f,0.f,1.f):0.f;
            p.gaze=std::max(seen,p.gaze-passed*5);
        }
        if(open && tracked[0]) {
            panel.place(viewer+a,viewer);
            panel.controls=controlsTab;panel.laser=laserTab;panel.guide=guideTab;panel.options=optionsTab;panel.debug=debugTab;
            V d=panel.origin-viewer;
            visible=d.dot(d)>=.04f;
        } else if(mapVisible) {
            visible=true;mapCrop=radar;
            panel.place(viewer+mid-V{0,.15f,0},viewer);
            panel.right=panel.right.unit()*.34f;
            panel.up=panel.up.unit()*(.34f/radar.aspect);
        } else if(magic) {
            visible=true;panel=boards[choice];
            crop=abilities?portrait:spells;
            info=abilities?stats:UnitInfo{};
            // A taller window grows upwards. The wheel itself keeps its place.
            const float tall=crop.tall();
            panel.right=panel.right.unit()*.24f;panel.up=panel.up.unit()*(.24f*tall);
            panel.origin=panel.origin+panel.up*(.5f-.5f/tall);
        }
        if(bDown) pull=1.f;
        if(!open || !visible || pull<.3f) repeating=Command::None;
        if(!magic || !cfg.dwell) dwell={};
        // A change of pointing hand must not interpolate across the player.
        bool useLeft=magic && !abilities;
        if(beamLeft!=useLeft) {beamLeft=useLeft;aimFilter={};}
        int hand=beamLeft?0:1;
        aimValid=oriented[hand] && (beamLeft?leftPull>=0:(pull>=0 || grasp>=0 || aDown));
        if(aimValid) {
            rayStart=vec(aims[hand].position);ray=head(aims[hand].orientation).forward;
            aimFilter.apply(rayStart,ray,time,cfg.aimSmooth,true);
        } else aimFilter={};
        if(!magic) {tipHeld={};tipAimed=0;}
        if(!visible || mapVisible) {armed=false;return Command::None;}
        if(aimValid) panel.aim(rayStart,ray);
        if(magic) {
            panel.hover=Command::None;
            spell=crop.target(panel.u,panel.v);
            if(spell.x>=0) {
                panel.u=(spell.x-crop.x)/crop.dx;panel.v=(spell.y-crop.y)/crop.dy;
            }
            bool press=abilities?select:leftDown;
            bool free=abilities?!select:(!select && leftPull<.15f);
            if(free && aimValid) armed=true;
            else if(armed && press && aimValid && (abilities || !select)) {cast=int(spell.button);armed=false;}
            else if(!aimValid || press || select) armed=false;
            // The tooltip follows the laser, or the gaze if the laser is away.
            // While the laser is on the wheel, a glance at another icon must
            // not take over, or two tooltips would replace each other for ever.
            const bool here=aimValid && panel.u>=0 && panel.u<1 && panel.v>=0 && panel.v<1;
            if(here) {
                tip=crop.peek(panel.u,panel.v);
                if(tip.x<0) tip=crop.stay(tipHeld,panel.u,panel.v,1.5f);
                if(tip.x>=0) tipAimed=time;
            }
            if(tip.x<0 && (!here || time-tipAimed>450000000)) {
                Board gaze=panel;gaze.aim(viewer,look);
                tip=crop.stay(tipHeld,gaze.u,gaze.v,1.5f);
                if(tip.x<0) tip=crop.peek(gaze.u,gaze.v,1.15f);
            }
            if(tip.x>=0) {tipHeld=tip;tipSeen=time;}
            else if(tipHeld.x>=0 && time-tipSeen<250000000) tip=tipHeld;
            else tipHeld={};
            if(cfg.dwell && free && !cast) {
                Board gaze=panel;gaze.aim(viewer,look);
                auto focus=crop.target(gaze.u,gaze.v);
                // A switch such as overcast needs the trigger. Resting the head
                // on it would flip it again and again.
                if(crop.changesWheel(int(focus.button))) focus={};
                // Keep the same icon through small shakes. Do not count time
                // spent off it, transfer progress to neighbours or reuse a stale token.
                bool same=dwell.slot && dwell.token==crop.token;
                if(same && !focus.button) {
                    auto nearIcon=crop.target(gaze.u,gaze.v,1.24f);
                    if(nearIcon.button==dwell.slot) focus=nearIcon;
                }
                if(same && !focus.button && time>=dwell.last && time-dwell.last<=120000000 &&
                   crop.target(gaze.u,gaze.v,1.55f).button==dwell.slot) {
                    if(!dwell.miss) dwell.miss=time;
                } else if(dwell.update(time,crop.token,int(focus.button))) cast=int(focus.button);
                dwell.u=gaze.u;dwell.v=gaze.v;
                if(focus.x>=0) {
                    dwell.u=(focus.x-crop.x)/crop.dx;
                    dwell.v=(focus.y-crop.y)/crop.dy;
                }
            } else dwell={};
            return Command::None;
        }
        if(!aimValid) {armed=false;repeating=Command::None;return Command::None;}
        if(repeating!=panel.hover) repeating=Command::None;
        if(pull<.3f) armed=true;
        else if(pull>.72f && armed) {
            armed=false;
            for(int i=0;i<Board::tabs;++i) if(panel.hover==Board::tabCommand(i)) {
                controlsTab=i==1;laserTab=i==2;guideTab=i==3;optionsTab=i==4;debugTab=i==5;
            }
            panel.controls=controlsTab;panel.laser=laserTab;panel.guide=guideTab;panel.options=optionsTab;panel.debug=debugTab;
            item=panel.hover==Command::DebugItem?panel.item:-1;
            if(angleEdit(panel.hover)) {
                repeating=panel.hover;repeatAfter=time+425000000;
            }
            return panel.hover;
        } else if(repeating!=Command::None && pull>.55f && time>=repeatAfter) {
            repeatAfter=time+52000000;
            return repeating;
        }
        return Command::None;
    }
};
}
