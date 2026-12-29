// Drive the add-on's real frame loop for a whole battle without the game or a
// headset. The shipped Lua script steers a synthetic scene through the real
// mailbox files, one or more callbacks per frame. The headset is a stub.
#define _CRT_SECURE_NO_WARNINGS
#include <windows.h>
// Keep the build independent of whatever window or key is active meanwhile.
static HWND testWindow;
static HWND WINAPI testForeground() {return testWindow;}
static SHORT WINAPI testKey(int) {return 0;}
// Every frame lasts 11 ms on the add-on's clock, however long it takes here.
static ULONGLONG testTime=1000000;
static ULONGLONG WINAPI testTicks() {return testTime;}
#define GetForegroundWindow testForeground
#define GetTickCount64 testTicks
#define GetAsyncKeyState testKey
#include "../src/addon.cpp"
#include "battle.h"
#include "stub-runtime.h"
namespace {
ID3D11Device* gpu;
ComPtr<ID3D11Texture2D> chain[2];int made=0,events=0;
int layers=0,ended=0;bool begun=false;XrTime display=1000000000;
float lean=0,turnHead=0;
int shakes=0;
XrResult XRAPI_CALL needs(XrInstance,XrSystemId,XrGraphicsRequirementsD3D11KHR* out) {
    ComPtr<IDXGIDevice> dx;ComPtr<IDXGIAdapter> a;DXGI_ADAPTER_DESC d{};
    gpu->QueryInterface(IID_PPV_ARGS(&dx));dx->GetAdapter(&a);a->GetDesc(&d);
    out->adapterLuid=d.AdapterLuid;out->minFeatureLevel=D3D_FEATURE_LEVEL_11_0;return XR_SUCCESS;
}
}
#define FAKE(name,args,...) XRAPI_ATTR XrResult XRAPI_CALL name args {__VA_ARGS__;return XR_SUCCESS;}
extern "C" {
FAKE(xrCreateActionSet,(XrInstance,const XrActionSetCreateInfo*,XrActionSet*),return XR_ERROR_FEATURE_UNSUPPORTED)
FAKE(xrStringToPath,(XrInstance,const char*,XrPath* p),*p=1)
FAKE(xrCreateAction,(XrActionSet,const XrActionCreateInfo*,XrAction*),)
FAKE(xrSuggestInteractionProfileBindings,(XrInstance,const XrInteractionProfileSuggestedBinding*),)
FAKE(xrAttachSessionActionSets,(XrSession,const XrSessionActionSetsAttachInfo*),)
FAKE(xrCreateActionSpace,(XrSession,const XrActionSpaceCreateInfo*,XrSpace*),)
FAKE(xrSyncActions,(XrSession,const XrActionsSyncInfo*),)
FAKE(xrApplyHapticFeedback,(XrSession,const XrHapticActionInfo*,const XrHapticBaseHeader*),++shakes)
FAKE(xrGetActionStateBoolean,(XrSession,const XrActionStateGetInfo*,XrActionStateBoolean*),)
FAKE(xrGetActionStateVector2f,(XrSession,const XrActionStateGetInfo*,XrActionStateVector2f*),)
FAKE(xrGetActionStatePose,(XrSession,const XrActionStateGetInfo*,XrActionStatePose*),)
FAKE(xrGetActionStateFloat,(XrSession,const XrActionStateGetInfo*,XrActionStateFloat*),)
FAKE(xrLocateSpace,(XrSpace,XrSpace,XrTime,XrSpaceLocation* l),l->locationFlags=0)
FAKE(xrDestroyActionSet,(XrActionSet),)
FAKE(xrCreateInstance,(const XrInstanceCreateInfo*,XrInstance* o),*o=(XrInstance)1)
FAKE(xrGetSystem,(XrInstance,const XrSystemGetInfo*,XrSystemId* o),*o=1)
FAKE(xrGetInstanceProcAddr,(XrInstance,const char*,PFN_xrVoidFunction* f),*f=reinterpret_cast<PFN_xrVoidFunction>(needs))
FAKE(xrCreateSession,(XrInstance,const XrSessionCreateInfo*,XrSession* o),*o=(XrSession)2)
FAKE(xrCreateReferenceSpace,(XrSession,const XrReferenceSpaceCreateInfo*,XrSpace* o),*o=(XrSpace)3)
FAKE(xrEnumerateViewConfigurationViews,(XrInstance,XrSystemId,XrViewConfigurationType,uint32_t,uint32_t* n,XrViewConfigurationView* v),
    *n=2;for(int i=0;i<2;i++) {v[i].recommendedImageRectWidth=256;v[i].recommendedImageRectHeight=272;v[i].maxImageRectWidth=v[i].maxImageRectHeight=4096;})
FAKE(xrEnumerateSwapchainFormats,(XrSession,uint32_t cap,uint32_t* n,int64_t* f),*n=1;if(cap) *f=DXGI_FORMAT_R8G8B8A8_UNORM_SRGB)
FAKE(xrCreateSwapchain,(XrSession,const XrSwapchainCreateInfo* ci,XrSwapchain* o),
    D3D11_TEXTURE2D_DESC d{};d.Width=ci->width;d.Height=ci->height;d.MipLevels=d.ArraySize=d.SampleDesc.Count=1;
    d.Format=DXGI_FORMAT(ci->format);d.BindFlags=D3D11_BIND_RENDER_TARGET;
    check(gpu->CreateTexture2D(&d,nullptr,&chain[made]),"chain");*o=reinterpret_cast<XrSwapchain>(uintptr_t(10+made++)))
FAKE(xrEnumerateSwapchainImages,(XrSwapchain c,uint32_t cap,uint32_t* n,XrSwapchainImageBaseHeader* i),
    *n=1;if(cap) reinterpret_cast<XrSwapchainImageD3D11KHR*>(i)->texture=chain[int(reinterpret_cast<uintptr_t>(c))-10].Get())
FAKE(xrPollEvent,(XrInstance,XrEventDataBuffer* b),if(events>=2) return XR_EVENT_UNAVAILABLE;
    XrEventDataSessionStateChanged e{XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED};e.session=(XrSession)2;
    e.state=events++?XR_SESSION_STATE_FOCUSED:XR_SESSION_STATE_READY;memcpy(b,&e,sizeof e))
FAKE(xrBeginSession,(XrSession,const XrSessionBeginInfo*),)
FAKE(xrWaitFrame,(XrSession,const XrFrameWaitInfo*,XrFrameState* s),s->shouldRender=true;s->predictedDisplayTime=display;s->predictedDisplayPeriod=11111111)
FAKE(xrBeginFrame,(XrSession,const XrFrameBeginInfo*),assert(!begun);begun=true)
FAKE(xrLocateViews,(XrSession,const XrViewLocateInfo*,XrViewState* s,uint32_t,uint32_t* n,XrView* v),
    *n=2;s->viewStateFlags=XR_VIEW_STATE_ORIENTATION_VALID_BIT|XR_VIEW_STATE_POSITION_VALID_BIT;
    // Look down at the field. Lean and look around while playing.
    float p=-.16f,y=turnHead*.5f;XrQuaternionf q{std::sin(p)*std::cos(y),std::cos(p)*std::sin(y),-std::sin(p)*std::sin(y),std::cos(p)*std::cos(y)};
    V r=rotate(q,{1,0,0});
    for(int i=0;i<2;i++) {V e=V{lean,0,0}+r*(i?.032f:-.032f);v[i].pose={q,{e.x,e.y,e.z}};v[i].fov={-.80f,.80f,.66f,-.66f};})
FAKE(xrAcquireSwapchainImage,(XrSwapchain,const XrSwapchainImageAcquireInfo*,uint32_t* i),*i=0)
FAKE(xrWaitSwapchainImage,(XrSwapchain,const XrSwapchainImageWaitInfo*),)
FAKE(xrReleaseSwapchainImage,(XrSwapchain,const XrSwapchainImageReleaseInfo*),)
FAKE(xrEndFrame,(XrSession,const XrFrameEndInfo* e),assert(begun);begun=false;layers+=e->layerCount;++ended)
FAKE(xrEndSession,(XrSession),)
FAKE(xrDestroySwapchain,(XrSwapchain),)
FAKE(xrDestroySpace,(XrSpace),)
FAKE(xrDestroySession,(XrSession),)
FAKE(xrDestroyInstance,(XrInstance),)
}
struct TestDevice : stub::Device {
    uint64_t get_native() const override {return reinterpret_cast<uint64_t>(gpu);}
    reshade::api::device_api get_api() const override {return reshade::api::device_api::d3d11;}
};
struct TestRuntime : stub::Runtime {
    TestDevice dev;HWND window=nullptr;ID3D11ShaderResourceView* depth=nullptr;
    reshade::api::device* get_device() override {return &dev;}
    void* get_hwnd() const override {return window;}
    reshade::api::effect_texture_variable find_texture_variable(const char*,const char* name) const override {
        return {!strcmp(name,"DepthBufferTex") && depth?1ull:0ull};
    }
    void get_texture_binding(reshade::api::effect_texture_variable,reshade::api::resource_view* a,reshade::api::resource_view* b) const override {
        if(a) *a={reinterpret_cast<uint64_t>(depth)};
        if(b) *b={};
    }
};
// The battle script runs in its own process. Each line advances one callback
// and returns the camera which the next draw would use.
struct Script {
    HANDLE in=nullptr,out=nullptr;PROCESS_INFORMATION child{};
    Script(const wchar_t* name=L"battle.lua") {
        SECURITY_ATTRIBUTES sa{sizeof sa,nullptr,TRUE};HANDLE r1,w1,r2,w2;
        assert(CreatePipe(&r1,&w1,&sa,0) && CreatePipe(&r2,&w2,&sa,0));
        SetHandleInformation(w1,HANDLE_FLAG_INHERIT,0);SetHandleInformation(r2,HANDLE_FLAG_INHERIT,0);
        STARTUPINFOW s{};s.cb=sizeof s;s.dwFlags=STARTF_USESTDHANDLES;s.hStdInput=r1;s.hStdOutput=w2;s.hStdError=GetStdHandle(STD_ERROR_HANDLE);
        std::wstring line=std::wstring(L"lua.exe ..\\..\\tests\\")+name;wchar_t cmd[80];wcscpy(cmd,line.c_str());
        assert(CreateProcessW(fs::absolute(L"build\\lua.exe").c_str(),cmd,nullptr,nullptr,TRUE,CREATE_NO_WINDOW,nullptr,L"build\\test",&s,&child));
        CloseHandle(r1);CloseHandle(w2);in=w1;out=r2;
    }
    ~Script() {CloseHandle(in);WaitForSingleObject(child.hProcess,2000);CloseHandle(out);CloseHandle(child.hProcess);CloseHandle(child.hThread);}
    void say(const char* text) {DWORD got;WriteFile(in,text,DWORD(strlen(text)),&got,nullptr);}
    void tick(double time,V& p,V& f) {
        char s[160];int n=sprintf(s,"%.6f\n",time);DWORD got;WriteFile(in,s,n,&got,nullptr);
        std::string line;char c;
        while(ReadFile(out,&c,1,&got,nullptr) && got && c!='\n') line+=c;
        V t;assert(sscanf(line.c_str(),"%f %f %f %f %f %f",&p.x,&p.y,&p.z,&t.x,&t.y,&t.z)==6);
        f=(t-p).unit();
    }
};
int main(int argc,char**) try {
    setvbuf(stdout,nullptr,_IONBF,0);
    const bool save=argc>1;
    Bench b(480,270,256,272,false,true);gpu=b.d.Get();
    fs::create_directories("build/test/BattlefieldVR");
    app.link.folder=fs::absolute("build/test/BattlefieldVR");
    fs::remove(app.link.folder/"controllers.ini");
    fs::remove(app.link.folder/"settings.ini");
    fs::copy_file("mod/settings.ini",app.link.folder/"settings.ini");
    WritePrivateProfileStringW(L"VR",L"StereoMode",L"3",(app.link.folder/"settings.ini").wstring().c_str());
    WritePrivateProfileStringW(L"VR",L"MaxEyePercent",L"100",(app.link.folder/"settings.ini").wstring().c_str());
    auto first=std::make_unique<Script>();
    auto* script=first.get();
    TestRuntime rt;
    rt.window=CreateWindowW(L"STATIC",L"test",WS_POPUP,0,0,320,200,nullptr,nullptr,nullptr,nullptr);
    testWindow=rt.window;
    // A dynamic scene buffer in the game's layout, bound for the vertex stage.
    ComPtr<ID3D11Buffer> matrix;D3D11_BUFFER_DESC bd{};bd.ByteWidth=1056;bd.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
    b.d->CreateBuffer(&bd,nullptr,&matrix);
    double time=1;V p,f;unsigned seed=11;
    auto chance=[&](int percent) {seed=seed*1664525u+1013904223u;return int((seed>>16)%100)<percent;};
    int frames=0;
    auto frame=[&] {
        MSG msg;while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)) DispatchMessageW(&msg);
        ++frames;display+=11111111;time+=1./90;
        lean=.05f*std::sin(frames*.05f);turnHead=.25f*std::sin(frames*.03f);
        int calls=chance(9)?0:chance(9)?2:1;
        for(int i=0;i<calls;i++) script->tick(time+i*.002,p,f);
        if(f.dot(f)>.5f) {
            b.draw(p,f,frames*.06f);
            float m[264]{};auto a=b.axes(f);
            auto row=[&](int i,V v,float s,float o){m[4*i]=v.x*s;m[4*i+1]=v.y*s;m[4*i+2]=v.z*s;m[4*i+3]=-v.dot(p)*s+o;};
            row(10,a.right,1/b.tx,0);row(11,a.up,1/b.ty,0);row(12,f,b.za,b.zb);row(13,f,1,0);
            b.ctx->UpdateSubresource(matrix.Get(),0,nullptr,m,0,0);
            b.ctx->VSSetConstantBuffers(0,1,matrix.GetAddressOf());
            b.ctx->OMSetRenderTargets(1,b.rtv.GetAddressOf(),b.dsv.Get());
            if(sampleThread.load() && app.xr) app.sceneView.sample(b.ctx.Get(),gpu);
            b.ctx->OMSetRenderTargets(0,nullptr,nullptr);
        }
        capture(&rt,nullptr,{reinterpret_cast<uint64_t>(b.rtv.Get())},{});
        b.settle();testTime+=11;
    };
    rt.depth=b.zv.Get();
    for(int i=0;i<4;i++) script->tick(time,p,f);
    app.launch(&rt,Mode::VR);
    auto eyes=[&](const char* tag) {
        std::vector<BYTE> out[2];
        for(int i=0;i<2;i++) {
            b.ctx->CopyResource(b.eye.Get(),chain[i].Get());
            char name[80];sprintf(name,"build/app-%s-%c.ppm",tag,i?'R':'L');
            out[i]=b.pixels(save?name:nullptr);
        }
        return compare(out[0],out[1],b.EW).mean;
    };
    auto play=[&](int count,const char* tag) {
        int before=app.paired.updates,synced=app.paired.synced,first=frames;
        while(frames<first+count) {frame();if(app.mode==Mode::Idle) throw std::runtime_error("VR stopped. See session.log");}
        int updates=app.paired.updates-before,both=app.paired.synced-synced;
        printf("   %-26s %3d frames | display updates %3d | both eyes new %3d | full pairs %3d | eye difference %.1f\n",tag,count,updates,both,app.paired.pairs,eyes(tag));
        return both;
    };
    while(!app.xr || app.submits<6) {frame();if(app.mode==Mode::Idle || frames>600) throw std::runtime_error("VR did not start");}
    play(20,"warmup");
    assert(app.xr->renderer.sync.active);
    int both=play(240,"both-eyes");
    printf("   new head positions shown in %d of %d updates\n",app.paired.viewpoints,app.paired.synced);
    assert(app.paired.viewpoints>app.paired.synced*.85);
    assert(both>=236 && app.xr->renderer.sync.active && !app.xr->renderer.sync.failed);
    auto& s=app.xr->renderer.sync;
    printf("   depth check %d times | rebuilt %.4f against %.4f unshifted | unplaced %d\n",s.checks,s.rebuiltError,s.flatError,app.paired.unplaced);
    assert(s.checks>=3 && !s.bad);
    // Same session with the old alternation, as Ctrl+Alt+S selects it.
    app.resetPair();app.cfg.syncEyes=0;
    play(120,"alternating");
    assert(!app.xr->renderer.sync.active && app.paired.pairs>25 && app.paired.pairs<60);
    app.resetPair();app.cfg.syncEyes=1;
    play(30,"both-eyes-again");assert(app.xr->renderer.sync.active);
    // Losing the depth buffer mid-battle must leave stereo running.
    rt.depth=nullptr;play(60,"depth-lost");
    assert(!app.xr->renderer.sync.active && app.paired.pairs>0);
    rt.depth=b.zv.Get();play(30,"depth-back");assert(app.xr->renderer.sync.active);
    // A buffer from another pass (here empty) must be rejected by the picture.
    ComPtr<ID3D11Texture2D> empty;ComPtr<ID3D11ShaderResourceView> emptyView;
    {
        D3D11_TEXTURE2D_DESC d{};d.Width=480;d.Height=270;d.MipLevels=d.ArraySize=d.SampleDesc.Count=1;
        d.Format=DXGI_FORMAT_R32_FLOAT;d.BindFlags=D3D11_BIND_SHADER_RESOURCE;
        std::vector<float> z(480*270,.9999f);D3D11_SUBRESOURCE_DATA init{z.data(),480*4,0};
        gpu->CreateTexture2D(&d,&init,&empty);gpu->CreateShaderResourceView(empty.Get(),nullptr,&emptyView);
    }
    rt.depth=emptyView.Get();
    for(int i=0;i<300 && !app.xr->renderer.sync.failed;++i) frame();
    assert(app.xr->renderer.sync.failed && !app.xr->renderer.sync.active);
    play(60,"wrong-depth");assert(app.xr->renderer.sync.failed);
    // It must return without help once the right buffer is back.
    rt.depth=b.zv.Get();play(300,"recovered");
    assert(!app.xr->renderer.sync.failed && app.xr->renderer.sync.active);
    app.timing.current.seconds=1;
    app.stop("Test complete");
    assert(app.mode==Mode::Idle && layers>=700);
    {
        // K only toggles. Press it when the script still sees the interface,
        // and bring the interface back when the unit camera ends.
        App::FollowHud k;ULONGLONG t=100000;
        assert(!k.wants(false,1,t) && k.wants(true,1,t));k.pressed(true,t);
        assert(!k.wants(true,1,t+100) && !k.wants(true,0,t+900));      // Hidden: leave it alone
        assert(!k.wants(true,-1,t+900) && k.wants(true,1,t+900));      // Missed: once more
        k.pressed(true,t+900);assert(k.wants(false,0,t+1700));k.pressed(false,t+1700);
        assert(!k.wants(false,1,t+2600) && !k.hid && !k.wants(false,0,t+9000));
        k={};assert(!k.wants(true,0,t) && !k.wants(false,0,t));        // Already hidden by the player
        k.user=true;assert(!k.wants(true,1,t));
        puts("PASS  unit camera hides the interface with K, checks it and restores it");
    }
#include "unit.h"
    // The campaign map with its own script, lens and camera rules. The game's
    // coordinates may have another origin or a mirrored axis, so try those too.
    b.ty=halfTan(campaignFov);b.tx=b.ty*b.W/b.H;
    for(int kind=0;kind<4;++kind) {
        // 3: the first big draw of the frame holds something else.
        const V origin=kind==1?V{5,.8f,-7}:V{};const bool mirror=kind==2;
        Script map(L"campaign.lua host");SceneView::skipDraws=0;
        for(int i=0;i<4;i++) map.tick(time,p,f);
        ComPtr<ID3D11Buffer> other;b.d->CreateBuffer(&bd,nullptr,&other);
        int worst=0;
        auto turn=[&] {
            MSG msg;while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)) DispatchMessageW(&msg);
            ++frames;display+=11111111;time+=1./90;
            lean=.05f*std::sin(frames*.05f);turnHead=.25f*std::sin(frames*.03f);
            const int calls=chance(5)?0:chance(5)?2:1;
            for(int i=0;i<calls;i++) map.tick(time+i*.002,p,f);
            b.draw({p.x-300,p.y+16,p.z-186},f,frames*.06f);
            V at=p+origin,to=f;auto a=b.axes(f);
            if(mirror) {at.z=-at.z;to.z=-to.z;a.right.z=-a.right.z;a.up.z=-a.up.z;}
            float m[264]{};
            auto row=[&](int i,V v,float s,float o){m[4*i]=v.x*s;m[4*i+1]=v.y*s;m[4*i+2]=v.z*s;m[4*i+3]=-v.dot(at)*s+o;};
            row(10,a.right,1/b.tx,0);row(11,a.up,1/b.ty,0);row(12,to,b.za,b.zb);row(13,to,1,0);
            b.ctx->UpdateSubresource(matrix.Get(),0,nullptr,m,0,0);
            b.ctx->OMSetRenderTargets(1,b.rtv.GetAddressOf(),b.dsv.Get());
            if(sampleThread.load() && app.xr) {
                if(kind==3) {b.ctx->VSSetConstantBuffers(0,1,other.GetAddressOf());app.sceneView.sample(b.ctx.Get(),gpu);}
                b.ctx->VSSetConstantBuffers(0,1,matrix.GetAddressOf());app.sceneView.sample(b.ctx.Get(),gpu);
            }
            b.ctx->OMSetRenderTargets(0,nullptr,nullptr);
            capture(&rt,nullptr,{reinterpret_cast<uint64_t>(b.rtv.Get())},{});
            b.settle();testTime+=11;
            if(app.mode==Mode::Idle) throw std::runtime_error("Campaign VR stopped. See session.log");
        };
        made=events=0;
        app.launch(&rt,Mode::VR);
        for(int i=0;i<90 || (i<400 && !app.paired.pairs);++i) turn();
        assert(app.cfg.campaign && app.cfg.fov==campaignFov && app.cfg.scale==8 && app.cfg.stereo==3);
        assert(app.flipped==mirror && app.xr->renderer.sync.active);
        const int before=app.paired.synced;
        for(int i=0;i<200;i++) {turn();worst=std::max(worst,app.submits?0:1);}
        printf("   campaign %d | both eyes new %d of 200 | spacing %.3f | offsets %d | heights hidden %d | eye difference %.1f\n",kind,app.paired.synced-before,app.paired.spacing,app.paired.offsets,app.paired.hiddenHeights,eyes("campaign"));
        assert(app.paired.synced-before>=190 && (!app.paired.spacing || std::abs(app.paired.spacing-.512f)<.03f) && app.paired.offsets==(kind==1?1:0));
        assert(app.renderedHud()==1);
        // Forget how far the replies are off, as when they come too late to be
        // compared at first. It has to be noticed before the next jump.
        if(kind==1) {assert(app.paired.shift.dot(app.paired.shift)>20);app.paired.shift={};}
        {
            // A laser from the hand, well below and beside the eyes. The map
            // is flat at -16 here, with blocks on it. The next picture comes
            // from either eye, so half their distance is the best possible.
            auto& w=app.xr->wrist;
            // The picture sits a little higher in the headset by choice.
            const int lifted=app.cfg.hudLift;app.cfg.hudLift=0;
            const float floor=-16+origin.y;
            double now=0,before=0,worstNow=0;int found=0,tried=0,open=0;
            for(int i=0;i<140;i++) {
                turn();
                const Pose head=centre(app.xr->views);
                const float swing=.55f*std::sin(i*.045f);
                w.rayStart=head.pos+V{.24f,-.32f,-.18f};
                w.ray=V{swing,-.62f-.12f*std::cos(i*.07f),-1}.unit();
                Pointer flat;const Pointer at=app.pointAtMap(head,flat);
                const auto* pic=app.xr->renderer.depthFrame();
                if(i<20) continue;
                ++tried;
                if(!app.onGround || !pic || app.aim!=Aim::Scene) continue;
                ++found;
                if(std::abs(app.ground.height-floor)>.12f) continue; // On a block.
                ++open;
                if(mirror || kind==1) continue;
                const V eye=vec(app.xr->views[app.xr->renderer.sync.drawn].pose.position);
                auto world=[&](V d) {return battlefield(app.battleBase,app.rig.local(d),app.cfg.sign);};
                const V start=pic->camera.pos+world(w.rayStart-eye)*8.f,dir=world(w.ray);
                const V truth=start+dir*((floor-start.y)/dir.y);
                const Pointer old=pointAt(app.xr->renderer.frames[0],app.xr->views,app.cfg,app.rig.yaw,w.rayStart,w.ray,&app.xr->renderer);
                turn();
                auto a=b.axes(f);
                auto clicked=[&](Pointer q) {
                    const V d=f+a.right*((2*q.x-1)*b.tx)+a.up*((1-2*q.y)*b.ty);
                    V e=p+d*((floor-p.y)/d.y)-truth;return std::sqrt(e.dot(e));
                };
                now+=clicked(at);before+=clicked(old);worstNow=std::max(worstNow,double(clicked(at)));
            }
            printf("   laser on the map | found %d of %d, %d on open ground\n",found,tried,open);
            if(!kind || kind==3) printf("   clicks off by %.3f, worst %.3f | with a fixed range %.3f\n",now/open,worstNow,before/open);
            assert(found>=tried*9/10 && open>=tried/3);
            if(!kind || kind==3) assert(now/open<.42 && worstNow<1.1 && before/open>1.5);
            // Straight up there is no map, and nothing pretends that there is.
            w.ray={0,.5f,-.8f};Pointer flat;
            for(int i=0;i<6;i++) {turn();w.rayStart=centre(app.xr->views).pos;w.ray={0,.5f,-.8f};app.pointAtMap(centre(app.xr->views),flat);}
            assert(!app.onGround);
            app.cfg.hudLift=lifted;
        }
        {
            // A click on the card of an army takes both eyes there together.
            // Pictures that belong to the old place are never shown as new.
            map.say("card\n");
            const int clicks=app.mapClick.serial;
            app.noteClick(0,1,{.9f,.25f},Aim::Panel,1000);app.noteClick(1,1,{.9f,.25f},Aim::Panel,1100);
            app.noteClick(1,0,{.901f,.25f},Aim::Panel,1150);
            assert(app.mapClick.serial==clicks+1 && app.mapClick.slot==1);
            // A drag, a long press and the other button are not clicks.
            app.noteClick(0,1,{.2f,.2f},Aim::Scene,2000);app.noteClick(1,0,{.4f,.2f},Aim::Scene,2100);
            app.noteClick(0,1,{.2f,.2f},Aim::Scene,3000);app.noteClick(1,0,{.2f,.2f},Aim::Scene,4000);
            app.noteClick(0,2,{.2f,.2f},Aim::Scene,5000);app.noteClick(2,0,{.2f,.2f},Aim::Scene,5100);
            assert(app.mapClick.serial==clicks+1);
            const int updates=app.paired.synced,resyncs=app.paired.recoveries;
            for(int i=0;i<60;i++) turn();
            const float gone=std::hypot(p.x-520,p.z-430),up=app.mapHeight({});
            printf("   to an army | %.1f away at height %.1f | new pictures %d of 60 | resyncs %d\n",gone,up,app.paired.synced-updates,app.paired.recoveries-resyncs);
            assert(gone<45 && app.xr->renderer.sync.active && app.paired.synced-updates>=45);
            assert(!app.cfg.tactical && app.paired.recoveries==resyncs);
            V off=app.paired.shift-V{origin.x,0,origin.z};off.y=0;
            printf("   replies shifted by %.2f %.2f, learned %d times\n",app.paired.shift.x,app.paired.shift.z,app.paired.shifts);
            assert(off.dot(off)<.05f && app.paired.shifts==(kind==1?2:0));
        }
        // Fly. Height sets the speed, and the ground and the sky set limits.
        const float start=app.rig.offset.y;
        app.rig.offset.y=-50;for(int i=0;i<20;i++) turn();
        const float low=app.mapHeight({});assert(app.rig.offset.y>-20 && low>=4.1f && low<9);
        app.rig.offset.y=500;for(int i=0;i<20;i++) turn();
        assert(app.mapHeight({})<125);
        app.rig.offset.y=start;for(int i=0;i<40;i++) turn();
        assert(app.xr->renderer.sync.active);
        // A screen that covers the map appears flat, and stereo returns after it.
        map.say("flat\n");for(int i=0;i<40;i++) turn();
        assert(app.cfg.tactical && app.cfg.overview && app.flatScene);
        map.say("map\n");for(int i=0;i<120;i++) turn();
        assert(!app.cfg.tactical && !app.cfg.overview && app.xr->renderer.sync.active);
        app.stop("Campaign part complete");
    }
    {
        // Looking level from high up turns into the flattest view it can have.
        for(float h:{5.f,12.f,60.f,110.f}) for(float down:{-.6f,0.f,.3f,.9f}) {
            Basis look=level(V{.3f,-std::sin(down),std::cos(down)}.unit()),got=campaignLook(look,h);
            assert(got.forward.y<0 && std::abs(got.forward.dot(got.forward)-1)<1e-4f && got.forward.y>-.9993f);
            assert(std::abs(got.forward.x*look.forward.z-got.forward.z*look.forward.x)<1e-4f);
            const float range=h*std::sqrt(1-got.forward.y*got.forward.y)/-got.forward.y;
            assert(range<=std::max(50.f,3*h)*1.001f);
            if(down==.9f) assert(got.forward.dot(look.forward)>.99999f);
        }
        assert(campaignLook(level(V{0,-.99999f,.004f}.unit()),12).forward.y>-.9995f);
        HudRegions r;
        assert(r.parse(" HUD 1920 1080 2 5 0 0 192 108 6 960 540 96 54") && std::abs(r.boxes[3].x-.5f)<1e-5f && r.boxes[0].w>.09f && !r.boxes[1].valid());
        assert(r.group[0]==5 && r.group[3]==6 && !r.moved);
        assert(!r.parse(" HUD 1920 1080 2 0 0 0 192 108 1 960 540 9600 54") && !r.parse(" HUD 1920 1080 9 0 0 0 1 1") && r.parse(" HUD 1920 1080 0"));
        assert(!r.parse(" HUD 1920 1080 1 7 0 0 192 108"));
        // End turn in the corner, its tooltip beside it and a list that stays.
        assert(r.parse(" HUD 1000 1000 3 2 900 800 100 200 2 700 700 190 90 6 0 100 50 50"));
        HudLayout l=Controls::mapPlaces();l[2]={-200,-100,150};
        auto panels=r.arrange(l);
        const auto& p=panels[2];
        assert(r.moved && p.valid() && !panels[0].valid() && std::abs(p.x+p.w-.8f)<1e-5f && std::abs(p.y+p.h-.9f)<1e-5f && std::abs(p.w-.15f)<1e-5f && std::abs(p.h-.3f)<1e-5f);
        Pointer game;
        assert(r.find({.725f,.75f},game) && std::abs(game.x-.95f)<1e-4f && std::abs(game.y-.9f)<1e-4f);
        auto back=r.show(game);assert(std::abs(back.x-.725f)<1e-4f && std::abs(back.y-.75f)<1e-4f);
        // The tooltip keeps its place beside the button, at the same size.
        back=r.show({.88f,.78f});assert(std::abs(back.x-(.8f-.12f*1.5f))<1e-4f && std::abs(back.y-(.9f-.22f*1.5f))<1e-4f);
        assert(r.find({.02f,.12f},game) && std::abs(game.x-.02f)<1e-5f && !r.find({.95f,.9f},game));
        // Grab it, drag it, size it, and keep it apart from the battle panels.
        Controls c;c.locked=false;c.hud[2]={11,22,120};c.useMap(true);
        assert(c.hud[2].x==-70 && c.map);c.hud=l;
        for(auto& q:panels) {q.resizeStrip(125);q.fixed=false;}
        CardDrag drag;bool save=false;
        drag.update(c,panels,{.5f,.5f},false,true,save);
        const float u=panels[2].unit(),top=panels[2].bottom()-panels[2].strip*.5f,edge=panels[2].edge();
        assert(drag.update(c,panels,{edge-2*u,top},true,true,save) && drag.dragging);
        drag.update(c,panels,{edge-2*u-.1f,top-.05f},true,true,save);assert(c.hud[2].x==-300 && c.hud[2].y==-150);
        drag.update(c,panels,{},false,true,save);assert(save);save=false;
        drag.update(c,panels,{edge-4.5f*u,top},true,true,save);assert(c.hud[2].scale==155);
        // An earlier run of this test leaves its own places behind.
        fs::remove(app.link.folder/"map.ini");
        const auto file=(app.link.folder/"map.ini").wstring();
        assert(c.save(file));Controls d;d.load(file);
        assert(!d.map && d.hud[2].x==0 && d.away[2].x==-300 && d.away[2].scale==155 && d.away[1].x==70);
        c.useMap(false);assert(c.hud[2].x==11 && c.save(file));d.load(file);
        assert(d.hud[2].x==11 && d.hud[2].scale==120 && d.away[2].x==-300);
        d.useMap(true);assert(configure(d,Command::ResetCards) && d.hud[2].x==-70 && d.away[2].x==11);
        puts("PASS  campaign map in stereo with its own lens, limits, flat screens and unknown origin or axes");
    }
    // Each battle writes a new stamp. VR opens by itself only when asked to.
    auto stamp=[&](const char* text) {
        FILE* f=nullptr;fopen_s(&f,(app.link.folder/"battle.txt").string().c_str(),"w");fputs(text,f);fclose(f);
        for(int i=0;i<5;i++) {testTime+=510;if(app.battleReady()) return true;}
        return false;
    };
    app.stampKnown=false;
    const auto choices=(app.link.folder/"controllers.ini").wstring();
    assert(!stamp("0 1\n"));
    assert(!stamp("1 1\n"));
    Controls wish;wish.autoStart=true;assert(wish.save(choices));
    assert(stamp("2 1\n") && app.autoTries==2);
    app.autoTries=0;fs::remove(choices);
    puts("PASS  a new battle starts VR only when the option is on");
    puts("PASS  whole frame loop with the shipped script, both eyes on every draw, toggle, lost and wrong depth");
    return 0;
} catch(const std::exception& e) {puts(e.what());return 1;}
