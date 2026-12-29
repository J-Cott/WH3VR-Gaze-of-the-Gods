#include "desktoplook.h"
#include "scroll.h"
#include <cassert>

using namespace bvr;
namespace {
struct DesktopInput {
    bool stick=false,kDown=false,tabDown=false,active=true,keys[256]{};
    int button=0,wheels=0;
    RECT area{0,0,1920,1080};
    Pointer position{.5f,.5f};
    bool focus() const {return active;}
    bool physical(int k) const {return keys[k];}
    bool controlled() const {return keys[VK_CONTROL];}
    bool shifted() const {return keys[VK_SHIFT];}
    bool altDown() const {return keys[VK_MENU];}
    bool key(int k,bool down) {
        if(down && keys[k]) return false;
        keys[k]=down;return true;
    }
    bool sendShift(bool down) {return key(VK_SHIFT,down);}
    bool sendControl(bool down) {return key(VK_CONTROL,down);}
    bool sendAlt(bool down) {return key(VK_MENU,down);}
    void cinema(bool down) {kDown=down;}
    void mapKey(bool down) {tabDown=down;}
    bool busy() const {return button!=0;}
    Pointer cursor() {return position;}
    void wheel(int n) {wheels+=n;}
    bool move(Pointer p) {position=p;return true;}
    bool send(int b,bool down) {button=down?b:0;return true;}
};
}
static void testScroll() {
    PartialControls a;
    DesktopInput m;
    ScrollInput s;
    auto delta=[](int amount){return MAKEWPARAM(0,WORD(amount));};
    auto tick=[&](ULONGLONG now){return s.tick(a,m,now,0);};
    assert(!s.wheel(WM_MOUSEMOVE,delta(120),1));
    assert(!s.wheel(WM_MOUSEWHEEL,0,1));
    assert(s.wheel(WM_MOUSEWHEEL,delta(30),10));
    assert(tick(11)==2 && m.keys['W'] && !m.button && !m.wheels);
    assert(s.wheel(WM_MOUSEHWHEEL,delta(-120),40));
    assert(tick(50)==3 && m.keys['A'] && m.keys['W']);
    assert(s.wheel(WM_MOUSEHWHEEL,delta(1),65));
    assert(tick(70)==3 && !m.keys['A'] && m.keys['D']);
    assert(tick(160)==1 && !m.keys['W'] && m.keys['D']);
    assert(tick(215)==0 && !a.held);
    RAWMOUSE r{};
    r.usButtonFlags=RI_MOUSE_WHEEL|RI_MOUSE_LEFT_BUTTON_DOWN;r.usButtonData=WORD(-120);
    s.mouse(r,300);
    assert(tick(300)==2 && m.keys['S']);
    s.wheel(WM_MOUSEWHEEL,delta(-120),300);
    assert(tick(450)==0 && !a.held);
    a.config.reverseX=a.config.reverseY=true;
    r.usButtonFlags=RI_MOUSE_HWHEEL;s.mouse(r,500);
    s.wheel(WM_MOUSEWHEEL,delta(120),501);
    assert(tick(501)==3 && m.keys['D'] && m.keys['S']);
    m.button=1;assert(!tick(520) && !a.held && m.button==1);
    m.button=0;assert(!tick(530) && !a.held);
    s.mouse(r,540);m.active=false;assert(!tick(541) && !a.held);
    m.active=true;assert(!tick(542));
    s.mouse(r,550);m.keys[VK_CONTROL]=true;assert(!tick(551) && !a.held);
    m.keys[VK_CONTROL]=false;m.keys['D']=true;
    s.mouse(r,560);tick(561);tick(800);assert(!a.held && m.keys['D']);
    m.keys['D']=false;m.position={};s.mouse(r,820);assert(!tick(821));
    puts("PASS  Scroll WASD signs, repeats, diagonals, expiry, inversion, raw input, drag and focus guards");
    m.position={.5f,.5f};
    for(int path:{1,2}) {
        assert(!s.tick(a,m,830,0,{1,0,0,path}) && !a.held);
        s.tick(a,m,841,0,{0,0,0,path});
        s.wheel(WM_MOUSEWHEEL,delta(120),842);
        s.tick(a,m,843,0,{1,0,-1,path});
        assert(m.keys['D'] && m.keys['Q'] && !m.keys['W'] && !m.keys['S']);
        s.tick(a,m,850,0,{-1,1,1,path});
        assert(m.keys['A'] && m.keys['W'] && m.keys['E'] && !m.keys['Q'] && !m.keys['D']);
        s.tick(a,m,860,0,{0,-1,0,path});
        assert(m.keys['S'] && !m.keys['A'] && !m.keys['E']);
        assert(!s.tick(a,m,862,0,{0,0,0,path}) && !a.held);
        assert(s.tick(a,m,863,0,{0,0,0,path,1},.02f)==8 && m.wheels==-1 && !a.held);
        assert(s.tick(a,m,864,0,{0,0,-1,path,-1},.02f)==12 && m.wheels==0 && m.keys['Q']);
        assert(!s.tick(a,m,865,0,{0,0,0,path}) && !a.held);
        puts("PASS  Direct desktop right stick lifts and turns without feeding W or S");
    }
    XINPUT_GAMEPAD sticks{};sticks.sThumbLX=-32768;sticks.sThumbRX=32767;
    s.tick(a,m,880,0,StickAxes::pad(sticks));
    assert(m.keys['A'] && m.keys['E'] && !m.keys['W'] && !m.keys['S']);
    assert(!tick(881) && !a.held);
    puts("PASS  Two distinct sticks override duplicate vertical wheel pulses, preserve pointer and release on loss");
    ScrollListener hook;
    assert(!hook.start(nullptr));
    auto wnd=CreateWindowExW(0,L"STATIC",L"scroll test",0,0,0,1,1,HWND_MESSAGE,nullptr,nullptr,nullptr);
    assert(wnd && hook.start(wnd));
    assert(PostMessageW(wnd,WM_MOUSEHWHEEL,delta(120),0));
    MSG msg{};
    assert(PeekMessageW(&msg,wnd,WM_MOUSEHWHEEL,WM_MOUSEHWHEEL,PM_REMOVE));
    // A message-only window has no foreground view. Its wheel must pass through.
    assert(msg.message==WM_MOUSEHWHEEL && !hook.input.legacy.load());
    hook.process(msg,wnd,wnd);
    assert(msg.message==WM_NULL && hook.input.legacy.load()==1);
    for(UINT event:{WM_LBUTTONDOWN,WM_MOUSEMOVE,WM_RBUTTONUP}) {
        msg.message=event;hook.process(msg,wnd,wnd);
        assert(msg.message==event && hook.input.legacy.load()==1);
    }
    hook.stop();assert(!hook.hook && !hook.window.load());
    assert(DestroyWindow(wnd));
    puts("PASS  Game-thread wheel listener lifecycle and background event passthrough");
}
void testPartial(ID3D11Device* device,ID3D11DeviceContext* ctx) {
    testScroll();
    PartialControls a;
    DesktopInput m;
    Controls layout;
    XINPUT_GAMEPAD p{};
    {
        Wrist w;w.stickReady[0]=w.stickReady[1]=w.aimValid=true;
        Pointer hit{.3f,.25f};
        auto drive=[&] {a.tick(m,screenPad(w),layout,.02f,0,&hit);};
        drive();assert(a.armed && m.stick && m.position.x==.3f);
        w.stickPos[0]={1,0};w.stickPos[1]={-1,1};drive();
        assert(m.keys['D'] && m.keys['Q'] && !m.keys['W'] && !m.keys['S'] && !m.wheels && m.keys['X'] && !m.keys['Z']);
        w.stickPos[0]={-1,-1};w.stickPos[1]={1,-1};drive();
        assert(m.keys['A'] && m.keys['S'] && m.keys['E'] && !m.keys['D'] && !m.keys['Q'] && !m.wheels && m.keys['Z'] && !m.keys['X']);
        hit={};drive();assert(m.keys['Z']);
        hit={.3f,.25f};a.config.invert=true;drive();assert(m.keys['X'] && !m.keys['Z']);
        w.stickReady[0]=w.stickReady[1]=false;drive();assert(!a.held);
        // Hold the left stick down to travel faster. The game's own speed-up
        // key is Shift, so it may never leak into a click or an order.
        a.config.invert=false;hit={.3f,.25f};
        w.stickReady[0]=w.stickReady[1]=true;w.stickPos[0]={0,1};w.stickPos[1]={};drive();
        assert(m.keys['W'] && !m.shifted());
        w.leftClick=true;drive();drive();assert(m.shifted() && a.fast && m.keys['W']);
        w.stickPos[1]={1,0};drive();assert(m.shifted() && m.keys['W'] && m.keys['E']);w.stickPos[1]={};
        w.stickPos[0]={};drive();assert(!m.shifted() && !a.fast);
        w.stickPos[0]={0,1};drive();assert(m.shifted());
        w.select=true;drive();assert(!m.shifted() && m.button==1 && !m.keys['W']);
        w.select=false;drive();drive();assert(!m.button && m.shifted() && m.keys['W']);
        w.tracked[0]=true;w.leftGrip=.9f;drive();assert(!m.shifted());w.leftGrip=0;drive();assert(m.shifted());w.tracked[0]=false;
        w.leftClick=false;drive();assert(!m.shifted() && m.keys['W']);
        w.leftClick=true;drive();a.release(m);assert(!m.shifted() && !m.keys['W'] && !a.fast);
        w.leftClick=false;w.stickPos[0]={};drive();drive();a.config.invert=true;
        w.stickReady[0]=w.stickReady[1]=false;drive();
        puts("PASS  Flat Touch stick click holds the game's fast camera and never shifts a click");
        w.select=true;drive();assert(m.button==1);
        hit.x=.6f;drive();assert(m.position.x==.6f && m.button==1);
        hit={};w.aimValid=false;drive();assert(!m.button);
        a.release(m);a={};m={};
        puts("PASS  Flat Touch sticks independently strafe, turn and lift with ray drag and tracking loss");
    }
    {
        // Two quick pulls with a trembling laser land on one pixel, as the
        // game's double-click needs. A drag and a later click move freely.
        Wrist w;w.aimValid=true;Pointer hit{.40f,.90f};
        auto drive=[&](bool press,float x,float y,int frames=1) {hit={x,y};w.select=press;for(int i=0;i<frames;i++) a.tick(m,screenPad(w),layout,.011f,0,&hit);};
        drive(false,.40f,.90f,3);
        drive(true,.40f,.90f);assert(m.button==1 && m.position.x==.40f);
        drive(true,.406f,.908f,6);assert(m.position.x==.40f && m.position.y==.90f);
        drive(false,.407f,.905f,8);assert(!m.button && m.position.x==.407f);
        drive(true,.408f,.893f);assert(m.button==1 && m.position.x==.40f && m.position.y==.90f);
        drive(false,.41f,.89f,70);assert(!m.button);
        drive(true,.41f,.89f);assert(m.position.x==.41f && m.button==1);
        drive(true,.50f,.70f);assert(m.position.x==.50f);drive(true,.501f,.70f);assert(m.position.x==.501f);
        drive(false,.6f,.6f,2);drive(true,.7f,.5f);assert(m.position.x==.7f);
        drive(true,.702f,.5f,40);assert(m.position.x==.702f);
        a.release(m);a={};m={};
        puts("PASS  Partial VR double-click lands on one pixel, drags and separate clicks stay free");
    }
    auto tick=[&](int head=0) {a.tick(m,p,layout,.02f,head);};
    auto rest=[&]() {p={};tick();tick();};
    p.sThumbLY=32767;tick();assert(!a.armed && !m.keys['W']);
    rest();assert(a.armed);
    p.sThumbLY=p.sThumbLX=p.sThumbRY=32767;p.sThumbRX=-32768;tick();
    assert(m.keys['W'] && m.keys['D'] && m.keys['Q'] && m.wheels==-1);
    p.sThumbLX=9400;tick();assert(m.keys['D'] && m.wheels==-1);
    p.sThumbLX=7800;tick();assert(!m.keys['D']);
    for(int i=0;i<4;i++) tick();
    assert(m.wheels==-2);
    p.sThumbLY=p.sThumbLX=p.sThumbRY=-32768;p.sThumbRX=32767;tick(-1);
    assert(m.keys['S'] && m.keys['A'] && m.keys['E'] && !m.keys['Q'] && !m.keys['W'] && m.wheels==-1);
    rest();a.config.invert=true;p.sThumbRY=32767;tick();assert(m.wheels==0);
    rest();p.wButtons=XINPUT_GAMEPAD_LEFT_SHOULDER;p.sThumbLX=32767;tick();
    assert(m.keys['E'] && !m.keys['D']);
    rest();tick(1);assert(m.keys['E']);
    p.wButtons=XINPUT_GAMEPAD_RIGHT_THUMB;m.position.x=.27f;tick(1);
    assert(a.point && m.keys['Q'] && !m.keys['E']);
    m.position.x=.33f;tick();assert(m.keys['Q']);
    m.position.x=.4f;tick();assert(!m.keys['Q']);
    m.position.x=.9f;tick();assert(m.keys['E']);rest();assert(!m.keys['E']);
    m.position.x=.5f;
    p.wButtons=XINPUT_GAMEPAD_LEFT_THUMB;p.sThumbLY=32767;tick();assert(!a.stickCursor && m.keys['W']);
    p.sThumbLY=0;p.wButtons=XINPUT_GAMEPAD_BACK;tick();tick();assert(a.stickCursor);
    p.wButtons=XINPUT_GAMEPAD_RIGHT_THUMB;p.sThumbRX=32767;
    for(int i=0;i<12;i++) tick();
    assert(m.position.x>.7f && m.keys['E']);rest();assert(!m.keys['E']);
    p.bRightTrigger=240;tick();assert(m.button==1);
    p.sThumbRX=-32768;tick();assert(m.button==1 && !m.keys['Q']);
    rest();assert(!m.button);
    p.wButtons=XINPUT_GAMEPAD_RIGHT_SHOULDER;tick();assert(m.button==2);
    p.wButtons=XINPUT_GAMEPAD_A;tick();assert(m.button==2);
    rest();p.wButtons=XINPUT_GAMEPAD_X|XINPUT_GAMEPAD_B;tick();
    assert(m.controlled() && !m.button);tick();assert(m.button==1);
    rest();assert(!m.controlled() && !m.button);
    p.bLeftTrigger=220;tick();tick();assert(m.shifted());
    p.wButtons=XINPUT_GAMEPAD_LEFT_SHOULDER;tick();tick();assert(m.altDown() && !m.shifted());
    p.bRightTrigger=230;tick();assert(m.button==1);
    m.active=false;tick();assert(!m.button && !m.altDown() && !a.armed);
    m.active=true;tick();assert(!m.button && !m.altDown());rest();
    p.wButtons=XINPUT_GAMEPAD_LEFT_SHOULDER|XINPUT_GAMEPAD_Y;tick();assert(m.kDown);
    tick();assert(!m.kDown);rest();
    p.wButtons=XINPUT_GAMEPAD_LEFT_SHOULDER|XINPUT_GAMEPAD_RIGHT_THUMB;tick();assert(m.tabDown && !a.point);
    tick();assert(!m.tabDown);rest();
    m.keys['W']=true;p.sThumbLY=32767;tick();a.release(m);assert(m.keys['W']);
    m.keys['W']=false;rest();p.sThumbLY=32767;tick();a.release(m);assert(!m.keys['W']);
    puts("PASS  Partial VR sticks, wheel, point turning, cursor, drag, modifiers and key release");

    DesktopLook look;
    vr::TrackedDevicePose_t pose{};
    pose.bDeviceIsConnected=pose.bPoseIsValid=true;
    pose.eTrackingResult=vr::TrackingResult_Running_OK;
    auto& mat=pose.mDeviceToAbsoluteTracking.m;
    mat[2][2]=1;
    auto sample=[&](int t,bool reset=false){return look.update(pose,a.config,t,reset);};
    assert(sample(1)==0 && look.zone.centred);
    mat[0][3]=.11f;assert(sample(10)==1);
    mat[0][3]=.08f;assert(sample(20)==1);
    mat[0][3]=.05f;assert(sample(30)==0);
    mat[0][2]=-std::sin(.29f);mat[2][2]=std::cos(.29f);
    assert(sample(40)==1 && sample(50,true)==0);
    mat[0][2]=0;mat[2][2]=1;
    assert(sample(60)==-1 && sample(315)==0 && !look.zone.centred);
    mat[0][3]=0;assert(sample(330)==0 && look.zone.centred);
    pose.bPoseIsValid=false;assert(sample(340)==0 && !look.zone.centred);
    puts("PASS  Partial VR seated yaw, lean, hysteresis, recenter, frozen and invalid poses");

    DesktopBanner banner;
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width=640;desc.Height=480;desc.MipLevels=desc.ArraySize=desc.SampleDesc.Count=1;
    desc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;desc.BindFlags=D3D11_BIND_RENDER_TARGET;
    ComPtr<ID3D11Texture2D> tex,copy;
    ComPtr<ID3D11RenderTargetView> target;
    assert(SUCCEEDED(device->CreateTexture2D(&desc,nullptr,&tex)));
    assert(SUCCEEDED(device->CreateRenderTargetView(tex.Get(),nullptr,&target)));
    desc.Usage=D3D11_USAGE_STAGING;desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;desc.BindFlags=0;
    assert(SUCCEEDED(device->CreateTexture2D(&desc,nullptr,&copy)));
    const float black[4]{};
    auto verify=[&](bool visible) {
        ctx->ClearRenderTargetView(target.Get(),black);
        assert(banner.show(device,target.Get()));
        ctx->CopyResource(copy.Get(),tex.Get());
        D3D11_MAPPED_SUBRESOURCE data{};
        assert(SUCCEEDED(ctx->Map(copy.Get(),0,D3D11_MAP_READ,0,&data)));
        auto pixels=static_cast<unsigned char*>(data.pData);
        assert(pixels[3]==0 && pixels[62*data.RowPitch+320*4+3]==(visible?255:0));
        ctx->Unmap(copy.Get(),0);
    };
    banner.ui.show("Partial VR on");verify(true);
    banner.ui.until=0;verify(false);
    puts("PASS  Partial VR desktop banner and expiry");
}
