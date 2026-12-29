// Linked only into render-test.exe. No runtime registration or actual headset.
#include "session.h"
#include <cassert>
using namespace bvr;
namespace {
ID3D11Device *gpu;
ComPtr<ID3D11Texture2D> buffers[2];
int chains=0, phase=0, events=0, ends=0, releases=0;
bool started=false, visible=true, positionValid=true,orientationValid=true;
bool badProfile=false,attached=false,button=false,tracked=true;
float trigger=0,leftPull=0;
XrVector3f leftPos{0,-.15f,-.5f},rightPos{.22f,-.14f,-.46f},leftRay{0,.08f,-.1f};
float gripMod=0,rightGrip=0;
bool bButton=false,aButton=false,yButton=false,leftClick=false,rightClick=false,menuButton=false;
XrVector3f handPosition{-.10f,.133f,-.1f};
XrVector2f sticks[2]{};
bool awake[2]={true,true};
int paths=0,actions=0,refused=0;
bool highResolution=false,earlyTicket=false,screenTest=false;
XrTime predicted=12345;
int held[2]={};
int indexOf(XrSwapchain chain) {
    auto i=int(reinterpret_cast<uintptr_t>(chain))-10;
    assert(i>=0&&i<2);
    return i;
}
XrResult XRAPI_CALL requirements(XrInstance, XrSystemId,XrGraphicsRequirementsD3D11KHR *out) {
    ComPtr<IDXGIDevice> dx;
    ComPtr<IDXGIAdapter> adapter;
    DXGI_ADAPTER_DESC desc{};
    check(gpu->QueryInterface(IID_PPV_ARGS(&dx)),"test device");
    check(dx->GetAdapter(&adapter),"test adapter");
    check(adapter->GetDesc(&desc),"test descriptor");
    out->adapterLuid=desc.AdapterLuid;
    out->minFeatureLevel=D3D_FEATURE_LEVEL_11_0;
    return XR_SUCCESS;
}
}
#define FAKE_XR XRAPI_ATTR XrResult XRAPI_CALL
FAKE_XR xrCreateActionSet(XrInstance,const XrActionSetCreateInfo*,XrActionSet* out) {
    *out=(XrActionSet)4;actions=paths=0;return XR_SUCCESS;
}
FAKE_XR xrStringToPath(XrInstance,const char* value,XrPath* out) {
    const char* expected[]={"/interaction_profiles/oculus/touch_controller","/user/hand/left/input/x/click",
        "/user/hand/left/input/grip/pose","/user/hand/right/input/aim/pose","/user/hand/right/input/trigger/value",
        "/user/hand/left/input/thumbstick","/user/hand/right/input/thumbstick",
        "/user/hand/left/input/squeeze/value","/user/hand/left/input/trigger/value",
        "/user/hand/left/input/y/click","/user/hand/left/input/thumbstick/click","/user/hand/right/input/squeeze/value",
        "/user/hand/right/input/grip/pose","/user/hand/left/input/aim/pose",
        "/user/hand/right/input/a/click","/user/hand/right/input/thumbstick/click","/user/hand/right/input/b/click","/user/hand/left/input/menu/click",
        "/user/hand/left/output/haptic","/user/hand/right/output/haptic"};
    assert(paths<20 && !strcmp(value,expected[paths]));*out=++paths;return XR_SUCCESS;
}
FAKE_XR xrCreateAction(XrActionSet set,const XrActionCreateInfo* ci,XrAction* out) {
    assert(set==(XrActionSet)4 && ci->countSubactionPaths==0);
    *out=reinterpret_cast<XrAction>(uintptr_t(++actions));return XR_SUCCESS;
}
FAKE_XR xrSuggestInteractionProfileBindings(XrInstance,const XrInteractionProfileSuggestedBinding* profile) {
    assert(profile->interactionProfile==1 && profile->countSuggestedBindings==19 && !attached);
    for(int i=0;i<19;i++) assert(profile->suggestedBindings[i].binding==i+2);
    return badProfile?XR_ERROR_PATH_UNSUPPORTED:XR_SUCCESS;
}
FAKE_XR xrAttachSessionActionSets(XrSession,const XrSessionActionSetsAttachInfo* info) {
    assert(!attached && info->countActionSets==1 && actions==19);attached=true;return XR_SUCCESS;
}
FAKE_XR xrCreateActionSpace(XrSession,const XrActionSpaceCreateInfo* ci,XrSpace* out) {
    assert(attached && ci->poseInActionSpace.orientation.w==1);
    *out=(ci->action==(XrAction)2)?(XrSpace)5:ci->action==(XrAction)12?(XrSpace)7:ci->action==(XrAction)13?(XrSpace)8:(XrSpace)6;return XR_SUCCESS;
}
FAKE_XR xrSyncActions(XrSession,const XrActionsSyncInfo* info) {
    assert(attached && info->countActiveActionSets==1 && phase==2);return XR_SUCCESS;
}
FAKE_XR xrGetActionStateBoolean(XrSession,const XrActionStateGetInfo* info,XrActionStateBoolean* b) {
    auto i=uintptr_t(info->action);assert(i==1||i==9||i==10||i==14||i==15||i==16||i==17);
    b->isActive=true;b->currentState=i==1?button:i==9?yButton:i==10?leftClick:i==14?aButton:i==15?rightClick:i==17?menuButton:bButton;return XR_SUCCESS;
}
FAKE_XR xrGetActionStateVector2f(XrSession,const XrActionStateGetInfo* info,XrActionStateVector2f* v) {
    int i=int(uintptr_t(info->action))-5;assert(i==0||i==1);
    v->isActive=awake[i];v->currentState=sticks[i];return XR_SUCCESS;
}
FAKE_XR xrGetActionStatePose(XrSession,const XrActionStateGetInfo* info,XrActionStatePose* p) {
    assert(info->action==(XrAction)2 || info->action==(XrAction)3 || info->action==(XrAction)12 || info->action==(XrAction)13);
    p->isActive=true;return XR_SUCCESS;
}
FAKE_XR xrGetActionStateFloat(XrSession,const XrActionStateGetInfo* info,XrActionStateFloat* f) {
    auto i=uintptr_t(info->action);assert(i==4||i==7||i==8||i==11);
    f->isActive=true;f->currentState=i==4?trigger:i==7?gripMod:i==11?rightGrip:leftPull;return XR_SUCCESS;
}
FAKE_XR xrLocateSpace(XrSpace space,XrSpace base,XrTime time,XrSpaceLocation* loc) {
    assert(base==(XrSpace)3 && time==predicted);
    loc->locationFlags=tracked?XR_SPACE_LOCATION_POSITION_VALID_BIT|XR_SPACE_LOCATION_ORIENTATION_VALID_BIT:0;
    loc->pose.orientation.w=1;
    loc->pose.position=space==(XrSpace)5?leftPos:space==(XrSpace)7?rightPos:space==(XrSpace)8?leftRay:handPosition;
    return XR_SUCCESS;
}
FAKE_XR xrDestroyActionSet(XrActionSet) {attached=false;return XR_SUCCESS;}
FAKE_XR xrCreateInstance(const XrInstanceCreateInfo* ci,XrInstance* out) {
    assert(ci->enabledExtensionCount==1 && !strcmp(ci->enabledExtensionNames[0],XR_KHR_D3D11_ENABLE_EXTENSION_NAME));
    *out=(XrInstance)1;
    return XR_SUCCESS;
}
FAKE_XR xrGetSystem(XrInstance,const XrSystemGetInfo* gi,XrSystemId* out) {
    assert(gi->formFactor==XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY);
    *out=1;return XR_SUCCESS;
}
FAKE_XR xrGetInstanceProcAddr(XrInstance,const char* name,PFN_xrVoidFunction* fn) {
    assert(!strcmp(name,"xrGetD3D11GraphicsRequirementsKHR"));
    *fn=reinterpret_cast<PFN_xrVoidFunction>(requirements);return XR_SUCCESS;
}
FAKE_XR xrCreateSession(XrInstance,const XrSessionCreateInfo* ci,XrSession* out) {
    assert(static_cast<const XrGraphicsBindingD3D11KHR*>(ci->next)->device==gpu);
    *out=(XrSession)2;return XR_SUCCESS;
}
FAKE_XR xrCreateReferenceSpace(XrSession,const XrReferenceSpaceCreateInfo* ci,XrSpace* out) {
    assert(ci->referenceSpaceType==XR_REFERENCE_SPACE_TYPE_LOCAL && ci->poseInReferenceSpace.orientation.w==1);
    *out=(XrSpace)3;return XR_SUCCESS;
}
FAKE_XR xrEnumerateViewConfigurationViews(XrInstance,XrSystemId,XrViewConfigurationType type,uint32_t cap,
                                           uint32_t* count,XrViewConfigurationView* v) {
    assert(cap==2 && type==Session::stereo);
    *count=2;
    for(int i=0;i<2;++i) {
        assert(v[i].type==XR_TYPE_VIEW_CONFIGURATION_VIEW);
        v[i].recommendedImageRectWidth=highResolution?3072:64;
        v[i].recommendedImageRectHeight=highResolution?3264:64;
        v[i].maxImageRectWidth=v[i].maxImageRectHeight=highResolution?5000:4096;
    }
    return XR_SUCCESS;
}
FAKE_XR xrEnumerateSwapchainFormats(XrSession,uint32_t cap,uint32_t* count,int64_t* formats) {
    *count=1;
    if(cap) formats[0]=DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
    return XR_SUCCESS;
}
FAKE_XR xrCreateSwapchain(XrSession,const XrSwapchainCreateInfo* ci,XrSwapchain* out) {
    if(badProfile && (ci->usageFlags & XR_SWAPCHAIN_USAGE_TRANSFER_SRC_BIT)) return XR_ERROR_FEATURE_UNSUPPORTED;
    if((ci->width==96 || ci->width==80) && chains==1) {++refused;return XR_ERROR_OUT_OF_MEMORY;}
    assert(chains<2 && ci->arraySize==1);
    if(highResolution) assert(ci->width==4608 && ci->height==4896);
    else assert((ci->width==64 || ci->width==80 || ci->width==96) && ci->height==ci->width);
    D3D11_TEXTURE2D_DESC d{};
    d.Width=ci->width;d.Height=ci->height;d.MipLevels=d.ArraySize=d.SampleDesc.Count=1;
    d.Format=DXGI_FORMAT(ci->format);
    d.BindFlags=D3D11_BIND_RENDER_TARGET;
    check(gpu->CreateTexture2D(&d,nullptr,&buffers[chains]),"mock swapchain");
    *out=reinterpret_cast<XrSwapchain>(uintptr_t(10+chains++));
    return XR_SUCCESS;
}
FAKE_XR xrEnumerateSwapchainImages(XrSwapchain chain,uint32_t cap,uint32_t* count,XrSwapchainImageBaseHeader* images) {
    *count=1;
    if(cap) {
        assert(images->type==XR_TYPE_SWAPCHAIN_IMAGE_D3D11_KHR);
        reinterpret_cast<XrSwapchainImageD3D11KHR*>(images)->texture=buffers[indexOf(chain)].Get();
    }
    return XR_SUCCESS;
}
FAKE_XR xrPollEvent(XrInstance,XrEventDataBuffer* buffer) {
    if(events>=2)return XR_EVENT_UNAVAILABLE;
    XrEventDataSessionStateChanged e{XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED};
    e.session=(XrSession)2;
    e.state=events++?XR_SESSION_STATE_FOCUSED:XR_SESSION_STATE_READY;
    memcpy(buffer,&e,sizeof(e));return XR_SUCCESS;
}
FAKE_XR xrBeginSession(XrSession,const XrSessionBeginInfo* bi) {
    assert(!started && bi->primaryViewConfigurationType==Session::stereo);
    started=true;return XR_SUCCESS;
}
FAKE_XR xrWaitFrame(XrSession,const XrFrameWaitInfo*,XrFrameState* state) {
    if(earlyTicket) {
        assert(started && phase==2);
        state->shouldRender=true;state->predictedDisplayTime=predicted+12500000;
        return XR_SUCCESS;
    }
    assert(started&&phase==0);phase=1;
    state->shouldRender=visible;state->predictedDisplayTime=predicted;
    return XR_SUCCESS;
}
FAKE_XR xrBeginFrame(XrSession,const XrFrameBeginInfo*) {
    assert(phase==1);phase=2;return XR_SUCCESS;
}
FAKE_XR xrLocateViews(XrSession,const XrViewLocateInfo* li,XrViewState* state,uint32_t cap,uint32_t* count,XrView* v) {
    assert(phase==2 && li->displayTime==predicted && visible && cap==2 && li->space==(XrSpace)3);
    *count=2;
    state->viewStateFlags=(orientationValid?XR_VIEW_STATE_ORIENTATION_VALID_BIT:0)|(positionValid?XR_VIEW_STATE_POSITION_VALID_BIT:0);
    for(int i=0;i<2;++i) {
        v[i].pose={{0,0,0,1},{i?.032f:-.032f,0,0}};
        if(!positionValid) v[i].pose.position={400,500,600};
        v[i].fov={-.78539816f,.78539816f,.78539816f,-.78539816f};
    }
    return XR_SUCCESS;
}
FAKE_XR xrAcquireSwapchainImage(XrSwapchain c,const XrSwapchainImageAcquireInfo*,uint32_t* index) {
    int& h=held[indexOf(c)];assert(phase==2&&h==0);h=1;*index=0;return XR_SUCCESS;
}
FAKE_XR xrWaitSwapchainImage(XrSwapchain c,const XrSwapchainImageWaitInfo*) {
    int& h=held[indexOf(c)];assert(h==1);h=2;return XR_SUCCESS;
}
FAKE_XR xrReleaseSwapchainImage(XrSwapchain c,const XrSwapchainImageReleaseInfo*) {
    int& h=held[indexOf(c)];assert(h==2);h=0;++releases;return XR_SUCCESS;
}
FAKE_XR xrEndFrame(XrSession,const XrFrameEndInfo* ei) {
    assert(phase==2 && ei->displayTime==predicted && !held[0] && !held[1]);
    if(screenTest) {
        assert(ei->layerCount==1 && releases==1 && chains==1);
        auto quad=reinterpret_cast<const XrCompositionLayerQuad*>(ei->layers[0]);
        assert(quad->type==XR_TYPE_COMPOSITION_LAYER_QUAD && quad->eyeVisibility==XR_EYE_VISIBILITY_BOTH);
        assert(quad->subImage.imageRect.extent.width==64 && quad->space==(XrSpace)3);
        assert(quad->pose.position.z<0 && quad->size.width>0);
        phase=releases=0;return XR_SUCCESS;
    }
    assert(ei->layerCount==(ends>=3 && ends<=7 ? 1:0));
    if(ei->layerCount) {
        auto layer=reinterpret_cast<const XrCompositionLayerProjection*>(ei->layers[0]);
        assert(layer->type==XR_TYPE_COMPOSITION_LAYER_PROJECTION && layer->viewCount==2 && releases==2);
        for(int i=0;i<2;++i) {
            auto& view=layer->views[i];
            int expected=ends==4?64:ends==5?38:48;
            assert(indexOf(view.subImage.swapchain)==i && view.subImage.imageRect.extent.width==expected);
            assert(view.subImage.imageRect.extent.height==expected);
            assert(view.pose.position.x==(i?.032f:-.032f));
        }
    }
    phase=releases=0;++ends;return XR_SUCCESS;
}
FAKE_XR xrEndSession(XrSession) {return XR_SUCCESS;}
FAKE_XR xrDestroySwapchain(XrSwapchain c) {buffers[indexOf(c)].Reset();--chains;return XR_SUCCESS;}
FAKE_XR xrDestroySpace(XrSpace) {return XR_SUCCESS;}
FAKE_XR xrDestroySession(XrSession) {assert(!chains);return XR_SUCCESS;}
FAKE_XR xrDestroyInstance(XrInstance) {return XR_SUCCESS;}

void testSession(ID3D11Device* device,const Frame* frames) {
    gpu=device;
    XrViewConfigurationView desc{XR_TYPE_VIEW_CONFIGURATION_VIEW};
    desc.recommendedImageRectWidth=3072;desc.recommendedImageRectHeight=3264;
    desc.maxImageRectHeight=desc.maxImageRectWidth=5000;
    assert(Eye::limit(desc,125)==125 && Eye::limit(desc,150)==150);
    desc.maxImageRectHeight=4096;
    assert(Eye::limit(desc,150)==125);
    desc.maxImageRectHeight=3264;
    assert(Eye::limit(desc,125)==100);
    {
        badProfile=true;
        Session s;
        s.init(device,150);
        assert(refused==2 && chains==2 && !s.wrist.ready && s.eyes[0].capacity==100 && s.eyes[1].w==64);
        assert(!s.eyes[0].canCopy && !s.eyes[1].canCopy);
        badProfile=false;
    }
    assert(!chains && !attached);
    puts("PASS  runtime eye cap, second swapchain failure recovery and unavailable controller profile");
    {
        Session s;
        s.init(device);
        assert(s.poll() && s.focused);
        Settings cfg;cfg.stereo=2;cfg.eyePercent=75;
        visible=false;assert(!s.begin());s.end(false,cfg);
        visible=true;positionValid=false;assert(!s.begin());s.end(false,cfg);
        positionValid=true;
        s.renderer.frames[0]=frames[0];
        assert(s.begin());
        auto& wrist=s.wrist;
        auto poll=[&] {return wrist.poll(s.session,s.space,predicted,{},s.focused);};
        assert(wrist.ready && poll()==Command::None && wrist.sticksReady);
        sticks[0]={.1f,1};sticks[1]={-1,.625f};
        poll();
        assert(wrist.travel.x==0 && wrist.travel.y==1 && wrist.rotateStick.x==-1 && wrist.rotateStick.y==.5f);
        gripMod=.8f;poll();assert(!wrist.travel.y && wrist.rotateStick.y==1 && wrist.rotateStick.x==0);
        gripMod=.5f;poll();assert(wrist.modifier);
        gripMod=0;poll();assert(!wrist.modifier && wrist.travel.y==1);
        awake[0]=false;poll();assert(!wrist.travel.y && wrist.rotateStick.y==.5f);
        awake[0]=true;poll();assert(!wrist.travel.y && wrist.rotateStick.y==.5f);
        sticks[0]={};poll();sticks[0].y=1;awake[1]=false;poll();assert(wrist.travel.y==1 && !wrist.rotateStick.y);
        awake[1]=true;poll();assert(wrist.travel.y==1 && !wrist.rotateStick.y);
        puts("PASS  independent stick rearming with one controller inactive");
        gripMod=.86f;leftClick=true;
        assert(poll()==Command::ToggleVR && poll()==Command::None);
        gripMod=0;leftClick=false;poll();
        puts("PASS  left grip plus stick click toggles VR once");
        leftClick=true;assert(poll()==Command::None && poll()==Command::None && wrist.travel.y==1);
        assert(wrist.travelSpeed()==2.5f);
        leftClick=false;poll();assert(wrist.travelSpeed()==1.f && wrist.travel.y==1);
        puts("PASS  left stick hold boosts travel 2.5x without interrupting movement or changing cursor");
        aButton=true;assert(poll()==Command::None && wrist.order && wrist.aDown);
        rightGrip=1;poll();aButton=false;poll();assert(wrist.order && !wrist.aDown);
        predicted+=900000000;rightGrip=.31f;poll();assert(wrist.order);
        rightGrip=.17f;poll();assert(!wrist.order);
        rightGrip=.9f;poll();assert(wrist.order);
        predicted+=900000000;poll();assert(wrist.order);
        rightClick=true;poll();assert(wrist.order && !wrist.mapTap && !wrist.hudHold);
        rightGrip=0;rightClick=false;poll();assert(!wrist.order);
        bButton=true;poll();assert(wrist.select && !wrist.hudHold);
        trigger=.8f;poll();bButton=false;poll();assert(wrist.select);
        trigger=0;poll();assert(!wrist.select);
        puts("PASS  immediate grip orders, long drags and overlapping A/grip and B/trigger holds");
        rightClick=true;poll();assert(!wrist.hudHold);predicted+=100000000;poll();
        assert(wrist.hudHold && !wrist.cinemaTap && !wrist.rotateStick.y);
        poll();assert(wrist.hudHold && !wrist.mapTap);
        rightClick=false;poll();assert(!wrist.hudHold);
        // Both sticks, in either order, belong to Virtual Desktop: no unit
        // camera, no HUD flash and no boost.
        for(bool leftFirst:{true,false}) {
            (leftFirst?leftClick:rightClick)=true;assert(poll()==Command::None && !wrist.followTap && !wrist.hudHold);
            predicted+=40000000;leftClick=rightClick=true;
            assert(poll()==Command::None && !wrist.followTap && !wrist.hudHold && wrist.travelSpeed()==1.f && !wrist.travel.y);
            predicted+=300000000;assert(poll()==Command::None && !wrist.followTap && !wrist.hudHold);
            rightClick=false;poll();rightClick=true;poll();assert(!wrist.followTap && !wrist.hudHold);
            leftClick=rightClick=false;poll();
        }
        gripMod=1;leftClick=false;rightClick=true;poll();leftClick=true;poll();assert(!wrist.followTap);
        leftClick=rightClick=false;gripMod=0;poll();
        puts("PASS  both sticks pressed together do nothing here");
        // Menu alone is the Space bar, with the left grip the unit camera.
        menuButton=true;poll();assert(wrist.menuTap && wrist.menuHeld && !wrist.followTap);
        predicted+=100000000;poll();assert(!wrist.menuTap && wrist.menuHeld);
        menuButton=false;poll();assert(wrist.menuHeld && wrist.menuStays);
        predicted+=5000000000;poll();assert(wrist.menuHeld);
        menuButton=true;poll();assert(!wrist.menuHeld && !wrist.menuTap);
        menuButton=false;poll();assert(!wrist.menuHeld);
        menuButton=true;poll();predicted+=900000000;poll();assert(wrist.menuHeld);
        menuButton=false;poll();assert(!wrist.menuHeld);
        gripMod=1;poll();menuButton=true;poll();assert(wrist.followTap && !wrist.menuHeld && !wrist.menuTap);
        poll();assert(!wrist.followTap);gripMod=0;poll();assert(!wrist.menuHeld);
        menuButton=false;poll();assert(!wrist.followTap && !wrist.menuHeld);
        puts("PASS  Menu taps or holds the Space bar, left grip + Menu gives one unit camera tap");
        // With one unit under control the same chords mean nothing else, so a
        // guard and a sprint together cannot end VR.
        wrist.fighting=true;
        gripMod=1;poll();leftClick=true;assert(poll()==Command::None);leftClick=false;poll();
        rightClick=true;poll();assert(!wrist.mapTap);predicted+=300000000;poll();assert(!wrist.hudHold);rightClick=false;poll();
        gripMod=0;menuButton=true;poll();assert(wrist.menuTap && !wrist.menuHeld && !wrist.followTap);menuButton=false;poll();
        gripMod=1;poll();menuButton=true;poll();assert(wrist.followTap);menuButton=false;poll();
        yButton=true;poll();assert(wrist.open && !wrist.cinemaTap);yButton=false;poll();yButton=true;poll();assert(!wrist.open);
        yButton=false;gripMod=0;poll();
        wrist.fighting=false;poll();
        puts("PASS  unit control keeps the grip chords of the battle away");
        gripMod=1;rightClick=true;poll();assert(wrist.mapTap && !wrist.hudHold && !wrist.order);
        gripMod=0;poll();assert(!wrist.mapTap && !wrist.hudHold);
        rightClick=false;poll();gripMod=1;rightClick=true;poll();assert(wrist.mapTap && !wrist.order);
        rightClick=false;gripMod=0;poll();
        button=true;poll();assert(wrist.xDown && !wrist.open && !wrist.cinemaTap);
        trigger=.85f;poll();assert(wrist.select && wrist.xDown && wrist.aimValid);
        button=false;trigger=0;poll();assert(!wrist.xDown);
        gripMod=1;yButton=true;poll();assert(wrist.cinemaTap && !wrist.open);
        gripMod=0;poll();assert(!wrist.cinemaTap && !wrist.open);
        yButton=false;poll();
        Controls remap;remap.modifier=Controls::None;
        gripMod=1;yButton=true;wrist.poll(s.session,s.space,predicted,{},true,remap);
        assert(!wrist.modifier && wrist.cinemaTap && !wrist.open);
        yButton=false;gripMod=0;poll();
        puts("PASS  X targets with Ctrl, grip + Y fires once with either stick layout, grip release does not open menu");
        puts("PASS  HUD hold, repeated left grip + right stick Tab, no stray HUD");
        puts("PASS  default grip modifier, hysteresis and pointer toggle edge");
        yButton=true;trigger=1;
        assert(poll()==Command::None && wrist.open && wrist.visible && !wrist.travel.y);
        assert(wrist.panel.hover==Command::Overview);
        trigger=0;poll();trigger=.9f;
        assert(poll()==Command::Overview && poll()==Command::None);
        tracked=false;yButton=false;trigger=0;
        assert(poll()==Command::None && !wrist.visible);
        tracked=true;trigger=.8f;
        assert(poll()==Command::None && wrist.visible);
        handPosition={-.206f,.080f,-.1f};
        trigger=0;poll();trigger=.8f;
        assert(poll()==Command::ControllerTab && wrist.panel.controls);
        handPosition={-.10f,.133f,-.1f};
        trigger=0;poll();trigger=.8f;
        assert(poll()==Command::Cursor);
        puts("PASS  controller icon opens separate stick and cursor options");
        handPosition={-.206f,.027f,-.1f};
        trigger=0;poll();trigger=.8f;
        assert(poll()==Command::LaserTab && wrist.panel.laser && !wrist.panel.controls);
        handPosition={-.10f,.133f,-.1f};
        trigger=0;poll();trigger=.8f;assert(poll()==Command::Colour);
        puts("PASS  third tab opens laser and model settings with right trigger");
        handPosition={-.206f,-.026f,-.1f};trigger=0;poll();trigger=.9f;
        assert(poll()==Command::GuideTab && wrist.panel.guide && wrist.panel.tab()==3);
        handPosition={-.10f,.133f,-.1f};trigger=0;poll();trigger=.9f;
        assert(poll()==Command::None && wrist.panel.guide);
        handPosition={-.206f,.027f,-.1f};trigger=0;poll();trigger=.9f;
        assert(poll()==Command::LaserTab && !wrist.panel.guide);
        handPosition={-.206f,-.079f,-.1f};trigger=0;poll();trigger=.9f;
        assert(poll()==Command::OptionsTab && wrist.panel.options && wrist.panel.tab()==4 && !wrist.panel.laser);
        handPosition={-.10f,.133f,-.1f};trigger=0;poll();trigger=.9f;
        assert(poll()==Command::FadeBar && poll()==Command::None);
        handPosition={-.206f,-.132f,-.1f};trigger=0;poll();trigger=.9f;
        assert(poll()==Command::DebugTab && wrist.panel.debug && wrist.panel.tab()==5 && !wrist.panel.laser);
        handPosition={-.10f,.133f,-.1f};trigger=0;poll();trigger=.9f;
        assert(poll()==Command::DebugItem && wrist.item>=0 && shortcuts[wrist.item].run);
        assert(poll()==Command::None && wrist.item<0);
        handPosition={-.206f,.027f,-.1f};trigger=0;poll();trigger=.9f;
        assert(poll()==Command::LaserTab && !wrist.panel.debug);
        puts("PASS  debug tab lists every shortcut and taps one per pull");
        puts("PASS  illustrated guide tab is read-only and other tabs remain reachable");
        rightClick=true;poll();assert(!wrist.cinemaTap);rightClick=false;
        handPosition={-.10f,.027f,-.1f};trigger=0;poll();trigger=.9f;
        assert(poll()==Command::PitchDown && poll()==Command::None);
        predicted+=450000000;assert(poll()==Command::PitchDown);
        predicted+=55000000;assert(poll()==Command::PitchDown);
        handPosition.x=-.018f;predicted+=55000000;assert(poll()==Command::None);
        trigger=0;poll();trigger=.9f;assert(poll()==Command::Pitch);
        puts("PASS  fine angle left and right halves, held repeat and hover cancellation");
        yButton=true;poll();assert(!wrist.open && !wrist.travel.y);
        sticks[0]=sticks[1]={};poll();assert(wrist.sticksReady);
        yButton=false;trigger=0;poll();
        SpellMap magic;
        assert(magic.parse(" S 2000 1500 1600 1100 300 1 1600 1000 30 K 5"));
        Controls controls;controls.touch=false;
        SpellMap portrait;
        assert(portrait.parse(" L 2000 1500 400 1100 300 1 400 1000 30 K 6"));
        auto glance=[&](V look) {return wrist.poll(s.session,s.space,predicted,{},true,controls,look,magic,{},portrait);};
        glance({0,0,-1});predicted+=260000000;glance({0,0,-1});
        assert(!wrist.magic);
        controls.touch=true;
        handPosition={0,.08f,-.1f};
        // A hand in view does not open anything. Its ring does.
        const V ring=(Wrist::portalAt({{0,0,0,1},{leftPos.x,leftPos.y,leftPos.z}})).unit();
        for(int n=0;n<5;n++) {predicted+=100000000;glance({0,0,-1});}
        assert(!wrist.magic && wrist.portals[0].fade==1 && wrist.portals[0].filled && !wrist.portals[0].gaze);
        glance(ring);assert(!wrist.magic);
        predicted+=120000000;glance(ring);assert(!wrist.magic && wrist.portals[0].gaze>.4f);
        predicted+=140000000;glance(ring);
        assert(wrist.magic && wrist.portals[0].fade<1);
        glance({0,0,-1});
        assert(wrist.magic && wrist.visible && wrist.abilities && !wrist.beamLeft && wrist.spell.x==.2f && wrist.sticksReady);
        assert(wrist.tip.x==.2f && wrist.tip.button==1);
        trigger=.65f;glance({0,0,-1});assert(wrist.cast==1);
        glance({0,0,-1});assert(!wrist.cast);
        trigger=0;glance({0,0,-1});bButton=true;glance({0,0,-1});assert(wrist.cast==1);
        bButton=false;
        V abilityGaze=V{0,.08f,-.5f}.unit();
        for(int n=0;n<10;++n) {predicted+=100000000;glance(abilityGaze);assert(!wrist.cast);}
        predicted+=100000000;glance(abilityGaze);assert(wrist.cast==1);
        predicted+=100000000;glance(abilityGaze);assert(!wrist.cast);
        puts("PASS  left wrist one-second head selection and hold guard");
        {
            // The laser points elsewhere. The gaze alone finds the tooltip.
            auto away=handPosition;handPosition={.6f,.5f,-.1f};
            predicted+=20000000;glance(abilityGaze);
            assert(wrist.magic && wrist.spell.x<0 && wrist.tip.x==.2f);
            handPosition=away;predicted+=20000000;glance({0,0,-1});
            puts("PASS  wrist tooltip follows the laser, or the gaze when the laser is away");
        }
        glance({1,0,0});assert(!wrist.magic);
        rightPos={0,-.15f,-.5f};leftPos={-.4f,-.45f,-.45f};
        glance(ring);predicted+=260000000;glance(ring);
        assert(wrist.magic && !wrist.abilities && wrist.beamLeft && wrist.spell.x==.8f);
        trigger=.8f;glance({0,0,-1});assert(!wrist.cast);
        trigger=0;glance({0,0,-1});leftPull=.3f;glance({0,0,-1});assert(!wrist.cast);
        leftPull=.65f;glance({0,0,-1});assert(wrist.cast==1 && !wrist.select);
        glance({0,0,-1});assert(!wrist.cast);
        leftPull=0;controls.dwell=true;
        puts("PASS  portrait accepts right trigger and B, magic switches to left ray and left trigger once");
        V gaze=V{0,.08f,-.5f}.unit();
        controls.dwell=false;
        for(int n=0;n<22;++n) {predicted+=100000000;glance(gaze);assert(!wrist.cast && !wrist.dwell.slot);}
        controls.dwell=true;
        for(int n=0;n<6;n++) {predicted+=100000000;glance(gaze);assert(!wrist.cast);}
        auto progress=wrist.dwell.progress;
        predicted+=40000000;glance(V{.033f,.08f,-.5f}.unit());
        assert(wrist.dwell.miss && wrist.dwell.progress==progress);
        predicted+=40000000;glance(gaze);
        assert(!wrist.dwell.miss && wrist.dwell.progress==progress);
        predicted+=40000000;glance(V{.028f,.08f,-.5f}.unit());
        assert(wrist.dwell.progress>progress);
        magic.token++;predicted+=40000000;glance(gaze);assert(!wrist.dwell.progress);
        puts("PASS  disabled head select, edge tolerance, brief pause and new selection reset");
        glance({0,0,-1});assert(!wrist.dwell.slot);
        for(int n=0;n<10;n++) {predicted+=100000000;glance(gaze);assert(!wrist.cast);}
        predicted+=100000000;glance(gaze);assert(wrist.cast==1);
        predicted+=100000000;glance(gaze);assert(!wrist.cast);
        puts("PASS  single trigger spell press, continuous one second dwell, reset and repeat guard");
        sticks[1].y=1;glance(gaze);assert(!wrist.magic && wrist.rotateStick.y==1 && !wrist.dwell.slot);
        sticks[1]={};glance({1,0,0});assert(!wrist.magic);
        puts("PASS  lift command dismisses an accidental spell glance without freezing");
        Radar radar;assert(radar.parse(" M 3392 1908 2890 95 190 190"));
        auto map=[&] {wrist.poll(s.session,s.space,predicted,{},true,controls,{0,0,-1},magic,radar,portrait);};
        rightPos={.19f,-.04f,-.46f};
        map();predicted+=300000000;map();assert(!wrist.mapVisible);
        leftPos={-.19f,-.04f,-.46f};
        map();assert(!wrist.mapVisible);predicted+=200000000;map();
        assert(wrist.mapVisible && wrist.visible && !wrist.magic && wrist.reveal>0 && wrist.reveal<1);
        predicted+=230000000;map();assert(wrist.reveal==1);
        leftPos.y=-.24f;map();assert(!wrist.mapVisible);
        leftPos.y=0;rightGrip=1;map();predicted+=500000000;map();
        assert(!wrist.mapVisible && !wrist.magic && wrist.order);
        rightGrip=0;poll();assert(!wrist.order);
        leftPos={0,-.15f,-.5f};rightPos={.22f,-.14f,-.46f};
        puts("PASS  two high grips override wrist glances, unroll radar, lower to dismiss, ignore drags");
        predicted=s.state.predictedDisplayTime;
        puts("PASS  selected spell glance delay, aim on slot and dismissal");
        s.focused=false;poll();assert(!wrist.sticksReady && !wrist.visible);
        s.focused=true;
        s.end(true,cfg); // No stereo submission until both eyes exist.
        puts("PASS  Touch bindings, stick movement, wrist hit, trigger release, tracking and focus loss");
        s.renderer.frames[1]=frames[1];
        assert(s.begin());s.end(true,cfg);
        cfg.stereo=0;s.renderer.frames[1].valid=false;
        cfg.eyePercent=100;
        assert(s.begin());s.end(true,cfg);
        assert(s.submitted[0].width==64 && s.submitted[1].height==64);
        s.renderer.comparison.requested=true;
        cfg.stereo=1;cfg.eyePercent=60;
        assert(s.begin());s.end(true,cfg);
        auto& pair=s.renderer.comparison;
        assert(pair.pending && !pair.requested && pair.game.side==64 && pair.eye.side==38);
        auto folder=std::filesystem::path(L"build/test");
        auto stamp=GetTickCount64();
        s.renderer.immediate->Flush();
        int saved=0;
        for(int tries=0;tries<90 && !saved;tries++) {
            saved=pair.save(s.renderer.immediate.Get(),folder,stamp);
            if(!saved) Sleep(1);
        }
        assert(saved==1 && !pair.pending);
        for(bool eye:{false,true}) {
            auto file=folder/(L"compare-"+std::to_wstring(stamp)+(eye?L"-eye.bmp":L"-game.bmp"));
            auto side=eye?38:64;
            assert(std::filesystem::file_size(file)==54+4*side*side);
            std::filesystem::remove(file);
        }
        puts("PASS  optional same-frame game and left-eye crops use the active rectangle and complete after XR release");
        cfg.overview=true;cfg.eyePercent=75;
        assert(s.begin());s.end(true,cfg);
        positionValid=false;predicted+=20000000;
        assert(s.begin() && s.positionHolds==1);s.end(true,cfg);
        predicted+=90000000;
        assert(!s.begin());s.end(false,cfg);
        positionValid=true;orientationValid=false;
        assert(!s.begin());s.end(false,cfg);
    }
    assert(!chains && ends==10);
    {
        // The wait runs after the preceding end. The next begin must consume
        // that exact ticket even if the option is toggled in between.
        phase=events=ends=0;started=false;orientationValid=true;
        Session s;s.init(device,100,false);assert(s.poll());
        Settings cfg;cfg.eyePercent=75;cfg.overlap=true;
        s.renderer.frames[0]=frames[0];
        ends=3;
        assert(s.begin());s.end(true,cfg);assert(s.pacing.pending);
        cfg.overlap=Settings::Early;cfg.eyePercent=100;
        // Join the previous worker without consuming its pending result.
        WaitForThreadpoolWorkCallbacks(s.pacing.work,FALSE);
        earlyTicket=true;
        assert(s.begin(cfg.overlap) && s.pacing.pending);
        WaitForThreadpoolWorkCallbacks(s.pacing.work,FALSE);
        assert(s.state.predictedDisplayTime==predicted && s.pacing.next.predictedDisplayTime==predicted+12500000);
        s.end(true,cfg);
        earlyTicket=false;predicted+=12500000;phase=1;
        cfg.overlap=Settings::Serial;cfg.eyePercent=60;
        assert(s.begin(cfg.overlap) && !s.pacing.pending);
        s.end(true,cfg);assert(!s.pacing.pending);
        cfg.overlap=Settings::AfterSubmit;cfg.eyePercent=75;
        assert(s.begin(cfg.overlap));s.end(true,cfg);assert(s.pacing.pending);
        puts("PASS  early XR wait runs during a begun frame with separate predictions and serial fallback");
        // Destruction with a pending wait must join before session teardown.
    }
    assert(phase==1 && !chains);phase=0;
    puts("PASS  overlapped OpenXR wait, single consumption, live fallback and shutdown with wait in flight");
    puts("PASS  mock OpenXR, tracking loss, empty frames, legacy, shared, depth fallback and overview");
    puts("PASS  OpenXR subimage extents match 75, 100 and 60 percent output for both eyes");
    highResolution=true;
    {
        Session s;
        Settings cfg;
        cfg.eyePercent=150;
        s.init(device,cfg.eyeLimit,false);
        assert(!s.wrist.ready && !attached);
        phase=2;
        for(int i=0;i<2;++i) {
            auto& eye=s.eyes[i];
            auto ext=eye.region(125).extent;
            assert(ext.width==3840 && ext.height==4080);
            ext=eye.region(75).extent;
            assert(ext.width==2304 && ext.height==2448);
            XrCompositionLayerProjectionView layer{};
            XrView view{XR_TYPE_VIEW};
            view.pose.orientation.w=1;
            view.fov={-.8f,.8f,.8f,-.8f};
            s.renderer.frames[i]=frames[i];
            eye.render(s.renderer,s.renderer.frames[i],view,cfg,layer,i);
            assert(layer.subImage.imageRect.extent.width==4608 && layer.subImage.imageRect.extent.height==4896);
        }
        assert(releases==2);
        auto ctx=s.renderer.immediate.Get();
        for(int percent:{40,60,75,100,125,150}) {
            cfg.eyePercent=percent;
            for(int i=0;i<2;++i) {
                auto& eye=s.eyes[i];
                const float empty[4]={};
                ctx->ClearRenderTargetView(eye.targets[0].Get(),empty);
                XrCompositionLayerProjectionView layer{};
                XrView view{XR_TYPE_VIEW};view.pose.orientation.w=1;
                view.fov={-.8f,.8f,.8f,-.8f};
                eye.render(s.renderer,s.renderer.frames[i],view,cfg,layer,i);
                auto size=layer.subImage.imageRect.extent;
                assert(size.width==3072*percent/100 && size.height==3264*percent/100);
                // Read the last rendered pixel and the neighbours beyond the active viewport.
                D3D11_TEXTURE2D_DESC d{};buffers[i]->GetDesc(&d);
                d.Width=d.Height=percent==150?1:2;
                d.Usage=D3D11_USAGE_STAGING;d.BindFlags=0;d.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
                ComPtr<ID3D11Texture2D> copy;
                check(device->CreateTexture2D(&d,nullptr,&copy),"edge probe");
                UINT x=size.width-1,y=size.height-1;
                D3D11_BOX box{x,y,0,x+d.Width,y+d.Height,1};
                ctx->CopySubresourceRegion(copy.Get(),0,0,0,0,buffers[i].Get(),0,&box);
                D3D11_MAPPED_SUBRESOURCE m{};
                check(ctx->Map(copy.Get(),0,D3D11_MAP_READ,0,&m),"viewport readback");
                auto data=static_cast<unsigned char*>(m.pData);
                assert(data[3]==255);
                if(percent<150) assert(!data[7] && !data[m.RowPitch+3] && !data[m.RowPitch+7]);
                ctx->Unmap(copy.Get(),0);
            }
        }
        puts("PASS  GPU readback of both eye viewport boundaries at 40, 60, 75, 100, 125 and 150 percent");
        phase=releases=0;
    }
    assert(!chains);
    highResolution=false;
    {
        Session s;screenTest=true;events=0;started=false;
        s.init(device,100,true,64,64);
        assert(s.poll() && s.begin() && s.wrist.ready && chains==1);
        auto& panel=s.screen;
        auto mid=centre(s.views);
        panel.centreOn(mid,16.f/9);
        auto hit=panel.hit(mid.pos,mid.axes.forward);
        assert(std::abs(hit.x-.5f)<.001f && std::abs(hit.y-.5f)<.001f);
        assert(panel.hit(mid.pos,{0,0,1}).x<0 && panel.hit(mid.pos,{1,1,-1}).x<0);
        mid.axes=level({1,0,0});
        panel.centreOn(mid,1);
        assert(std::abs(panel.hit(mid.pos,{1,0,0}).x-.5f)<.001f);
        mid.pos={.3f,1.65f,-1};mid.axes=level(V{.5f,.4f,-.8f}.unit());
        panel.centreOn(mid,16.f/9);
        auto pitched=panel.hit(mid.pos,mid.axes.forward);
        assert(std::abs(pitched.x-.5f)<.001f && std::abs(pitched.y-.5f)<.001f);
        auto side=mid.axes.forward+mid.axes.right*.3f;
        float x=panel.hit(mid.pos,side).x;
        panel.resize(16.f/9,2);
        assert(panel.percent==110 && panel.hit(mid.pos,side).x<x);
        panel.resize(16.f/9,-50);assert(panel.percent==50);
        panel.resize(16.f/9,50);assert(panel.percent==170);
        panel.resize(16.f/9,-14);
        puts("PASS  Seated screen follows pitched eyeline, resized ray mapping and size limits");
        panel.centreOn(centre(s.views),1);
        s.focused=false;
        s.endScreen(frames[0].texture.Get(),hit);
        screenTest=false;
        puts("PASS  Single OpenXR flat screen, both eyes, ray hit, misses, recenter and one swapchain");
    }
    assert(!chains && !attached);
    puts("PASS  D3D11 WARP renders both 4608 x 4896 XR images with controller fallback");
}
