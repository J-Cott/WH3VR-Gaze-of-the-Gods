#pragma once
#include "partial.h"
#include <atomic>

namespace bvr {
// Windows delivers wheel pulses without a stick ID or a return-to-centre
// message. Each axis gets its own expiry. Raw and legacy reports of the same
// movement only refresh the deadline, never add extra travel.
struct StickAxes {
    float x=0,y=0,turn=0;
    int source=0;
    float height=0;
    bool fast=false;
    static StickAxes pad(const XINPUT_GAMEPAD& p) {
        return {p.sThumbLX/32768.f,p.sThumbLY/32768.f,p.sThumbRX/32768.f,2,p.sThumbRY/32768.f,
                (p.wButtons&XINPUT_GAMEPAD_LEFT_THUMB) && !(p.wButtons&XINPUT_GAMEPAD_LEFT_SHOULDER)};
    }
};
struct ScrollInput {
    int source=0;
    bool armed=false;
    void reset() {source=0;armed=false;clear();}
    struct Axis {
        std::atomic<ULONGLONG> pulse{0};
        void record(int delta,ULONGLONG now) {
            if(delta) pulse.store((now<<1)|(delta>0));
        }
        int read(ULONGLONG now,int hold,bool invert) const {
            auto value=pulse.load();
            if(!value || now-(value>>1)>=ULONGLONG(hold)) return 0;
            return ((value&1)!=0)!=invert?1:-1;
        }
    };
    Axis x,y;
    std::atomic<unsigned> legacy{0},raw{0};
    void clear() {x.pulse=0;y.pulse=0;}
    bool wheel(UINT msg,WPARAM w,ULONGLONG now) {
        if(msg!=WM_MOUSEWHEEL && msg!=WM_MOUSEHWHEEL) return false;
        int delta=GET_WHEEL_DELTA_WPARAM(w);
        if(!delta) return false;
        (msg==WM_MOUSEHWHEEL?x:y).record(delta,now);
        ++legacy;
        return true;
    }
    void mouse(const RAWMOUSE& m,ULONGLONG now) {
        int delta=SHORT(m.usButtonData);
        if(!delta || !(m.usButtonFlags&(RI_MOUSE_WHEEL|RI_MOUSE_HWHEEL))) return;
        if(m.usButtonFlags&RI_MOUSE_WHEEL) y.record(delta,now);
        if(m.usButtonFlags&RI_MOUSE_HWHEEL) x.record(delta,now);
        ++raw;
    }
    template<class Sink> int tick(PartialControls& controls,Sink& m,ULONGLONG now,int head,StickAxes sticks={},float dt=0) {
        auto& c=controls.config;
        if(sticks.source!=source) {
            controls.speed(m,false);controls.driveKeys(m,0);
            controls.side=controls.forward=controls.turn={};controls.heightWheel(m,0,0);
            clear();armed=false;source=sticks.source;
        }
        if(!m.focus() || m.controlled() || m.physical(VK_MENU) || (m.physical(VK_SHIFT) && !controls.fast) ||
           m.physical(VK_LWIN) || m.physical(VK_RWIN) || m.busy() || m.cursor().x<0) {
            controls.speed(m,false);clear();controls.driveKeys(m,0);controls.heightWheel(m,0,0);return 0;
        }
        int h=0,v=0;
        if(source) {
            // Never mix the same motion arriving as a wheel event with stick data.
            clear();
            if(std::abs(sticks.x)<.24f && std::abs(sticks.y)<.24f && std::abs(sticks.turn)<.24f && std::abs(sticks.height)<.24f) armed=true;
            if(!armed) {controls.speed(m,false);controls.driveKeys(m,0);return 0;}
            h=controls.side.update(sticks.x/.34f);v=controls.forward.update(sticks.y/.34f);
            int turn=controls.turn.update(sticks.turn/.34f);
            if(turn) head=turn;
            controls.heightWheel(m,sticks.height,dt);
        } else {
            h=x.read(now,c.scrollHold,c.reverseX);v=y.read(now,c.scrollHold,c.reverseY);
        }
        controls.speed(m,sticks.fast && (h || v));
        auto pair=[](int d){return d<0?1:d>0?2:0;};
        controls.driveKeys(m,pair(h)|(pair(v)<<2)|(pair(head)<<4));
        return (h?1:0)|(v?2:0)|(source && controls.turn.dir?4:0)|(source && controls.lift.dir?8:0);
    }
};

// Only the game's own HWND thread is observed. The window thread publishes
// two pulse timestamps. All keyboard ownership stays on the render thread.
struct ScrollListener {
    static inline ScrollInput input;
    static inline std::atomic<HWND> window{nullptr};
    HHOOK hook=nullptr;
    static void process(MSG& msg,HWND game,HWND foreground) {
        if(!game || !WindowMouse::accepts(game,msg.hwnd) || !WindowMouse::accepts(game,foreground)) return;
        if(msg.message==WM_MOUSEWHEEL && ULONG_PTR(GetMessageExtraInfo())==PartialMouse::wheelTag) return;
        if(msg.message==WM_INPUT) {
            RAWINPUT packet{};
            UINT bytes=sizeof(packet);
            // Leave the raw packet intact for Windows and the game's pointer.
            if(GetRawInputData(reinterpret_cast<HRAWINPUT>(msg.lParam),RID_INPUT,&packet,&bytes,
                               sizeof(RAWINPUTHEADER))==sizeof(packet) && packet.header.dwType==RIM_TYPEMOUSE)
                input.mouse(packet.data.mouse,GetTickCount64());
        } else if(input.wheel(msg.message,msg.wParam,GetTickCount64())) {
            msg.message=WM_NULL;msg.wParam=0;msg.lParam=0;
        }
    }
    static LRESULT CALLBACK receive(int code,WPARAM remove,LPARAM param) {
        if(code==HC_ACTION && remove==PM_REMOVE && param) {
            MSG& msg=*reinterpret_cast<MSG*>(param);
            if(msg.message==WM_MOUSEWHEEL || msg.message==WM_MOUSEHWHEEL || msg.message==WM_INPUT)
                process(msg,window.load(),GetForegroundWindow());
        }
        return CallNextHookEx(nullptr,code,remove,param);
    }
    bool start(HWND game) {
        DWORD process=0;
        DWORD thread=game?GetWindowThreadProcessId(game,&process):0;
        if(!thread || process!=GetCurrentProcessId() || hook) return false;
        input.reset();input.raw=0;input.legacy=0;
        hook=SetWindowsHookExW(WH_GETMESSAGE,receive,nullptr,thread);
        if(!hook) return false;
        window.store(game);
        return true;
    }
    void stop() {
        window.store(nullptr);
        if(hook) UnhookWindowsHookEx(hook);
        hook=nullptr;
        input.clear();
    }
};
}
