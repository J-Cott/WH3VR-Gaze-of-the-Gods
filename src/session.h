#pragma once
#include "render.h"
#include <vector>
#include <chrono>

namespace bvr {
inline void require(XrResult result,const char* op) {
    if (XR_FAILED(result)) throw std::runtime_error(std::string(op)+" OpenXR result "+std::to_string(result));
}
#define XR_CALL(x) require((x),#x)
struct Eye {
    XrSwapchain chain{};
    int w=0,h=0;
    int capacity=100;
    bool canCopy=false;
    XrRect2Di region(int percent) const {
        percent=std::clamp(percent,1,capacity);
        const int width=std::max(1,w*percent/capacity);
        const int height=std::max(1,h*percent/capacity);
        return {{0,0},{width,height}};
    }
    std::vector<ComPtr<ID3D11RenderTargetView>> targets;
    void clear() {
        targets.clear();
        if(chain) xrDestroySwapchain(chain);
        chain={};
    }
    static int limit(const XrViewConfigurationView& desc,int percent) {
        auto axis=[](uint32_t size,uint32_t maximum) {
            if(!size) throw std::runtime_error("Invalid recommended eye dimensions");
            constexpr uint32_t limit=D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION;
            return int(100*std::min(limit,maximum?maximum:limit)/size);
        };
        return std::max(1,std::min({percent,axis(desc.recommendedImageRectWidth,desc.maxImageRectWidth),
                                   axis(desc.recommendedImageRectHeight,desc.maxImageRectHeight)}));
    }
    void init(XrSession session,ID3D11Device* device,const XrViewConfigurationView& desc,DXGI_FORMAT format,int percent) {
        capacity=percent;
        w=std::max(1,int(desc.recommendedImageRectWidth)*percent/100);
        h=std::max(1,int(desc.recommendedImageRectHeight)*percent/100);
        XrSwapchainCreateInfo ci{XR_TYPE_SWAPCHAIN_CREATE_INFO};
        ci.usageFlags=XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT;
        ci.format=format;ci.sampleCount=ci.faceCount=ci.arraySize=ci.mipCount=1;
        ci.width=w;ci.height=h;
        XrSwapchain created{};
        ci.usageFlags|=XR_SWAPCHAIN_USAGE_TRANSFER_SRC_BIT;
        XrResult result=xrCreateSwapchain(session,&ci,&created);
        if(result==XR_ERROR_OUT_OF_MEMORY) XR_CALL(result);
        canCopy=XR_SUCCEEDED(result);
        if(!canCopy) {
            ci.usageFlags=XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT;
            XR_CALL(xrCreateSwapchain(session,&ci,&created));
        }
        chain=created;
        uint32_t count=0;
        XR_CALL(xrEnumerateSwapchainImages(chain,0,&count,nullptr));
        std::vector<XrSwapchainImageD3D11KHR> images(count,{XR_TYPE_SWAPCHAIN_IMAGE_D3D11_KHR});
        XR_CALL(xrEnumerateSwapchainImages(chain,count,&count,reinterpret_cast<XrSwapchainImageBaseHeader*>(images.data())));
        targets.resize(count);
        D3D11_RENDER_TARGET_VIEW_DESC target{};
        target.Format=format;
        target.ViewDimension=D3D11_RTV_DIMENSION_TEXTURE2D;
        for(uint32_t i=0;i<count;i++)
            check(device->CreateRenderTargetView(images[i].texture,&target,&targets[i]),"OpenXR eye target");
    }
    void render(Renderer& renderer,Frame& source,XrView view,Settings settings,XrCompositionLayerProjectionView& layer,int index) {
        uint32_t i=0;
        XrSwapchainImageAcquireInfo ai{XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO};
        XR_CALL(xrAcquireSwapchainImage(chain,&ai,&i));
        XrSwapchainImageWaitInfo wi{XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO};
        wi.timeout=XR_INFINITE_DURATION;
        XR_CALL(xrWaitSwapchainImage(chain,&wi));
        auto rect=region(settings.eyePercent);
        renderer.project(source,targets.at(i).Get(),rect.extent.width,rect.extent.height,view,settings,index);
        if(index==0 && renderer.comparison.requested && canCopy)
            renderer.comparison.capture(renderer.device.Get(),renderer.immediate.Get(),source.texture.Get(),
                                        targets[i].Get(),rect.extent.width,rect.extent.height);
        XrSwapchainImageReleaseInfo ri{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
        XR_CALL(xrReleaseSwapchainImage(chain,&ri));
        layer={XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW};
        layer.pose=view.pose;
        layer.fov=view.fov;
        layer.subImage={chain,rect,0};
    }
};

// Only xrWaitFrame runs off the render thread. One outstanding wait maximum,
// started after begin or after submission. Consume the result exactly once.
// Never touch D3D, views, controller state or the bridge in the worker.
struct FrameWait {
    using Clock=std::chrono::steady_clock;
    PTP_WORK work=nullptr;
    XrSession session{};
    XrFrameState next{XR_TYPE_FRAME_STATE};
    XrResult result=XR_SUCCESS;
    Clock::time_point completed{};
    double blockedMs=0,ageMs=0;
    bool pending=false,unavailable=false;
    FrameWait()=default;
    FrameWait(const FrameWait&)=delete;
    ~FrameWait() {drain();if(work) CloseThreadpoolWork(work);}
    void wait() {
        XrFrameWaitInfo info{XR_TYPE_FRAME_WAIT_INFO};
        next={XR_TYPE_FRAME_STATE};
        result=xrWaitFrame(session,&info,&next);
        completed=Clock::now();
    }
    static void CALLBACK callback(PTP_CALLBACK_INSTANCE,void* self,PTP_WORK) {
        static_cast<FrameWait*>(self)->wait();
    }
    void start(XrSession s) {
        if(pending || unavailable) return;
        if(!work) work=CreateThreadpoolWork(callback,this,nullptr);
        if(!work) {unavailable=true;return;}
        session=s;pending=true;
        SubmitThreadpoolWork(work);
    }
    void drain() {
        if(pending) {WaitForThreadpoolWorkCallbacks(work,FALSE);pending=false;}
    }
    void consume(XrSession s,XrFrameState& state) {
        auto start=Clock::now();
        if(pending) drain();
        else {session=s;wait();}
        auto end=Clock::now();
        blockedMs=std::chrono::duration<double,std::milli>(end-start).count();
        ageMs=std::chrono::duration<double,std::milli>(end-completed).count();
        require(result,"xrWaitFrame");
        state=next;
    }
};

// A single game-sized texture on a stationary local-space screen. The mouse
// intersects the same plane the compositor displays. No per-eye scene draws.
struct FlatScreen {
    XrPosef pose{};
    XrExtent2Df size{};
    int percent=100;
    void resize(float aspect,int steps) {
        percent=std::clamp(percent+5*steps,50,170);
        size.width=std::min(3.0f,1.95f*aspect)*(.01f*percent);
        size.height=size.width/aspect;
    }
    void centreOn(Pose viewer,float aspect) {
        // Follow the centre ray, including seated pitch, without baking in roll.
        V f=viewer.axes.forward.unit();
        float yaw=.5f*std::atan2(-f.x,-f.z),pitch=.5f*std::asin(std::clamp(f.y,-1.f,1.f));
        float sy=std::sin(yaw),cy=std::cos(yaw),sp=std::sin(pitch),cp=std::cos(pitch);
        pose.orientation={cy*sp,sy*cp,-sy*sp,cy*cp};
        auto p=viewer.pos+f*1.8f;
        pose.position={p.x,p.y,p.z};
        resize(aspect,0);
    }
    Pointer hit(V origin,V direction) const {
        auto basis=head(pose.orientation);
        auto o=basis.local(origin-vec(pose.position)),d=basis.local(direction);
        if(size.width<=0 || d.z<=.001f || o.z>=0) return {};
        auto p=o-d*(o.z/d.z);
        float x=.5f+p.x/size.width,y=.5f-p.y/size.height;
        return x>=0 && y>=0 && x<1 && y<1?Pointer{x,y}:Pointer{};
    }
};
struct Session {
    FlatScreen screen;
    FrameWait pacing;
    XrInstance instance{};
    XrSession session{};
    XrSpace space{};
    Eye eyes[2];
    XrExtent2Di submitted[2]{};
    Renderer renderer;
    Wrist wrist;
    bool running=false,focused=false;
    XrView views[2]={{XR_TYPE_VIEW},{XR_TYPE_VIEW}};
    XrTime lastPositionTime=0;
    V lastCentre{},localEye[2]{};
    int positionHolds=0,invalidViews=0;
    XrFrameState state{XR_TYPE_FRAME_STATE};
    static constexpr auto stereo=XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
    Session()=default;
    Session(const Session&)=delete;
    ~Session() {
        pacing.drain();
        for(auto& eye:eyes) eye.clear();
        wrist.close();
        if(space) xrDestroySpace(space);
        if(session) xrDestroySession(session);
        if(instance) xrDestroyInstance(instance);
    }
    void init(ID3D11Device* d,int percent=100,bool controllers=true,int screenW=0,int screenH=0) {
        const char* ext=XR_KHR_D3D11_ENABLE_EXTENSION_NAME;
        XrInstanceCreateInfo ci{XR_TYPE_INSTANCE_CREATE_INFO};
        strcpy_s(ci.applicationInfo.applicationName,"WH3VR - Gaze of the Gods");
        ci.applicationInfo.applicationVersion=1;
        ci.applicationInfo.apiVersion=XR_MAKE_VERSION(1,0,0);
        ci.enabledExtensionCount=1;ci.enabledExtensionNames=&ext;
        XR_CALL(xrCreateInstance(&ci,&instance));
        XrSystemGetInfo sys{XR_TYPE_SYSTEM_GET_INFO};
        sys.formFactor=XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY;
        XrSystemId id{};
        XR_CALL(xrGetSystem(instance,&sys,&id));
        PFN_xrGetD3D11GraphicsRequirementsKHR getReq=nullptr;
        XR_CALL(xrGetInstanceProcAddr(instance,"xrGetD3D11GraphicsRequirementsKHR",
                    reinterpret_cast<PFN_xrVoidFunction*>(&getReq)));
        XrGraphicsRequirementsD3D11KHR req{XR_TYPE_GRAPHICS_REQUIREMENTS_D3D11_KHR};
        XR_CALL(getReq(instance,id,&req));
        ComPtr<IDXGIDevice> dx;
        check(d->QueryInterface(IID_PPV_ARGS(&dx)),"DXGI device");
        ComPtr<IDXGIAdapter> adapter;
        check(dx->GetAdapter(&adapter),"DXGI adapter");
        DXGI_ADAPTER_DESC a{};
        check(adapter->GetDesc(&a),"Adapter description");
        if(memcmp(&a.AdapterLuid,&req.adapterLuid,sizeof(LUID)) || d->GetFeatureLevel()<req.minFeatureLevel)
            throw std::runtime_error("Game device does not match OpenXR adapter requirements");
        XrGraphicsBindingD3D11KHR binding{XR_TYPE_GRAPHICS_BINDING_D3D11_KHR};
        binding.device=d;
        XrSessionCreateInfo si{XR_TYPE_SESSION_CREATE_INFO};
        si.systemId=id;si.next=&binding;
        XR_CALL(xrCreateSession(instance,&si,&session));
        XrReferenceSpaceCreateInfo ri{XR_TYPE_REFERENCE_SPACE_CREATE_INFO};
        ri.referenceSpaceType=XR_REFERENCE_SPACE_TYPE_LOCAL;
        ri.poseInReferenceSpace.orientation.w=1;
        XR_CALL(xrCreateReferenceSpace(session,&ri,&space));
        uint32_t count=0;
        XrViewConfigurationView sizes[2]={{XR_TYPE_VIEW_CONFIGURATION_VIEW},{XR_TYPE_VIEW_CONFIGURATION_VIEW}};
        XR_CALL(xrEnumerateViewConfigurationViews(instance,id,stereo,2,&count,sizes));
        if(count!=2) throw std::runtime_error("Stereo headset required");
        XR_CALL(xrEnumerateSwapchainFormats(session,0,&count,nullptr));
        std::vector<int64_t> formats(count);
        XR_CALL(xrEnumerateSwapchainFormats(session,count,&count,formats.data()));
        DXGI_FORMAT format=DXGI_FORMAT_UNKNOWN;
        for(auto f:formats)
            if(f==DXGI_FORMAT_R8G8B8A8_UNORM_SRGB || f==DXGI_FORMAT_B8G8R8A8_UNORM_SRGB) {
                format=DXGI_FORMAT(f);break;
            }
        if(!format) throw std::runtime_error("Runtime has no supported sRGB swapchain");
        renderer.init(d);
        if(screenW && screenH) {
            XrViewConfigurationView dims{XR_TYPE_VIEW_CONFIGURATION_VIEW};
            dims.recommendedImageRectWidth=screenW;dims.recommendedImageRectHeight=screenH;
            eyes[0].init(session,d,dims,format,100);
            if(!wrist.init(instance,session)) throw std::runtime_error("Flat screen needs Touch bindings");
            return;
        }
        for(auto& size:sizes) percent=Eye::limit(size,percent);
        for(;;) {
            try {
                for(int i=0;i<2;++i) eyes[i].init(session,d,sizes[i],format,percent);
                break;
            } catch(const std::runtime_error&) {
                for(auto& eye:eyes) eye.clear();
                if(percent<=60) throw;
                percent=percent>125?125:percent>100?100:percent>75?75:60;
            }
        }
        if(controllers) wrist.init(instance,session);
    }

    bool poll() {
        for(;;) {
            XrEventDataBuffer e{XR_TYPE_EVENT_DATA_BUFFER};
            XrResult r=xrPollEvent(instance,&e);
            if(r==XR_EVENT_UNAVAILABLE) break;
            require(r,"Poll events");
            if(e.type==XR_TYPE_EVENT_DATA_INSTANCE_LOSS_PENDING) throw std::runtime_error("OpenXR runtime exited");
            if(e.type==XR_TYPE_EVENT_DATA_REFERENCE_SPACE_CHANGE_PENDING)
                throw std::runtime_error("Tracking origin changed. Restart VR to re-anchor");
            if(e.type!=XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED) continue;
            auto& event=reinterpret_cast<XrEventDataSessionStateChanged&>(e);
            focused=event.state==XR_SESSION_STATE_FOCUSED;
            if(event.state==XR_SESSION_STATE_READY && !running) {
                XrSessionBeginInfo info{XR_TYPE_SESSION_BEGIN_INFO};
                info.primaryViewConfigurationType=stereo;
                XR_CALL(xrBeginSession(session,&info));
                running=true;
            } else if(event.state==XR_SESSION_STATE_STOPPING) {
                pacing.drain();
                if(running) XR_CALL(xrEndSession(session));
                running=false;
                throw std::runtime_error("OpenXR requested stop");
            } else if(event.state==XR_SESSION_STATE_LOSS_PENDING || event.state==XR_SESSION_STATE_EXITING)
                throw std::runtime_error("OpenXR session ended");
        }
        return running;
    }
    bool begin(int mode=Settings::Serial) {
        pacing.consume(session,state);
        XrFrameBeginInfo bi{XR_TYPE_FRAME_BEGIN_INFO};
        XR_CALL(xrBeginFrame(session,&bi));
        if(!state.shouldRender) {lastPositionTime=0;return false;}
        // OpenXR permits waiting on the next frame once this one has begun.
        // Keep the current prediction immutable through locate, render and end.
        if(mode==Settings::Early && running && focused && submitted[0].width)
            pacing.start(session);
        XrViewLocateInfo loc{XR_TYPE_VIEW_LOCATE_INFO};
        loc.displayTime=state.predictedDisplayTime;
        loc.viewConfigurationType=stereo;
        loc.space=space;
        XrViewState v{XR_TYPE_VIEW_STATE};
        uint32_t n=0;
        XR_CALL(xrLocateViews(session,&loc,&v,2,&n,views));
        if(n!=2 || !(v.viewStateFlags & XR_VIEW_STATE_ORIENTATION_VALID_BIT)) {
            ++invalidViews;lastPositionTime=0;return false;
        }
        if(v.viewStateFlags & XR_VIEW_STATE_POSITION_VALID_BIT) {
            lastPositionTime=state.predictedDisplayTime;
            lastCentre=(vec(views[0].pose.position)+vec(views[1].pose.position))*.5f;
            for(int i=0;i<2;++i)
                localEye[i]=head(views[i].pose.orientation).local(vec(views[i].pose.position)-lastCentre);
            return true;
        }
        // Keep valid orientation tracking through a short positional dropout.
        // Do not use positions returned by the runtime without a valid flag.
        if(!lastPositionTime || state.predictedDisplayTime<lastPositionTime ||
           state.predictedDisplayTime-lastPositionTime>100000000) {++invalidViews;return false;}
        for(int i=0;i<2;++i) {
            auto axes=head(views[i].pose.orientation);
            auto v=localEye[i];
            V p=lastCentre+axes.right*v.x+axes.up*v.y+axes.forward*v.z;
            views[i].pose.position={p.x,p.y,p.z};
        }
        ++positionHolds;
        return true;
    }
    void endScreen(ID3D11Texture2D* image,Pointer cursor) {
        auto& surface=eyes[0];
        renderer.capture(0,image,{});
        auto& frame=renderer.frames[0];
        uint32_t i=0;
        XrSwapchainImageAcquireInfo ai{XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO};
        XR_CALL(xrAcquireSwapchainImage(surface.chain,&ai,&i));
        XrSwapchainImageWaitInfo wi{XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO};
        wi.timeout=XR_INFINITE_DURATION;
        XR_CALL(xrWaitSwapchainImage(surface.chain,&wi));
        Projection p{};
        p.panel[0]=-1;p.surface[0]=float(frame.width);p.surface[1]=float(frame.height);
        p.cursor[0]=cursor.x;p.cursor[1]=cursor.y;p.cursor[2]=p.surface[1]*.012f;p.cursor[3]=cursor.button;
        renderer.pass(p,renderer.pixel.Get(),frame.view.Get(),nullptr,surface.targets.at(i).Get(),surface.w,surface.h);
        XrSwapchainImageReleaseInfo ri{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
        XR_CALL(xrReleaseSwapchainImage(surface.chain,&ri));
        XrCompositionLayerQuad quad{XR_TYPE_COMPOSITION_LAYER_QUAD};
        quad.space=space;quad.eyeVisibility=XR_EYE_VISIBILITY_BOTH;
        quad.pose=screen.pose;quad.size=screen.size;quad.subImage={surface.chain,surface.region(100),0};
        auto ptr=reinterpret_cast<const XrCompositionLayerBaseHeader*>(&quad);
        XrFrameEndInfo ei{XR_TYPE_FRAME_END_INFO};
        ei.displayTime=state.predictedDisplayTime;ei.environmentBlendMode=XR_ENVIRONMENT_BLEND_MODE_OPAQUE;
        ei.layerCount=1;ei.layers=&ptr;
        XR_CALL(xrEndFrame(session,&ei));
        if(running && focused) pacing.start(session);
    }
    void end(bool tracked,Settings settings) {
        XrCompositionLayerProjectionView layers[2]{};
        XrCompositionLayerProjection layer{XR_TYPE_COMPOSITION_LAYER_PROJECTION};
        layer.space=space;layer.viewCount=2;layer.views=layers;
        const auto* ptr=reinterpret_cast<const XrCompositionLayerBaseHeader*>(&layer);
        XrFrameEndInfo ei{XR_TYPE_FRAME_END_INFO};
        ei.displayTime=state.predictedDisplayTime;
        ei.environmentBlendMode=XR_ENVIRONMENT_BLEND_MODE_OPAQUE;
        if(tracked && renderer.frames[0].valid && (settings.shared()||renderer.frames[1].valid||renderer.sync.active)) {
            auto mid=centre(views);
            renderer.pairRoll=stereoRoll(views);
            for(int i=0;i<2;++i) {
                renderer.eyeOffset[i]=vec(views[i].pose.position)-mid.pos;
                eyes[i].render(renderer,renderer.frames[settings.shared()?0:i],views[i],settings,layers[i],i);
            }
            ei.layers=&ptr;ei.layerCount=1;
        }
        XR_CALL(xrEndFrame(session,&ei));
        if(settings.overlap && running && focused && ei.layerCount && !pacing.pending) pacing.start(session);
        for(int i=0;i<2;i++) submitted[i]=layers[i].subImage.imageRect.extent;
    }
};
}
