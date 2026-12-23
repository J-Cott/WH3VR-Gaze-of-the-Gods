#pragma once
#include "render.h"

namespace bvr {
// Project a controller ray onto the centre view at the selected range. Match the
// camera crop in PS before eye-specific disparity, including the F10 panel.
inline Pointer pointAt(const Frame& frame,const XrView* eyes,Settings cfg,float yaw,V start,V direction,const Renderer* hud=nullptr,Pointer* onFlat=nullptr) {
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
        frame.lens(cfg);
        const auto source=yawBasis(frame.axes,cfg.reproject?frame.yaw-yaw:0.f);
        const auto basis=cfg.correction.orient(tilt(viewer.axes,stereoRoll(eyes)*.01f*cfg.roll));
        float vertical=calibration(cfg)*(cfg.vertical?1.f:1.f/frame.aspect);
        float zoom=cfg.viewPercent*.01f;
        x*=zoom;y*=zoom;
        float side=std::max(0.f,std::abs(x)-.45f);
        x+=std::copysign(side*side*.015f*cfg.sideFit,x);
        if(hud && cfg.liveHud && cfg.paired()) {
            const float size=hud->hudShown;
            Pointer pos{.5f+.5f*x/(vertical*frame.aspect*size),.5f-.5f*(y/vertical-cfg.hudLift*.02f)/size};
            if(onFlat) {*onFlat=pos;onFlat->x=std::clamp(pos.x,0.f,.9999f);onFlat->y=std::clamp(pos.y,0.f,.9999f);}
            if(hud->hudMoved) {
                if(hud->onTools(pos,cfg.controls.locked)) return pos;
                Pointer game;
                if(hud->currentHud.find(pos,game)) return game;
            } else if(hud->onHud(pos,cfg.controls.locked)) return pos;
        }
        float lens=halfTan(cfg.fov)/calibration(cfg);
        auto p=source.local(basis.forward+(basis.right*x+basis.up*y)*lens);
        if(p.z<=.001f) return {};
        x=p.x/(p.z*vertical*lens*frame.aspect);y=p.y/(p.z*vertical*lens)-cfg.hudLift*.02f;
    }
    if(!(std::abs(x)<1 && std::abs(y)<1)) return {};
    const Pointer scene{.5f+.5f*x,.5f-.5f*y};
    // The game still has the panel here that the headset shows elsewhere. A
    // click meant for the map must not press one of its buttons.
    if(hud && hud->hudMoved && !cfg.overview && cfg.paired() && hud->currentHud.contains(scene)) return {};
    return scene;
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
        return game && window && (window==game || IsChild(game,window) || IsChild(window,game) ||
                                   GetAncestor(window,GA_ROOT)==GetAncestor(game,GA_ROOT));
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
