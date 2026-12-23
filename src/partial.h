#pragma once
#include "hand.h"
#include <Xinput.h>
#include "desktop.h"

namespace bvr {
// Draw only a timed notice. No full-screen capture or eye buffers.
struct DesktopBanner {
    Overlay ui;
    ComPtr<ID3D11DeviceContext> draw;
    ComPtr<ID3D11VertexShader> vs;
    ComPtr<ID3D11Buffer> empty;
    ComPtr<ID3D11PixelShader> ps;
    ComPtr<ID3D11SamplerState> sampler;
    bool show(ID3D11Device* d,ID3D11RenderTargetView* target) {
        if(!target || GetTickCount64()>=ui.until) return true;
        ComPtr<ID3D11DeviceContext> ctx;
        d->GetImmediateContext(&ctx);
        if(!sampler) {
            Projection blank{};
            D3D11_BUFFER_DESC buf{};buf.ByteWidth=sizeof(blank);buf.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
            D3D11_SUBRESOURCE_DATA init{&blank,0,0};
            if(FAILED(d->CreateBuffer(&buf,&init,empty.ReleaseAndGetAddressOf()))) return false;
            D3D11_SAMPLER_DESC s{};
            s.Filter=D3D11_FILTER_MIN_MAG_MIP_LINEAR;
            s.AddressU=s.AddressV=s.AddressW=D3D11_TEXTURE_ADDRESS_CLAMP;
            s.ComparisonFunc=D3D11_COMPARISON_NEVER;
            if(FAILED(d->CreateDeferredContext(0,draw.ReleaseAndGetAddressOf())) ||
               FAILED(d->CreateVertexShader(bvr_vs,sizeof bvr_vs,nullptr,vs.ReleaseAndGetAddressOf())) ||
               FAILED(d->CreatePixelShader(bvr_desktop,sizeof bvr_desktop,nullptr,ps.ReleaseAndGetAddressOf())) ||
               FAILED(d->CreateSamplerState(&s,&sampler))) return false;
        }
        if(ui.key!=ui.notice) {
            if(!ui.paint(d,ctx.Get(),false,{}, {},false,ui.notice)) return false;
            ui.key=ui.notice;
        }
        ComPtr<ID3D11Resource> resource;
        ComPtr<ID3D11Texture2D> tex;
        target->GetResource(&resource);
        if(FAILED(resource.As(&tex))) return false;
        D3D11_TEXTURE2D_DESC desc{};tex->GetDesc(&desc);
        float w=std::min(desc.Width*.74f,desc.Height*.78f);
        D3D11_VIEWPORT vp{(desc.Width-w)*.5f,desc.Height*.105f,w,w*Overlay::banner/Board::width,0,1};
        draw->RSSetViewports(1,&vp);
        draw->OMSetRenderTargets(1,&target,nullptr);
        draw->VSSetShader(vs.Get(),nullptr,0);
        draw->VSSetConstantBuffers(0,1,empty.GetAddressOf());
        draw->PSSetShader(ps.Get(),nullptr,0);
        draw->PSSetSamplers(0,1,sampler.GetAddressOf());
        draw->PSSetShaderResources(0,1,ui.srv.GetAddressOf());
        draw->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        draw->Draw(3,0);
        ComPtr<ID3D11CommandList> list;
        if(FAILED(draw->FinishCommandList(FALSE,&list))) return false;
        ctx->ExecuteCommandList(list.Get(),TRUE);
        return true;
    }
};
struct PartialConfig {
    int slot=0,rate=9,zone=40,yaw=15,lean=10;
    bool invert=false,clicks=true,flatHeightKeys=true;
    int scrollHold=150,desktopAxes=3;
    bool reverseX=false,reverseY=false;
    void read(const std::wstring& file) {
        auto get=[&](LPCWSTR name,int def,int lo,int hi) {
            return std::clamp(int(GetPrivateProfileIntW(L"Partial",name,def,file.c_str())),lo,hi);
        };
        flatHeightKeys=get(L"FlatHeightKeys",1,0,1)!=0;
        desktopAxes=get(L"DesktopAxes",3,0,3);
        scrollHold=get(L"ScrollHoldMs",150,60,350);
        reverseX=get(L"ScrollInvertX",0,0,1)!=0;
        reverseY=get(L"ScrollInvertY",0,0,1)!=0;
        slot=get(L"Pad",0,0,4);rate=get(L"WheelRate",9,1,20);
        zone=get(L"PointerZone",40,10,90);
        yaw=get(L"HeadYaw",15,3,60);lean=get(L"HeadLean",10,2,50);
        invert=get(L"InvertWheel",0,0,1)!=0;clicks=get(L"SendClicks",1,0,1)!=0;
    }
};

struct PartialMouse : WindowMouse {
    // VD or a physical mouse owns the cursor unless stick aiming is enabled.
    static constexpr ULONG_PTR wheelTag=0x42565248;
    bool stick=false;
    Pointer cursor() {
        POINT pt{};
        if(!focus() || !GetClientRect(hwnd,&area) || !GetCursorPos(&pt)) return {};
        destination=pt;
        if(!inside() || !ScreenToClient(hwnd,&pt)) return {};
        return Pointer::client(pt.x,pt.y,area.right,area.bottom,0);
    }
    bool move(Pointer p) {return stick?WindowMouse::move(p):cursor().x>=0;}
    bool physical(int vk) const {return (GetAsyncKeyState(vk)&0x8000)!=0;}
    bool key(int vk,bool down) {
        if(down && (!focus() || physical(vk))) return false;
        auto event=shiftKey(down);
        event.ki.wScan=WORD(MapVirtualKeyW(vk,MAPVK_VK_TO_VSC));
        return event.ki.wScan && SendInput(1,&event,sizeof(event))==1;
    }
    bool wheel(int ticks) {
        if(!ticks || cursor().x<0) return false;
        INPUT e{};e.type=INPUT_MOUSE;e.mi.dwFlags=MOUSEEVENTF_WHEEL;
        e.mi.dwExtraInfo=wheelTag;
        e.mi.mouseData=DWORD(ticks*WHEEL_DELTA);
        return SendInput(1,&e,sizeof(e))==1;
    }
};

// Require a deliberate crossing to start, then stop well inside the zone.
// Both yaw and sideways lean are relative to a seated neutral pose.
struct TurnZone {
    int dir=0;
    int update(float v) {
        if(!std::isfinite(v)) return dir=0;
        if(std::abs(v)>=1) dir=v>0?1:-1;
        else if(v*dir<.75f) dir=0;
        return dir;
    }
};
struct HeadZone {
    V origin{},right{};
    float yaw=0;
    bool centred=false;
    TurnZone gate;
    int sample(V position,V direction,const PartialConfig& c,bool reset=false) {
        float angle=std::atan2(direction.x,-direction.z);
        if(!std::isfinite(angle) || std::abs(direction.y)>.97f ||
           !std::isfinite(position.dot(position)) || std::abs(direction.dot(direction)-1)>.02f) {
            *this={};return 0;
        }
        if(!centred || reset) {
            origin=position;yaw=angle;right={std::cos(yaw),0,std::sin(yaw)};
            centred=true;gate={};return 0;
        }
        float turn=std::remainder(angle-yaw,6.2831853f)*57.29578f/c.yaw;
        float lean=(position-origin).dot(right)*100.f/c.lean;
        return gate.update(std::abs(turn)>=std::abs(lean)?turn:lean);
    }
};
// Feed raw Touch axes through the same thresholds and key
// ownership as a desktop pad. A sleeping controller cannot repeat old input.
inline XINPUT_GAMEPAD screenPad(const Wrist& w) {
    XINPUT_GAMEPAD p{};
    auto axis=[](float x){return SHORT(std::clamp(x,-1.f,1.f)*32767);};
    if(w.stickReady[0]) {p.sThumbLX=axis(w.stickPos[0].x);p.sThumbLY=axis(w.stickPos[0].y);if(w.leftClick) p.wButtons|=XINPUT_GAMEPAD_LEFT_THUMB;}
    if(w.stickReady[1]) {p.sThumbRX=axis(w.stickPos[1].x);p.sThumbRY=axis(w.stickPos[1].y);}
    if(w.oriented[0] || w.tracked[0]) {
        p.bLeftTrigger=BYTE(std::clamp(w.leftPull,0.f,1.f)*255);
        if(w.leftGrip>.5f) p.wButtons|=XINPUT_GAMEPAD_LEFT_SHOULDER;
        if(w.xDown) p.wButtons|=XINPUT_GAMEPAD_X;
        if(w.yDown) p.wButtons|=XINPUT_GAMEPAD_Y;
    }
    if(w.aimValid) {
        if(w.select) p.wButtons|=XINPUT_GAMEPAD_B;
        if(w.order) p.wButtons|=XINPUT_GAMEPAD_A;
        if(w.rightClick) p.wButtons|=XINPUT_GAMEPAD_RIGHT_THUMB;
    }
    return p;
}
struct PartialControls {
    PartialConfig config;
    bool armed=false,trigger=false,stickCursor=false,point=false;
    WORD previous=0;
    int held=0;
    float wheelTime=0;
    int wheelDir=0;
    TurnZone side,forward,turn,lift,look;
    Hand hand;
    OrderModifier mod;
    static constexpr char keys[]="ADSWQEZX";
    // The game moves its own camera in these modes. Holding the stick down
    // holds the game's Speed-up camera key, Left Shift. Shift also queues
    // orders, so let go before any click, trigger or shortcut.
    bool fast=false;
    // The game wants both clicks of a double-click on almost the same pixel.
    // A laser never holds that still, so repeat the place of the first one.
    struct Steady {
        Pointer at{};
        float since=9;
        bool down=false,loose=false;
        static bool close(Pointer a,Pointer b) {return std::abs(a.x-b.x)<=.016f && std::abs(a.y-b.y)<=.030f;}
        Pointer hold(Pointer p,bool press,float dt) {
            since+=dt;
            const bool edge=press && !down;
            down=press;
            if(p.x<0) return p;
            if(edge) {
                loose=false;
                if(!(at.x>=0 && since<.5f && close(p,at))) at=p;
                since=0;
            }
            // A longer pull is a drag. Follow it as soon as it really moves.
            if(press && !loose && (since>.35f || !close(p,at))) loose=true;
            return press && !loose?at:p;
        }
    } steady;
    template<class Sink> void speed(Sink& m,bool wanted) {
        if(wanted==fast) return;
        if(m.sendShift(wanted)) fast=wanted;
    }
    static bool centred(const XINPUT_GAMEPAD& p) {
        return !p.wButtons && p.bLeftTrigger<32 && p.bRightTrigger<32 &&
            std::abs(int(p.sThumbLX))<8200 && std::abs(int(p.sThumbLY))<8200 &&
            std::abs(int(p.sThumbRX))<8200 && std::abs(int(p.sThumbRY))<8200;
    }
    template<class Sink> void driveKeys(Sink& m,int desired) {
        for(int pass=0;pass<2;++pass) for(int i=0;i<8;++i) {
            int bit=1<<i;
            if(((desired^held)&bit) && int(bool(desired&bit))==pass && m.key(keys[i],pass!=0)) held^=bit;
        }
    }
    template<class Sink> void release(Sink& m) {
        speed(m,false);driveKeys(m,0);hand.stop(m);mod.stop(m);m.mapKey(false);m.cinema(false);
        trigger=point=armed=false;previous=0;
        wheelTime=0;wheelDir=0;side=forward=turn=lift=look={};
    }
    template<class Sink> void heightWheel(Sink& m,float value,float dt) {
        int height=lift.update(value/.34f);
        if(!height) {wheelDir=0;wheelTime=0;return;}
        wheelTime+=std::clamp(dt,0.f,.05f)*std::max(1.f,config.rate*std::abs(value));
        if(height!=wheelDir || wheelTime>=1) {
            m.wheel(config.invert?height:-height);
            wheelTime=height==wheelDir?wheelTime-1:0;
            wheelDir=height;
        }
    }
    template<class Sink> void tick(Sink& m,const XINPUT_GAMEPAD& p,const Controls& c,float dt,int head,
                                   const Pointer* ray=nullptr) {
        m.cinema(false);m.mapKey(false);
        bool ctrl=m.controlled(),alt=m.physical(VK_MENU);
        if(!m.focus() || !allowPointer(ctrl,alt,m.physical(VK_RMENU),m.physical(VK_LWIN)||m.physical(VK_RWIN))) {
            release(m);return;
        }
        if(!armed) {
            if(!centred(p)) {release(m);return;}
            armed=true;
        }
        auto b=p.wButtons;
        auto edge=WORD(b & ~previous);previous=b;
        bool grip=b&XINPUT_GAMEPAD_LEFT_SHOULDER;
        bool multi=b&XINPUT_GAMEPAD_X;
        bool rClick=b&XINPUT_GAMEPAD_RIGHT_THUMB;
        trigger=p.bRightTrigger>(trigger?60:136);
        bool select=trigger || (b&XINPUT_GAMEPAD_B);
        bool order=b&(XINPUT_GAMEPAD_A|XINPUT_GAMEPAD_RIGHT_SHOULDER);
        bool busy=hand.held || hand.pending() || select || order || m.busy();
        bool special=alt || ctrl || multi || p.bLeftTrigger>37 || mod.requested || (m.shifted() && !fast);
        const bool sprint=(b&XINPUT_GAMEPAD_LEFT_THUMB) && !grip && !special && !busy && !(b&XINPUT_GAMEPAD_Y);
        if(!sprint) speed(m,false);
        if((edge&XINPUT_GAMEPAD_BACK) && !grip && !busy) stickCursor=!stickCursor;
        if(edge&XINPUT_GAMEPAD_RIGHT_THUMB) point=!grip && !busy;
        if(!rClick) point=false;
        if(grip && !special && !busy) {
            if(edge&XINPUT_GAMEPAD_Y) m.cinema(true);
            else if(edge&XINPUT_GAMEPAD_RIGHT_THUMB) m.mapKey(true);
        }
        auto unit=[](SHORT s){return std::clamp(s/32767.f,-1.f,1.f);};
        XrVector2f l{unit(p.sThumbLX),unit(p.sThumbLY)},r{unit(p.sThumbRX),unit(p.sThumbRY)};
        if(!ray && rClick && !stickCursor) r={};
        Pointer pos=ray?*ray:m.cursor();
        m.stick=ray || stickCursor;
        if(stickCursor && pos.x>=0) {
            // A precision curve for small card targets, with a faster sweep at full deflection.
            auto velocity=[&](float v) {float x=Wrist::axis(v);return x*std::abs(x)*dt*1.05f;};
            pos.x=std::clamp(pos.x+velocity(r.x),.005f,.995f);
            pos.y=std::clamp(pos.y-velocity(r.y)*m.area.right/std::max(1L,m.area.bottom),.005f,.995f);
        }
        if(m.stick) pos=steady.hold(pos,select && !order,dt);
        float pull=p.bLeftTrigger/255.f;
        bool allowMod=(!ctrl || mod.ctrl || multi) && (!alt || mod.alt || (grip && !multi));
        if(!allowMod && mod.requested) hand.stop(m);
        mod.drive(m,allowMod,pull,hand.held || hand.pending() || m.busy(),grip?1.f:0.f,multi);
        if(config.clicks) hand.drive(m,Hand::Battle,pos,select,order,&mod,multi?1.f:pull);
        else if(m.stick && pos.x>=0) m.move(pos);
        bool alternate=grip && c.modifier==Controls::Grip;
        XrVector2f walk{},spin{};
        auto route=[&](int role,XrVector2f axis) {
            if(role==Controls::Disabled) return;
            auto& dest=role==Controls::Map?walk:spin;
            dest.x=std::clamp(dest.x+axis.x,-1.f,1.f);
            dest.y=std::clamp(dest.y+axis.y,-1.f,1.f);
        };
        route(alternate?c.altLeft:c.left,l);
        if(!stickCursor) route(alternate?c.altRight:c.right,r);
        // Do not turn a camera shortcut into a control group or Alt command.
        if(special || busy || mod.held || hand.held || m.kDown || m.tabDown) {
            walk=spin={};head=0;pos={};
        }
        int x=side.update(walk.x/.34f),z=forward.update(walk.y/.34f);
        int yaw=turn.update(spin.x/.34f);
        int aim=look.update(point && pos.x>=0?(pos.x-.5f)*200/config.zone:0);
        if(!yaw) yaw=point && !ray?aim:head;
        if(!sprint || (!x && !z)) speed(m,false);
        else speed(m,true);
        auto pair=[](int v){return v<0?1:v>0?2:0;};
        int motion=pair(x)|(pair(z)<<2)|(pair(yaw)<<4);
        // Native battle height stays active even when the ray crosses a card
        // or leaves the game window, where scroll events can be swallowed.
        if(ray && config.flatHeightKeys) {
            int height=lift.update((config.invert?-spin.y:spin.y)/.34f);
            driveKeys(m,motion|(pair(height)<<6));
        } else {
            driveKeys(m,motion);
            heightWheel(m,ray || pos.x>=0?spin.y:0,dt);
        }
    }
};
}
