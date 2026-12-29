#pragma once
#include "render.h"

namespace bvr {
// How a direction in the room lies in a frozen game picture. Matches the camera
// crop in PS before eye-specific disparity. Linear, so it also takes a whole
// line: x and y have to be divided by z, which is the depth into the picture.
struct PictureLens {
    Basis physical,source,basis;
    float zoom=1,lens=1,vertical=1,aspect=1,lift=0;
    PictureLens(const Frame& frame,const XrView* eyes,Settings& cfg,float yaw) {
        const Pose viewer=centre(eyes);
        physical=tilt(viewer.axes,stereoRoll(eyes));
        frame.lens(cfg);
        aspect=frame.aspect;
        source=yawBasis(frame.axes,cfg.reproject?frame.yaw-yaw:0.f);
        basis=cfg.correction.orient(tilt(viewer.axes,stereoRoll(eyes)*.01f*cfg.roll));
        vertical=calibration(cfg)*(cfg.vertical?1.f:1.f/frame.aspect);
        zoom=cfg.viewPercent*.01f;
        lens=halfTan(cfg.fov)/calibration(cfg);
        lift=cfg.hudLift*.02f;
    }
    // x and y are tangents in the headset, already with zoom and side fit.
    V turn(float x,float y,float z) const {
        const auto p=source.local(basis.forward*z+(basis.right*x+basis.up*y)*lens);
        return {p.x/(vertical*lens*aspect),p.y/(vertical*lens)-lift*p.z,p.z};
    }
    V line(V room) const {
        const V q=physical.local(room);
        return turn(q.x*zoom,q.y*zoom,q.z);
    }
};
// What a pointer rests on.
enum class Aim {None,Panel,Scene,Hidden};
// Project a controller ray onto the centre view at the selected range, or at
// ground if the place where it meets the map is known.
inline Pointer pointAt(const Frame& frame,const XrView* eyes,Settings cfg,float yaw,V start,V direction,const Renderer* hud=nullptr,Pointer* onFlat=nullptr,
                       const V* ground=nullptr,Aim* aim=nullptr,Pointer* scenery=nullptr) {
    auto on=[&](Aim what,Pointer at) {if(aim) *aim=what;return at;};
    on(Aim::None,{});
    if(scenery) *scenery={};
    if(!frame.valid || frame.aspect<=0) return {};
    Pose viewer=centre(eyes);
    auto physical=tilt(viewer.axes,stereoRoll(eyes));
    auto origin=physical.local(start-viewer.pos),dir=physical.local(direction);
    float distance=cfg.reach();
    if(dir.z<=.001f || origin.z>=distance) return {};
    V hit=origin+dir*((distance-origin.z)/dir.z);
    float x=hit.x/distance,y=hit.y/distance;
    if(cfg.overview) {
        float scale=.68f*std::min(1.f,frame.aspect);
        x/=scale;y*=frame.aspect/scale;
    } else {
        const PictureLens lens(frame,eyes,cfg,yaw);
        auto fit=[&] {
            x*=lens.zoom;y*=lens.zoom;
            float side=std::max(0.f,std::abs(x)-.45f);
            x+=std::copysign(side*side*.015f*cfg.sideFit,x);
        };
        fit();
        if(hud && cfg.liveHud && cfg.paired()) {
            const float size=hud->hudShown;
            Pointer pos{.5f+.5f*x/(lens.vertical*frame.aspect*size),.5f-.5f*(y/lens.vertical-cfg.hudLift*.02f)/size};
            if(onFlat) {*onFlat=pos;onFlat->x=std::clamp(pos.x,0.f,.9999f);onFlat->y=std::clamp(pos.y,0.f,.9999f);}
            if(hud->hudMoved) {
                if(hud->onTools(pos,cfg.controls.locked)) return on(Aim::Panel,pos);
                Pointer game;
                if(hud->currentHud.find(pos,game,&hud->paint.map)) return on(Aim::Panel,game);
            } else if(hud->onHud(pos,cfg.controls.locked)) return on(Aim::Panel,pos);
        }
        if(ground) {
            // The eyes see the map from beside the hand. Look at the place
            // itself, not along the laser.
            const V q=physical.local(*ground-viewer.pos);
            if(q.z<=.001f) return {};
            x=q.x/q.z;y=q.y/q.z;fit();
        }
        const V p=lens.turn(x,y,1);
        if(p.z<=.001f) return {};
        x=p.x/p.z;y=p.y/p.z;
    }
    if(!(std::abs(x)<1 && std::abs(y)<1)) return {};
    const Pointer scene{.5f+.5f*x,.5f-.5f*y};
    if(scenery) *scenery=scene;
    // The game still has the panel here that the headset shows elsewhere. A
    // click meant for the map must not press one of its buttons.
    if(hud && hud->hudMoved && !cfg.overview && cfg.paired() && hud->currentHud.contains(scene) && hud->paint.map.painted(scene)) return on(Aim::Hidden,{});
    return on(Aim::Scene,scene);
}
// The game keeps the army panel in the middle of its own screen, and the map
// behind it is out of reach for the mouse: no sword over an enemy, no order.
// While the laser rests there, ask the script to slide the panel away.
struct StepAside {
    HudRegions was;
    PaintMap paint;
    Pointer at;
    bool on=false;
    ULONGLONG since=0,seen=0;
    void update(Aim aim,Pointer scene,Pointer flat,const HudRegions& hud,const PaintMap& painted,bool held,ULONGLONG now) {
        if(!on) {
            if(aim!=Aim::Hidden || held) {since=0;return;}
            if(!since) since=now;
            if(now-since<90) return;
            on=true;was=hud;paint=painted;seen=now;
        }
        Pointer ignored;
        // Where the headset showed the panel, the laser wants it back.
        const bool behind=scene.x>=0 && (aim==Aim::Scene || aim==Aim::Hidden) && was.contains(scene) && !was.find(flat,ignored,&paint);
        if(scene.x>=0) at=scene;
        if(behind || held) seen=now;
        if(now-seen>250) {on=false;since=0;}
    }
    // The script knows the request by numbers above the usual 0 to 1.
    Pointer tell(Pointer usual) const {
        if(!on || at.x<0) return usual;
        return {at.x+2,at.y+2};
    }
};
// Follows the place where the laser meets the campaign map. The answer comes
// from the depth of the picture, a frame or two late, so remember how high the
// ground is there and let the laser of this moment meet that height.
struct MapLaser {
    bool known=false,straight=false,edge=false;
    float height=0,along=0;
    V point{};
    ULONGLONG when=0;
    int answers=0;
    // game metres per metre in the room
    void answer(const float (&r)[4],const TraceState::Ray& ray,float scale,ULONGLONG now) {
        when=now;
        const bool hit=r[1]>.5f && r[0]>0;
        if(!hit && !(r[2]>0)) {known=false;return;}
        straight=!hit;edge=hit && r[1]>1.5f;
        along=hit?r[0]:r[2];
        const V at=(straight?ray.eye:ray.start)+ray.dir*along;
        const float up=ray.height+(at.y-ray.eye.y)*scale;
        // Leaves and rocks make the ground a little rough. Real steps are kept.
        height=known && std::abs(up-height)<.35f?height+(up-height)*.6f:up;
        known=true;++answers;
    }
    // eye and its camera's height now, and where the laser is now.
    bool place(V eye,float camera,V start,V dir,float scale,ULONGLONG now) {
        if(!known || now-when>400) {known=false;return false;}
        const V from=straight?eye:start;
        float t=along;
        if(dir.y<-.04f) {
            const float y=eye.y+(height-camera)/scale;
            const float meets=(y-from.y)/dir.y;
            if(meets>along*.4f && meets<along*2.5f) t=meets;
        }
        point=from+dir*t;
        return true;
    }
    // Before the first answer, or without depth: level ground below the head.
    bool level(V eye,float above,V start,V dir) {
        if(dir.y>=-.05f) return false;
        const float t=(eye.y-above-start.y)/dir.y;
        if(!(t>.05f && t<60)) return false;
        point=start+dir*t;
        return true;
    }
};
// Ask where the laser meets the picture that is on show.
inline bool traceLaser(Renderer& r,const XrView* eyes,Settings cfg,float yaw,V start,V dir) {
    const auto* f=r.depthFrame();
    if(!f) return false;
    const PictureLens lens(*f,eyes,cfg,yaw);
    const V eye=vec(eyes[r.sync.drawn].pose.position);
    const V a=lens.line(start-eye),b=lens.line(dir);
    const float m=float(cfg.scale);
    return r.askLaser(*f,{a.x,a.y,a.z,a.z*m},{b.x,b.y,b.z,b.z*m},{start,dir,eye,f->camera.pos.y});
}

// All desktop side effects live here. Only own button presses started by this
// session. A release is still necessary if game focus or tracking disappears.
struct WindowMouse {
    HWND hwnd{};
    RECT area{};
    POINT destination{};
    const char* issue="ready";
    unsigned moved=0,skipped=0;
    bool kDown=false,tabDown=false;
    static bool accepts(HWND game,HWND window) {
        return sameWindow(game,window);
    }
    bool focus() const {
        DWORD pid=0;
        return hwnd && accepts(hwnd,GetForegroundWindow()) && GetWindowThreadProcessId(hwnd,&pid) &&
               pid==GetCurrentProcessId() && IsWindowVisible(hwnd) && !IsIconic(hwnd);
    }
    static LONG absolute(LONG pixel,LONG start,int extent) {
        return LONG(std::clamp((int64_t(pixel-start)*65536+32768)/std::max(1,extent),int64_t(0),int64_t(65535)));
    }
    INPUT movement() const {
        INPUT event{};event.type=INPUT_MOUSE;
        event.mi.dwFlags=MOUSEEVENTF_MOVE|MOUSEEVENTF_ABSOLUTE|MOUSEEVENTF_VIRTUALDESK;
        event.mi.dx=absolute(destination.x,GetSystemMetrics(SM_XVIRTUALSCREEN),GetSystemMetrics(SM_CXVIRTUALSCREEN));
        event.mi.dy=absolute(destination.y,GetSystemMetrics(SM_YVIRTUALSCREEN),GetSystemMetrics(SM_CYVIRTUALSCREEN));
        return event;
    }
    bool inside() const {
        HWND found=WindowFromPoint(destination);
        DWORD pid=0;
        return found && GetWindowThreadProcessId(found,&pid) && pid==GetCurrentProcessId() && accepts(hwnd,found);
    }
    bool move(Pointer p) {
        issue="focus or client bounds";
        if(!focus() || !GetClientRect(hwnd,&area) || area.right<=0 || area.bottom<=0) return false;
        destination={LONG(p.x*area.right),LONG(p.y*area.bottom)};
        issue="target outside game";
        if(!PtInRect(&area,destination) || !ClientToScreen(hwnd,&destination) || !inside()) return false;
        POINT cursor{};
        if(GetCursorPos(&cursor) && cursor.x==destination.x && cursor.y==destination.y) {
            ++skipped;issue="ready";return true;
        }
        ++moved;
        INPUT event=movement();
        issue="mouse move rejected";
        if(SendInput(1,&event,sizeof(INPUT))!=1) return false;
        issue="ready";return true;
    }
    INPUT button(int which,bool down) const {
        INPUT input=down?movement():INPUT{};
        input.type=INPUT_MOUSE;
        input.mi.dwFlags|=which==1?(down?MOUSEEVENTF_LEFTDOWN:MOUSEEVENTF_LEFTUP):
                                  (down?MOUSEEVENTF_RIGHTDOWN:MOUSEEVENTF_RIGHTUP);
        return input;
    }
    bool send(int which,bool down) {
        if(down && (!focus() || !inside() || busy())) {issue="focus, target or physical mouse";return false;}
        INPUT input=button(which,down);
        if(SendInput(1,&input,sizeof(input))!=1) {issue="mouse button rejected";return false;}
        return true;
    }
    static INPUT shiftKey(bool down) {
        INPUT event{};event.type=INPUT_KEYBOARD;
        event.ki.wScan=0x2a;
        event.ki.dwFlags=KEYEVENTF_SCANCODE|(down?0:KEYEVENTF_KEYUP);
        return event;
    }
    static INPUT cinemaKey(bool down) {
        auto event=shiftKey(down);
        event.ki.wScan=WORD(MapVirtualKeyW('K',MAPVK_VK_TO_VSC));
        return event;
    }
    bool cinema(bool down) {
        if(down==kDown) return true;
        if(down && (!focus() || (GetAsyncKeyState('K')&0x8000))) return false;
        auto event=cinemaKey(down);
        if(!event.ki.wScan || SendInput(1,&event,sizeof(event))!=1) return false;
        kDown=down;return true;
    }
    // One of the number keys above the letters. 1 has scan code 2.
    int digitDown=0;
    bool digit(int n,bool down) {
        if(down && (!focus() || n<1 || n>9 || digitDown)) return false;
        if(!down && !digitDown) return true;
        auto event=shiftKey(down);
        event.ki.wScan=WORD(1+(down?n:digitDown));
        if(SendInput(1,&event,sizeof(event))!=1) return false;
        digitDown=down?n:0;return true;
    }
    // The game's own exit and options menu.
    bool escDown=false;
    bool menuKey(bool down) {
        if(down==escDown) return true;
        if(down && (!focus() || (GetAsyncKeyState(VK_ESCAPE)&0x8000))) return false;
        auto event=shiftKey(down);
        event.ki.wScan=0x01;
        if(SendInput(1,&event,sizeof(event))!=1) return false;
        escDown=down;return true;
    }
    // The Space bar shows ranges and orders for as long as it is down.
    bool spaceDown=false;
    bool space(bool down) {
        if(down==spaceDown) return false;
        if(down && (!focus() || controlled() || (GetAsyncKeyState(VK_SPACE)&0x8000))) return false;
        auto event=shiftKey(down);
        event.ki.wScan=0x39;
        if(SendInput(1,&event,sizeof(event))!=1) return false;
        spaceDown=down;return true;
    }
    bool mapKey(bool down) {
        if(down==tabDown) return true;
        if(down && (!focus() || (GetAsyncKeyState(VK_TAB)&0x8000))) return false;
        auto input=shiftKey(down);
        input.ki.wScan=0x0f;
        if(SendInput(1,&input,sizeof(input))!=1) return false;
        tabDown=down;return true;
    }
    static INPUT controlKey(bool down) {
        auto input=shiftKey(down);
        input.ki.wScan=0x1d; // Left Ctrl
        return input;
    }
    bool controlled() const {return (GetAsyncKeyState(VK_CONTROL)&0x8000)!=0;}
    bool sendControl(bool down) {
        if(down && (!focus() || controlled())) return false;
        auto input=controlKey(down);
        return SendInput(1,&input,sizeof(input))==1;
    }
    static INPUT altKey(bool down) {
        auto input=shiftKey(down);
        input.ki.wScan=0x38; // Left Alt, without the extended-key flag.
        return input;
    }
    bool altDown() const {return (GetAsyncKeyState(VK_LMENU)&0x8000)!=0;}
    bool sendAlt(bool down) {
        if(down && (!focus() || altDown())) return false;
        auto input=altKey(down);
        return SendInput(1,&input,sizeof(INPUT))==1;
    }
    bool shifted() const {return (GetAsyncKeyState(VK_LSHIFT)&0x8000)!=0;}
    bool sendShift(bool down) {
        if(down && (!focus() || shifted())) return false;
        auto event=shiftKey(down);
        return SendInput(1,&event,sizeof(event))==1;
    }
    bool busy() const {return ((GetAsyncKeyState(VK_LBUTTON)|GetAsyncKeyState(VK_RBUTTON))&0x8000)!=0;}
};
// WH3's unit groups: a number selects one, Ctrl and a number makes one.
// Each step gets its own frame, or the game can see the number before Ctrl.
struct GroupKeys {
    int number=0,step=0;
    bool assign=false,ownCtrl=false;
    ULONGLONG at=0;
    bool busy() const {return step!=0;}
    bool press(int n,bool make) {
        if(step || n<1 || n>9) return false;
        number=n;assign=make;ownCtrl=false;step=1;return true;
    }
    template<class Mouse> void stop(Mouse& mouse) {
        mouse.digit(0,false);
        if(ownCtrl) mouse.sendControl(false);
        ownCtrl=false;step=0;
    }
    // Returns the number once its key went down.
    template<class Mouse> int drive(Mouse& mouse,ULONGLONG now) {
        if(!step) return 0;
        if(!mouse.focus()) {stop(mouse);return 0;}
        if(step==1) {
            if(assign && !mouse.controlled()) {
                if(!ownCtrl) {
                    if(!mouse.sendControl(true)) {stop(mouse);return 0;}
                    ownCtrl=true;at=now;
                } else if(now-at>400) stop(mouse);
                return 0;
            }
            if(ownCtrl && now-at<20) return 0;
            if(!mouse.digit(number,true)) {stop(mouse);return 0;}
            at=now;step=2;return number;
        }
        if(step==2 && now-at>=45) {
            mouse.digit(number,false);at=now;step=3;
        } else if(step==3 && now-at>=20) stop(mouse);
        return 0;
    }
};
// Don't take ownership of an existing keypress or re-press on focus return.
inline bool allowPointer(bool ctrl,bool alt,bool rightAlt,bool win) {
    return !win && !rightAlt && !(ctrl && alt);
}
struct OrderModifier {
    bool armed=false,held=false,requested=false,ready=false,alt=false,ctrl=false;
    int kind() const {return ctrl?3:alt?2:1;}
    int indicator() const {return ready?kind():0;}
    template<class Sink> bool release(Sink& sink) {
        ready=false;
        if(held && (ctrl?sink.sendControl(false):alt?sink.sendAlt(false):sink.sendShift(false))) held=false;
        return !held;
    }
    template<class Sink> void stop(Sink& sink) {
        armed=requested=false;
        if(release(sink)) alt=ctrl=false;
    }
    template<class Sink> void drive(Sink& sink,bool allowed,float pull,bool dragging=false,float grip=0,bool multi=false) {
        if(!allowed || (!multi && (pull<0 || grip<0)) || !sink.focus()) {stop(sink);return;}
        if(!multi && pull<.15f && !(dragging && requested)) {
            stop(sink);armed=!held;return;
        }
        if(armed && (multi || pull>.34f)) {armed=false;requested=true;}
        if(!requested) {if(held) stop(sink);return;}
        // Either squeeze order works. Keep the modifier through mouse-up,
        // then allow the user to switch back without releasing the trigger.
        int next=dragging && (held || ready)?kind():multi?3:grip>(alt?.30f:.55f)?2:1;
        if(next!=kind()) {
            if(!release(sink)) return;
            ctrl=next==3;alt=next==2;
        }
        // Do not own a key the player already holds on the keyboard.
        ready=ctrl?sink.controlled():alt?sink.altDown():sink.shifted();
        if(!ready && (ctrl?sink.sendControl(true):alt?sink.sendAlt(true):sink.sendShift(true))) held=true;
    }
    bool blocked(float pull) const {return (requested || pull>.34f || held) && !ready;}
};
struct Hand {
    enum Mode {Inactive,Battle};
    Mode mode=Inactive;
    int held=0;
    bool armed=false,failed=false,moved=false;
    Pointer deferred{};
    int deferredButton=0,deferredKind=0;
    bool pending() const {return deferred.x>=0;}
    template<class Mouse> void stop(Mouse& mouse) {
        armed=false;mode=Inactive;deferred={};
        if(held && !mouse.send(held,false)) {failed=true;return;}
        held=0;
    }
    template<class Mouse> void drive(Mouse& mouse,Mode next,Pointer p,bool select,bool order,
                                     const OrderModifier* modifier=nullptr,float pull=0) {
        failed=moved=false;
        if(next!=mode || next==Inactive) {
            stop(mouse);
            if(held || next==Inactive) return;
            mode=next;
        }
        if(!held && mouse.busy()) {armed=false;deferred={};return;}
        if(!(p.x>=0 && p.x<1 && p.y>=0 && p.y<1)) {
            stop(mouse);
            return;
        }
        // Let Windows sample the modifier before a simultaneous press.
        // Preserve the first point so a fast drag starts where it was aimed.
        if(pending()) {
            if(!modifier || !modifier->ready || modifier->kind()!=deferredKind ||
               (deferredButton==1?order:select)) {deferred={};armed=false;return;}
            p=deferred;deferred={};order=deferredButton==2;select=!order;
        }
        if(!mouse.move(p)) {stop(mouse);failed=true;return;}
        moved=true;
        if(armed && !held && select!=order && modifier && modifier->blocked(pull)) {
            if(modifier->requested && modifier->held) {
                deferred=p;deferredButton=select?1:2;deferredKind=modifier->kind();
            } else armed=false;
            return;
        }
        if(held && !(held==1?select:order)) {
            if(!mouse.send(held,false)) {failed=true;return;}
            held=0;
        }
        if(!select && !order) armed=true;
        else if(armed && !held) {
            armed=false;
            if(select==order) return;
            int button=select?1:2;
            if(mouse.send(button,true)) held=button;
            else failed=true;
        }
    }
};
}
