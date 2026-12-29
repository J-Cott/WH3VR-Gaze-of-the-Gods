#pragma once
#include "camera.h"
#include "overlay.h"
#include "tracked.h"
#include "map_cursor.h"
#include <wrl/client.h>
#include <DirectXPackedVector.h>
#include "vs.h"
#include "ps.h"
#include "depth.h"
#include "plain.h"
#include "scene.h"
#include "comparison.h"
#include "sync_ps.h"
#include "sync_vs.h"
#include "check.h"
#include "copy_depth.h"
#include "reach.h"
#include "spread.h"
#include "mask.h"
#include "split_alpha.h"
#include "split_check.h"
#include "trace.h"
#include "paint.h"
#include "hudsplit.h"

namespace bvr {
using Microsoft::WRL::ComPtr;
inline void check(HRESULT result,const char* op) {
    if(FAILED(result)) throw std::runtime_error(std::string(op)+" HRESULT "+std::to_string(result));
}
// Camera of one rendered image, read from the matrix of its scene draw.
// clip z = za * distance + zb, so 1/distance is linear in the depth buffer.
struct SceneCamera {
    V pos{},forward{},right{},up{};
    float tanX=0,tanY=0,za=0,zb=0;
    bool metric() const {return zb!=0 && tanX>0 && tanY>0;}
};
struct Frame {
    HudRegions baked;
    Basis axes{};
    ComPtr<ID3D11Texture2D> texture;
    ComPtr<ID3D11ShaderResourceView> view,filtered;
    ComPtr<ID3D11RenderTargetView> filterTarget;
    int filteredAt=-1;
    UnitInfo filteredAway{};
    float aspect=1;
    UINT width=0,height=0;
    int cameraFov=0,baseFov=0;
    void lens(Settings& s) const {
        if(cameraFov && s.initialFov) s.fov=cameraFov;
        if(baseFov) s.initialFov=baseFov;
    }
    float yaw=0;
    bool valid=false;
    // The depth of this same image. Kept beside the colour through the ring.
    ComPtr<ID3D11Texture2D> zTexture;
    ComPtr<ID3D11ShaderResourceView> zView;
    ComPtr<ID3D11RenderTargetView> zTarget;
    UINT zWidth=0,zHeight=0;
    bool depthReady=false,measured=false;
    SceneCamera camera{};
    ULONGLONG when=0;
    // The same image before the game painted its interface.
    ComPtr<ID3D11Texture2D> cleanTexture;
    ComPtr<ID3D11ShaderResourceView> cleanView;
    bool clean=false,covered=false;
};
// Constants shared by the rebuilt eye, its reach map and the diagnostic.
struct alignas(16) SyncData {
    float shift[4],lens[4],depth[4];
    float past[3][4],pastLens[4];
    float prev[3][4],prevLens[4];
};
// The eye drawn by the current game frame, plus one older image from it.
struct SyncState {
    bool active=false,failed=false,ready=false;
    int drawn=0;
    Frame older;
    ComPtr<ID3D11VertexShader> eyeVertex;
    ComPtr<ID3D11PixelShader> eye,check,copy,reach,spread,mask;
    ComPtr<ID3D11Buffer> buffer;
    ComPtr<ID3D11Texture2D> cells[2],checkImage,checkRead;
    ComPtr<ID3D11ShaderResourceView> cellView[2];
    ComPtr<ID3D11RenderTargetView> cellTarget[2],checkTarget;
    UINT cellW=0,cellH=0;
    // Quarter-size memory of where the picture moves behind the panels.
    ComPtr<ID3D11Texture2D> maskImage[2];
    ComPtr<ID3D11ShaderResourceView> maskView[2];
    ComPtr<ID3D11RenderTargetView> maskTarget[2];
    UINT maskW=0,maskH=0;int maskNow=0;bool maskReady=false;
    HudRegions maskHud;
    // Depth row and parallax of the last image. The next one needs them
    // before its own camera is known.
    float lens[4]{};
    static constexpr UINT checkW=160,checkH=90;
    int sinceCheck=0,checks=0,bad=0;
    bool checking=false;
    float rebuiltError=-1,flatError=-1,hidden=0;
};
// How opaque the interface is at each pixel, shared by both eyes, and the
// picture test that decides whether the clean copy can be trusted.
struct SplitState {
    bool ready=false,failed=false,checking=false,fresh=false;
    ComPtr<ID3D11PixelShader> alpha,check;
    ComPtr<ID3D11Texture2D> cover[2],reduced,read;
    ComPtr<ID3D11ShaderResourceView> coverView[2];
    ComPtr<ID3D11RenderTargetView> coverTarget[2],smallTarget;
    UINT width=0,height=0;int now=0,wait=0;
    static constexpr UINT checkW=160,checkH=90;
};
// The place where the laser meets the map, read back a frame or two later.
// The question goes along with the answer, because the hand has moved on.
struct TraceState {
    struct Ray {
        V start{},dir{},eye{};   // In the room
        float height=0;          // Of that eye's camera, in game metres
    };
    struct Slot {ComPtr<ID3D11Texture2D> read;Ray ray;bool busy=false;};
    ComPtr<ID3D11PixelShader> shader;
    ComPtr<ID3D11Buffer> buffer;
    ComPtr<ID3D11Texture2D> pixel;
    ComPtr<ID3D11RenderTargetView> target;
    Slot slots[4];
    int next=0;
    bool ready=false,failed=false;
};
// The painted parts of the interface, read back a few times a second.
struct PaintState {
    ComPtr<ID3D11PixelShader> shader;
    ComPtr<ID3D11Texture2D> image,read;
    ComPtr<ID3D11RenderTargetView> target;
    bool ready=false,failed=false,busy=false;
    ULONGLONG asked=0;
    PaintMap map;
};
struct Renderer {
    MapCursor mapCursor;
    SyncState sync;
    TraceState laser;
    PaintState paint;
    SplitState split;
    HudCapture* hudCapture=nullptr;
    bool splitWanted=false;
    static D3D11_TEXTURE2D_DESC stored(ID3D11Texture2D* source) {
        D3D11_TEXTURE2D_DESC d{};source->GetDesc(&d);
        d.Format=HudCapture::family(d.Format)==2?DXGI_FORMAT_B8G8R8A8_UNORM_SRGB:DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
        d.Usage=D3D11_USAGE_DEFAULT;d.CPUAccessFlags=d.MiscFlags=0;d.BindFlags=D3D11_BIND_SHADER_RESOURCE;
        return d;
    }
    // Usable for this frame? Needs the filtered copy to hold the bare scene.
    bool splits(const Frame& f,const Settings& s) const {
        return hudCapture && hudCapture->locked && f.clean && !split.failed && s.clean && s.liveHud &&
               s.paired() && !filterFailed;
    }
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> immediate,draw;
    ComPtr<ID3D11VertexShader> vertex;
    ComPtr<ID3D11PixelShader> pixel,reduce,plain,filter;
    ComPtr<ID3D11Buffer> constants;
    ComPtr<ID3D11SamplerState> sampler;
    Frame frames[2];
    Comparison comparison;
    Overlay overlay;
    TrackedScene scene;
    ModelPass models;
    bool modelsEnabled=false,filterFailed=false;
    Pointer pointer;
    HudRects tools{};
    GroupBar groups;
    DigitSheet digits;
    int groupMask=0,groupHot=0;
    bool groupAssign=false;
    HudRegions currentHud;
    ComPtr<ID3D11ShaderResourceView> liveImage;
    // Opacity of the unit bar, from the script.
    float barFade=1;
    // Keep the wheel's own picture. The game can open the tooltip over it.
    ComPtr<ID3D11Texture2D> wheelTexture;
    ComPtr<ID3D11ShaderResourceView> wheelView;
    SpellMap wheelOf{};
    void keepWheel(const Frame& f,const SpellMap& map) {
        if(!f.valid || !map.valid()) return;
        D3D11_TEXTURE2D_DESC d{},old{};f.texture->GetDesc(&d);
        UINT w=UINT(map.dx*d.Width),h=UINT(map.dy*d.Height),x=UINT(map.x*d.Width),y=UINT(map.y*d.Height);
        if(w<2 || h<2 || x+w>d.Width || y+h>d.Height) return;
        if(wheelTexture) wheelTexture->GetDesc(&old);
        if(old.Width!=w || old.Height!=h || old.Format!=d.Format) {
            wheelView.Reset();wheelTexture.Reset();
            d.Width=w;d.Height=h;d.BindFlags=D3D11_BIND_SHADER_RESOURCE;
            if(FAILED(device->CreateTexture2D(&d,nullptr,&wheelTexture)) ||
               FAILED(device->CreateShaderResourceView(wheelTexture.Get(),nullptr,&wheelView))) {wheelView.Reset();return;}
        }
        D3D11_BOX box{x,y,0,x+w,y+h,1};
        immediate->CopySubresourceRegion(wheelTexture.Get(),0,0,0,0,f.texture.Get(),0,&box);
        wheelOf=map;
    }
    // The game opens and closes its tooltip by its own rules, and any gap would
    // make the copy on the wrist flash. Keep a picture of the text once it has
    // proved steady, and show that until the next one is ready.
    struct TipKeeper {
        struct Picture {
            ComPtr<ID3D11Texture2D> texture;
            ComPtr<ID3D11ShaderResourceView> view;
            UnitInfo rect{};
        } pictures[2];
        int shown=-1,key=0,shownKey=0;
        bool taken=false;
        UnitInfo steady{};
        ULONGLONG since=0,keyAt=0,seen=0,shownAt=0,takenAt=0;
        static bool same(const UnitInfo& a,const UnitInfo& b) {
            return std::abs(a.x-b.x)+std::abs(a.y-b.y)+std::abs(a.dx-b.dx)+std::abs(a.dy-b.dy)<.0015f;
        }
        void clear() {shown=-1;key=shownKey=0;taken=false;steady={};}
        // now: the tooltip that the game reports at this moment, if any.
        // copy(picture) takes it from the newest game image.
        template<class Copy> void update(int icon,const UnitInfo& now,ULONGLONG time,Copy copy) {
            if(!icon) {clear();return;}
            if(icon!=key) {key=icon;keyAt=time;taken=false;steady={};seen=time;}
            if(now.valid()) {
                seen=time;
                if(!steady.valid() || !same(steady,now)) {steady=now;since=time;taken=false;}
                // If it never comes to rest, some picture is better than none.
                const bool waited=shownKey!=key && time-keyAt>900;
                const bool due=shown<0 || shownKey!=key || time-shownAt>300;
                auto& spare=pictures[shown==0?1:0];
                if(due && !taken && (time-since>=90 || waited)) {
                    taken=copy(spare,now);takenAt=time;
                    if(taken) spare.rect=now;
                }
                if(taken && (time-takenAt>=90 || waited)) {
                    shown=shown==0?1:0;shownKey=key;shownAt=time;taken=false;
                }
            } else {taken=false;steady={};}
            // The text of the last icon bridges the wait for this one.
            if(shown>=0 && shownKey!=key && time-keyAt>650) shown=-1;
            if(shown>=0 && time-seen>2500) shown=-1;
        }
        UnitInfo rect() const {return shown<0?UnitInfo{}:pictures[shown].rect;}
        ID3D11ShaderResourceView* view() const {return shown<0?nullptr:pictures[shown].view.Get();}
    } tips;
    // Where the game draws its own copy. Taken out of the scene.
    UnitInfo tipAway{};
    bool copyTip(TipKeeper::Picture& to,ID3D11Texture2D* from,const UnitInfo& at) {
        if(!from || !at.valid()) return false;
        D3D11_TEXTURE2D_DESC d{},old{};from->GetDesc(&d);
        const UINT x=UINT(at.x*d.Width+.5f),y=UINT(at.y*d.Height+.5f);
        const UINT w=std::min(d.Width-std::min(d.Width,x),UINT(at.dx*d.Width+.5f)),h=std::min(d.Height-std::min(d.Height,y),UINT(at.dy*d.Height+.5f));
        if(w<2 || h<2 || d.SampleDesc.Count!=1) return false;
        const bool blue=d.Format==DXGI_FORMAT_B8G8R8A8_UNORM || d.Format==DXGI_FORMAT_B8G8R8A8_TYPELESS || d.Format==DXGI_FORMAT_B8G8R8A8_UNORM_SRGB;
        d.Format=blue?DXGI_FORMAT_B8G8R8A8_UNORM_SRGB:DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
        if(to.texture) to.texture->GetDesc(&old);
        if(old.Width!=w || old.Height!=h || old.Format!=d.Format) {
            to.view.Reset();to.texture.Reset();
            d.Width=w;d.Height=h;d.MipLevels=d.ArraySize=1;d.Usage=D3D11_USAGE_DEFAULT;
            d.BindFlags=D3D11_BIND_SHADER_RESOURCE;d.CPUAccessFlags=d.MiscFlags=0;
            if(FAILED(device->CreateTexture2D(&d,nullptr,&to.texture)) ||
               FAILED(device->CreateShaderResourceView(to.texture.Get(),nullptr,&to.view))) {to.view.Reset();to.texture.Reset();return false;}
        }
        D3D11_BOX box{x,y,0,x+w,y+h,1};
        immediate->CopySubresourceRegion(to.texture.Get(),0,0,0,0,from,0,&box);
        return true;
    }
    bool wheelKept(const SpellMap& map) const {
        return wheelView && map.valid() && std::abs(map.x-wheelOf.x)+std::abs(map.y-wheelOf.y)<.002f &&
               std::abs(map.dx-wheelOf.dx)+std::abs(map.dy-wheelOf.dy)<.002f;
    }
    // How large the flat interface was drawn last, for the laser, and whether
    // its panels were in their own places in the headset.
    float hudShown=1;
    bool hudMoved=false;
    // The game paints no interface now. Nothing may be cut out of the scene or
    // laid over it where the panels usually are.
    bool noHud=false;
    // Panel source for the eye being drawn, and the mask of moving world.
    ID3D11ShaderResourceView *panelImage=nullptr,*panelOther=nullptr;
    int liveFrames=0;
    bool onHud(Pointer pos,bool locked) const {
        if(currentHud.contains(pos)) return true;
        if(groups.hit(pos)) return true;
        return onTools(pos,locked);
    }
    bool onTools(Pointer pos,bool locked) const {
        for(auto& tool:tools) if(tool.hit(pos,locked)) return true;
        return false;
    }
    int movingPanel=-1;
    V eyeOffset[2]{};
    float pairRoll=10.f;
    float viewYaw=0;
    ComPtr<ID3D11Buffer> sceneMatrix;
    Rig sceneRig{};
    V sceneBase{},expected{};
    int sceneLayout=0;
    ComPtr<ID3D11Texture2D> field;
    ComPtr<ID3D11ShaderResourceView> depthView;
    ComPtr<ID3D11RenderTargetView> fieldTarget;
    bool depthValid=false;
    // Read only the small, reduced proximity map on request. Never block the
    // rendering thread waiting for the GPU to finish the copy.
    ComPtr<ID3D11Texture2D> probe;
    bool reading=false;
    bool requestRange() {
        if(!depthValid || !field) return false;
        D3D11_TEXTURE2D_DESC d{},old{};
        field->GetDesc(&d);
        if(probe) probe->GetDesc(&old);
        if(d.Width!=old.Width || d.Height!=old.Height) {
            d.BindFlags=0;d.CPUAccessFlags=D3D11_CPU_ACCESS_READ;d.Usage=D3D11_USAGE_STAGING;
            if(FAILED(device->CreateTexture2D(&d,nullptr,probe.ReleaseAndGetAddressOf()))) return false;
        }
        immediate->CopyResource(probe.Get(),field.Get());
        return reading=true;
    }
    bool range(float& low,float& high) {
        if(!reading || !probe) return false;
        D3D11_MAPPED_SUBRESOURCE m{};
        HRESULT hr=immediate->Map(probe.Get(),0,D3D11_MAP_READ,D3D11_MAP_FLAG_DO_NOT_WAIT,&m);
        if(hr==DXGI_ERROR_WAS_STILL_DRAWING) return false;
        reading=false;
        if(FAILED(hr)) return false;
        D3D11_TEXTURE2D_DESC d{};probe->GetDesc(&d);
        low=1;high=0;
        for(UINT y=d.Height/10;y<d.Height-d.Height/10;++y) {
            const auto row=reinterpret_cast<const uint16_t*>(static_cast<const char*>(m.pData)+y*m.RowPitch);
            for(UINT x=d.Width/10;x<d.Width-d.Width/10;++x) {
                float v=DirectX::PackedVector::XMConvertHalfToFloat(row[x]);
                low=std::min(low,v);high=std::max(high,v);
            }
        }
        immediate->Unmap(probe.Get(),0);
        return true;
    }
    // Resolve the borrowed depth view on the same frame as the colour capture.
    // Limit disparity change to roughly 1/3 pixel per source pixel, even at a
    // near/far boundary. Interpolate continuously between neighbouring cells.
    void snapshotDepth(ID3D11ShaderResourceView* source,Settings settings={}) {
        depthValid=false;
        if(!source || settings.depthStrength<=0) return;
        ComPtr<ID3D11Resource> resource;
        ComPtr<ID3D11Texture2D> texture;
        source->GetResource(&resource);
        if(!resource || FAILED(resource.As(&texture))) return;
        D3D11_TEXTURE2D_DESC desc{},cached{};
        D3D11_SHADER_RESOURCE_VIEW_DESC srv{};
        texture->GetDesc(&desc);
        source->GetDesc(&srv);
        if(desc.SampleDesc.Count!=1 || desc.ArraySize!=1 || desc.MipLevels!=1 ||
           srv.ViewDimension!=D3D11_SRV_DIMENSION_TEXTURE2D) return;
        float reference=settings.vertical?std::min(float(desc.Width),desc.Height*4.f/3.f):float(desc.Width);
        float cell=std::max(6.f,reference*settings.depthStrength*.003f);
        UINT w=std::max(1u,UINT(desc.Width/cell)),h=std::max(1u,UINT(desc.Height/cell));
        if(field) field->GetDesc(&cached);
        if(!depthView || !fieldTarget || w!=cached.Width || h!=cached.Height) {
            fieldTarget.Reset();depthView.Reset();field.Reset();
            D3D11_TEXTURE2D_DESC fmt{};
            fmt.Width=w;fmt.Height=h;fmt.MipLevels=fmt.ArraySize=fmt.SampleDesc.Count=1;
            fmt.Format=DXGI_FORMAT_R16_FLOAT;
            fmt.BindFlags=D3D11_BIND_SHADER_RESOURCE|D3D11_BIND_RENDER_TARGET;
            if(FAILED(device->CreateTexture2D(&fmt,nullptr,&field)) ||
               FAILED(device->CreateShaderResourceView(field.Get(),nullptr,&depthView)) ||
               FAILED(device->CreateRenderTargetView(field.Get(),nullptr,&fieldTarget))) return;
        }
        Projection p{};
        p.surface[0]=1.f/(8*w);p.surface[1]=1.f/(8*h);p.surface[3]=settings.flipDepth?1.f:0.f;
        p.disparity[2]=float(settings.depthGain);p.disparity[3]=settings.reverseDepth?1.f:0.f;
        currentHud.project(p.regions);
        if(groups.valid()) {p.groups[0]=groups.x;p.groups[1]=groups.y;p.groups[2]=groups.pitch;p.groups[3]=groups.tall;}
        pass(p,reduce.Get(),nullptr,source,fieldTarget.Get(),w,h);
        depthValid=true;
    }
    void init(ID3D11Device* d) {
        device=d;
        d->GetImmediateContext(&immediate);
        check(d->CreateDeferredContext(0,&draw),"Create deferred context");
        modelsEnabled=models.init(d);
        check(d->CreateVertexShader(bvr_vs,sizeof(bvr_vs),nullptr,&vertex),"Vertex shader");
        check(d->CreatePixelShader(bvr_ps,sizeof(bvr_ps),nullptr,&pixel),"Pixel shader");
        check(d->CreatePixelShader(bvr_plain,sizeof(bvr_plain),nullptr,&plain),"Shared view pixel shader");
        filterFailed=FAILED(d->CreatePixelShader(bvr_scene,sizeof(bvr_scene),nullptr,&filter));
        check(d->CreatePixelShader(bvr_depth,sizeof(bvr_depth),nullptr,&reduce),"Depth field shader");
        D3D11_BUFFER_DESC b{};
        b.ByteWidth=sizeof(Projection);
        b.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
        check(d->CreateBuffer(&b,nullptr,&constants),"Camera buffer");
        D3D11_SAMPLER_DESC s{};
        s.Filter=D3D11_FILTER_MIN_MAG_LINEAR_MIP_POINT;
        s.AddressU=s.AddressV=s.AddressW=D3D11_TEXTURE_ADDRESS_CLAMP;
        s.ComparisonFunc=D3D11_COMPARISON_NEVER;
        check(d->CreateSamplerState(&s,&sampler),"Sampler");
    }
    void capture(int index,ID3D11Texture2D* source,Basis axes) {
        depthValid=false;
        copyFrame(frames[index],source,axes);
    }
    void copyFrame(Frame& f,ID3D11Texture2D* source,Basis axes) {
        D3D11_TEXTURE2D_DESC desc{},saved{};
        source->GetDesc(&desc);
        if(desc.SampleDesc.Count!=1 || desc.ArraySize!=1 || desc.MipLevels!=1)
            throw std::runtime_error("Select a non-MSAA SDR game buffer");
        switch(desc.Format) {
        case DXGI_FORMAT_R8G8B8A8_UNORM: case DXGI_FORMAT_R8G8B8A8_TYPELESS: case DXGI_FORMAT_R8G8B8A8_UNORM_SRGB:
            desc.Format=DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;break;
        case DXGI_FORMAT_B8G8R8A8_UNORM: case DXGI_FORMAT_B8G8R8A8_TYPELESS: case DXGI_FORMAT_B8G8R8A8_UNORM_SRGB:
            desc.Format=DXGI_FORMAT_B8G8R8A8_UNORM_SRGB;break;
        default:throw std::runtime_error("Unsupported input format. Use SDR RGBA8 or BGRA8");
        }
        if(f.texture) f.texture->GetDesc(&saved);
        if(desc.Width!=saved.Width || desc.Height!=saved.Height || desc.Format!=saved.Format) {
            f={};
            desc.Usage=D3D11_USAGE_DEFAULT;
            desc.CPUAccessFlags=desc.MiscFlags=0;
            desc.BindFlags=D3D11_BIND_SHADER_RESOURCE;
            check(device->CreateTexture2D(&desc,nullptr,&f.texture),"Eye source");
            check(device->CreateShaderResourceView(f.texture.Get(),nullptr,&f.view),"Eye SRV");
            f.aspect=float(desc.Width)/desc.Height;
            f.width=desc.Width;f.height=desc.Height;
        }
        immediate->CopyResource(f.texture.Get(),source);
        f.baked=currentHud;
        f.clean=hudCapture && hudCapture->take(f.cleanTexture,f.cleanView,desc);
        f.covered=false;
        f.filteredAt=-1;
        f.depthReady=f.measured=false;
        f.axes=axes;
        f.cameraFov=f.baseFov=0;
        f.valid=true;
    }
    // During head turns preserve the matched camera, colour and disparity.
    // On a steady heading refresh game animation, mouse and depth on every frame.
    // A new or old angle then differs by at most a small fraction of a degree.
    bool updateSource(int index,ID3D11Texture2D* image,bool ack,const Basis& pending,
                      const Basis& current,const Settings& cfg,int capturedFov=0,float requestedYaw=0,int capturedBase=0) {
        const bool direct=cfg.shared() && (!cfg.reproject || cfg.overview);
        const auto& saved=frames[index];
        const bool steady=cfg.shared() && cfg.fresh && saved.valid && cfg.delay==0 &&
            std::abs(saved.yaw-requestedYaw)<.001f && std::abs(saved.yaw-viewYaw)<.001f &&
            saved.axes.forward.dot(pending.forward)>.999999f &&
            saved.axes.forward.dot(current.forward)>.999999f && cfg.fov==capturedFov;
        if(!ack && !((direct || steady) && saved.valid)) return false;
        const float angle=direct?viewYaw:(ack?requestedYaw:saved.yaw);
        capture(index,image,direct?current:(ack?pending:saved.axes));
        frames[index].yaw=angle;
        frames[index].cameraFov=capturedFov;
        frames[index].baseFov=capturedBase;
        return true;
    }
    // Retain the raw image for HUD, A/B and failed allocations. Cache the
    // processed view across eyes and reused poses, invalidating on capture.
    bool initSplit(UINT w,UINT h) {
        if(split.failed) return false;
        if(!split.ready) {
            D3D11_TEXTURE2D_DESC t{};
            t.Width=SplitState::checkW;t.Height=SplitState::checkH;
            t.MipLevels=t.ArraySize=t.SampleDesc.Count=1;t.Format=DXGI_FORMAT_R16G16B16A16_FLOAT;
            t.BindFlags=D3D11_BIND_RENDER_TARGET;
            auto r=t;r.BindFlags=0;r.Usage=D3D11_USAGE_STAGING;r.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
            split.failed=FAILED(device->CreatePixelShader(bvr_split_alpha,sizeof(bvr_split_alpha),nullptr,&split.alpha)) ||
                FAILED(device->CreatePixelShader(bvr_split_check,sizeof(bvr_split_check),nullptr,&split.check)) ||
                FAILED(device->CreateTexture2D(&t,nullptr,&split.reduced)) || FAILED(device->CreateTexture2D(&r,nullptr,&split.read)) ||
                FAILED(device->CreateRenderTargetView(split.reduced.Get(),nullptr,&split.smallTarget));
            split.ready=!split.failed;
            if(split.failed) return false;
        }
        if(split.width!=w || split.height!=h) {
            D3D11_TEXTURE2D_DESC t{};
            t.Width=w;t.Height=h;t.MipLevels=t.ArraySize=t.SampleDesc.Count=1;t.Format=DXGI_FORMAT_R8_UNORM;
            t.BindFlags=D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE;
            const float zero[4]{};
            for(int i=0;i<2;++i) {
                if(FAILED(device->CreateTexture2D(&t,nullptr,split.cover[i].ReleaseAndGetAddressOf())) ||
                   FAILED(device->CreateShaderResourceView(split.cover[i].Get(),nullptr,split.coverView[i].ReleaseAndGetAddressOf())) ||
                   FAILED(device->CreateRenderTargetView(split.cover[i].Get(),nullptr,split.coverTarget[i].ReleaseAndGetAddressOf()))) {
                    split.failed=true;return false;
                }
                immediate->ClearRenderTargetView(split.coverTarget[i].Get(),zero);
            }
            split.width=w;split.height=h;
        }
        return true;
    }
    // Once per game image, in the order in which they arrive.
    void updateCover(Frame& f) {
        if(f.covered || !f.clean || !initSplit(f.width,f.height)) return;
        f.covered=true;
        Projection data{};
        data.surface[0]=float(f.width);data.surface[1]=float(f.height);
        f.baked.project(data.previous);
        auto* before=split.coverView[split.now].Get();
        auto& last=&f==&frames[0]?frames[1]:frames[0];
        const bool pair=last.valid && last.clean && last.covered && last.width==f.width && last.height==f.height;
        data.surface[2]=pair?1.f:0.f;
        if(pair) {pastPlate[0]=last.view.Get();pastPlate[1]=last.cleanView.Get();}
        split.now=1-split.now;
        splitInputs(f.cleanView.Get(),before);
        pass(data,split.alpha.Get(),f.view.Get(),nullptr,split.coverTarget[split.now].Get(),f.width,f.height);
    }
    // Compare the clean copy with the final picture now and then.
    void requestSplitCheck(Frame& f,int every) {
        if(!f.clean || split.checking || ++split.wait<every || !initSplit(f.width,f.height)) return;
        split.wait=0;
        Projection data{};
        data.surface[0]=float(f.width);data.surface[1]=float(f.height);
        f.baked.project(data.previous);
        splitInputs(f.cleanView.Get(),nullptr);
        pass(data,split.check.Get(),f.view.Get(),nullptr,split.smallTarget.Get(),SplitState::checkW,SplitState::checkH);
        immediate->CopyResource(split.read.Get(),split.reduced.Get());
        split.checking=true;
    }
    bool readSplitCheck(float& unchanged,float& changed) {
        if(!split.checking) return false;
        D3D11_MAPPED_SUBRESOURCE m{};
        HRESULT hr=immediate->Map(split.read.Get(),0,D3D11_MAP_READ,D3D11_MAP_FLAG_DO_NOT_WAIT,&m);
        if(hr==DXGI_ERROR_WAS_STILL_DRAWING) return false;
        split.checking=false;
        if(FAILED(hr)) return false;
        double sum[4]{};
        for(UINT y=0;y<SplitState::checkH;++y) {
            auto row=reinterpret_cast<const uint16_t*>(static_cast<const char*>(m.pData)+y*m.RowPitch);
            for(UINT x=0;x<SplitState::checkW;++x) for(int i=0;i<4;++i)
                sum[i]+=DirectX::PackedVector::XMConvertHalfToFloat(row[4*x+i]);
        }
        immediate->Unmap(split.read.Get(),0);
        if(sum[0]<400 || sum[2]<60) return false; // No panels on screen to judge by.
        unchanged=float(sum[1]/sum[0]);changed=float(sum[3]/sum[2]);
        return true;
    }
    ID3D11ShaderResourceView *bareImage=nullptr,*coverImage=nullptr,*pastPlate[2]{};
    void splitInputs(ID3D11ShaderResourceView* bare,ID3D11ShaderResourceView* cover) {bareImage=bare;coverImage=cover;}
    bool prepare(Frame& f,int sharp,bool bare=false) {
        if(filterFailed || !f.texture || !f.view) return false;
        if(!f.filtered) {
            D3D11_TEXTURE2D_DESC desc{};f.texture->GetDesc(&desc);
            desc.BindFlags=D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE;
            ComPtr<ID3D11Texture2D> texture;
            if(FAILED(device->CreateTexture2D(&desc,nullptr,&texture)) ||
               FAILED(device->CreateRenderTargetView(texture.Get(),nullptr,&f.filterTarget)) ||
               FAILED(device->CreateShaderResourceView(texture.Get(),nullptr,&f.filtered))) {
                f.filterTarget.Reset();filterFailed=true;return false;
            }
        }
        const int key=sharp+(bare?1000:0);
        const UnitInfo gone=bare?tipAway:UnitInfo{};
        const auto& was=f.filteredAway;
        if(f.filteredAt!=key || gone.x!=was.x || gone.y!=was.y || gone.dx!=was.dx || gone.dy!=was.dy) {
            f.filteredAway=gone;
            Projection data{};
            data.away[0]=gone.x;data.away[1]=gone.y;data.away[2]=gone.dx;data.away[3]=gone.dy;
            data.surface[0]=float(f.width);data.surface[1]=float(f.height);data.surface[2]=sharp*.01f;
            if(bare) {data.live[2]=2;f.baked.project(data.previous);splitInputs(f.cleanView.Get(),nullptr);}
            pass(data,filter.Get(),f.view.Get(),nullptr,f.filterTarget.Get(),f.width,f.height);
            f.filteredAt=key;
        }
        return true;
    }
    bool initSync() {
        if(sync.failed || sync.ready) return sync.ready;
        D3D11_BUFFER_DESC b{};
        b.ByteWidth=sizeof(SyncData);b.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
        D3D11_TEXTURE2D_DESC t{};
        t.Width=SyncState::checkW;t.Height=SyncState::checkH;
        t.MipLevels=t.ArraySize=t.SampleDesc.Count=1;t.Format=DXGI_FORMAT_R16G16B16A16_FLOAT;
        t.BindFlags=D3D11_BIND_RENDER_TARGET;
        auto r=t;r.BindFlags=0;r.Usage=D3D11_USAGE_STAGING;r.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
        sync.failed=FAILED(device->CreatePixelShader(bvr_sync,sizeof(bvr_sync),nullptr,&sync.eye)) ||
            FAILED(device->CreateVertexShader(bvr_sync_vs,sizeof(bvr_sync_vs),nullptr,&sync.eyeVertex)) ||
            FAILED(device->CreatePixelShader(bvr_check,sizeof(bvr_check),nullptr,&sync.check)) ||
            FAILED(device->CreatePixelShader(bvr_copy_depth,sizeof(bvr_copy_depth),nullptr,&sync.copy)) ||
            FAILED(device->CreatePixelShader(bvr_reach,sizeof(bvr_reach),nullptr,&sync.reach)) ||
            FAILED(device->CreatePixelShader(bvr_spread,sizeof(bvr_spread),nullptr,&sync.spread)) ||
            FAILED(device->CreatePixelShader(bvr_mask,sizeof(bvr_mask),nullptr,&sync.mask)) ||
            FAILED(device->CreateBuffer(&b,nullptr,&sync.buffer)) ||
            FAILED(device->CreateTexture2D(&t,nullptr,&sync.checkImage)) ||
            FAILED(device->CreateTexture2D(&r,nullptr,&sync.checkRead)) ||
            FAILED(device->CreateRenderTargetView(sync.checkImage.Get(),nullptr,&sync.checkTarget));
        return sync.ready=!sync.failed;
    }
    // Copy the borrowed depth view beside its colour image. A pixel pass also
    // converts the 24 and 16 bit layouts and an upside-down buffer.
    bool storeDepth(Frame& f,ID3D11ShaderResourceView* source,bool flip) {
        f.depthReady=false;
        if(!source || !f.valid || !initSync()) return false;
        ComPtr<ID3D11Resource> resource;ComPtr<ID3D11Texture2D> texture;
        source->GetResource(&resource);
        if(!resource || FAILED(resource.As(&texture))) return false;
        D3D11_TEXTURE2D_DESC d{};texture->GetDesc(&d);
        if(d.SampleDesc.Count!=1 || d.ArraySize!=1 || d.Width<64 || d.Height<64) return false;
        if(!f.zTarget || f.zWidth!=d.Width || f.zHeight!=d.Height) {
            f.zTexture.Reset();f.zView.Reset();f.zTarget.Reset();
            d.MipLevels=1;d.Format=DXGI_FORMAT_R32_FLOAT;d.Usage=D3D11_USAGE_DEFAULT;d.CPUAccessFlags=d.MiscFlags=0;
            d.BindFlags=D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE;
            if(FAILED(device->CreateTexture2D(&d,nullptr,&f.zTexture)) ||
               FAILED(device->CreateShaderResourceView(f.zTexture.Get(),nullptr,&f.zView)) ||
               FAILED(device->CreateRenderTargetView(f.zTexture.Get(),nullptr,&f.zTarget))) {
                f.zTarget.Reset();sync.failed=true;return false;
            }
            f.zWidth=d.Width;f.zHeight=d.Height;
        }
        Projection p{};p.surface[3]=flip?1.f:0.f;
        std::copy(sync.lens,sync.lens+4,p.disparity);
        pass(p,sync.copy.Get(),f.view.Get(),source,f.zTarget.Get(),f.zWidth,f.zHeight);
        return f.depthReady=true;
    }
    bool initTrace() {
        auto& l=laser;
        if(l.ready || l.failed) return l.ready;
        D3D11_BUFFER_DESC b{};b.ByteWidth=64;b.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
        D3D11_TEXTURE2D_DESC t{};
        t.Width=t.Height=t.MipLevels=t.ArraySize=t.SampleDesc.Count=1;t.Format=DXGI_FORMAT_R32G32B32A32_FLOAT;
        t.BindFlags=D3D11_BIND_RENDER_TARGET;
        l.failed=FAILED(device->CreatePixelShader(bvr_trace,sizeof(bvr_trace),nullptr,&l.shader)) ||
            FAILED(device->CreateBuffer(&b,nullptr,&l.buffer)) || FAILED(device->CreateTexture2D(&t,nullptr,&l.pixel)) ||
            FAILED(device->CreateRenderTargetView(l.pixel.Get(),nullptr,&l.target));
        t.BindFlags=0;t.Usage=D3D11_USAGE_STAGING;t.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
        for(auto& slot:l.slots) l.failed=l.failed || FAILED(device->CreateTexture2D(&t,nullptr,&slot.read));
        return l.ready=!l.failed;
    }
    // The picture on show together with its own depth and camera.
    const Frame* depthFrame() const {
        const auto& f=frames[sync.drawn];
        return sync.active && f.valid && f.depthReady && f.measured && f.camera.metric()?&f:nullptr;
    }
    // a+b*t: across, up and into the picture, and the distance in game metres.
    bool askLaser(const Frame& f,const float (&a)[4],const float (&b)[4],const TraceState::Ray& ray) {
        if(!initTrace()) return false;
        auto& slot=laser.slots[laser.next];
        if(slot.busy) return false;
        constexpr float first=.12f,last=90.f;
        float data[16]{a[0],a[1],a[2],a[3],b[0],b[1],b[2],b[3],
                       first,last,std::pow(last/first,1/215.f),1,
                       f.camera.za,f.camera.zb,float(f.zWidth),float(f.zHeight)};
        immediate->UpdateSubresource(laser.buffer.Get(),0,nullptr,data,0,0);
        draw->VSSetShader(vertex.Get(),nullptr,0);
        draw->VSSetConstantBuffers(0,1,constants.GetAddressOf());
        draw->PSSetShader(laser.shader.Get(),nullptr,0);
        draw->PSSetConstantBuffers(0,1,laser.buffer.GetAddressOf());
        draw->PSSetShaderResources(1,1,f.zView.GetAddressOf());
        draw->OMSetRenderTargets(1,laser.target.GetAddressOf(),nullptr);
        D3D11_VIEWPORT vp{0,0,1,1,0,1};
        draw->RSSetViewports(1,&vp);
        draw->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        draw->Draw(3,0);
        draw->CopyResource(slot.read.Get(),laser.pixel.Get());
        ComPtr<ID3D11CommandList> list;
        if(FAILED(draw->FinishCommandList(FALSE,&list))) {laser.failed=true;laser.ready=false;return false;}
        immediate->ExecuteCommandList(list.Get(),TRUE);
        slot.ray=ray;slot.busy=true;
        laser.next=(laser.next+1)%4;
        return true;
    }
    // The newest answer that has arrived. Never waits for the GPU.
    bool laserAnswer(float (&out)[4],TraceState::Ray& ray) {
        bool any=false;
        if(!laser.ready) return false;
        for(int i=0;i<4;++i) {
            auto& slot=laser.slots[(laser.next+i)%4];
            if(!slot.busy) continue;
            D3D11_MAPPED_SUBRESOURCE m{};
            const HRESULT hr=immediate->Map(slot.read.Get(),0,D3D11_MAP_READ,D3D11_MAP_FLAG_DO_NOT_WAIT,&m);
            if(hr==DXGI_ERROR_WAS_STILL_DRAWING) break;
            slot.busy=false;
            if(FAILED(hr)) continue;
            memcpy(out,m.pData,sizeof out);
            immediate->Unmap(slot.read.Get(),0);
            ray=slot.ray;any=true;
        }
        return any;
    }
    // Look at the interface now and then. Never waits for the GPU.
    void askPaint(bool wanted,ULONGLONG now) {
        auto& p=paint;
        if(p.busy) {
            D3D11_MAPPED_SUBRESOURCE m{};
            const HRESULT hr=immediate->Map(p.read.Get(),0,D3D11_MAP_READ,D3D11_MAP_FLAG_DO_NOT_WAIT,&m);
            if(hr==DXGI_ERROR_WAS_STILL_DRAWING) return;
            p.busy=false;
            if(SUCCEEDED(hr)) {
                for(int y=0;y<PaintMap::h;++y)
                    memcpy(p.map.cells+y*PaintMap::w,static_cast<const char*>(m.pData)+y*m.RowPitch,PaintMap::w);
                immediate->Unmap(p.read.Get(),0);
                p.map.when=p.asked;p.map.known=true;
            }
        }
        if(now-p.map.when>1000) p.map.known=false;
        if(!wanted || now-p.asked<60 || p.failed || split.failed || !split.ready || !split.coverView[split.now]) return;
        if(!p.ready) {
            D3D11_TEXTURE2D_DESC t{};
            t.Width=PaintMap::w;t.Height=PaintMap::h;t.MipLevels=t.ArraySize=t.SampleDesc.Count=1;t.Format=DXGI_FORMAT_R8_UNORM;
            t.BindFlags=D3D11_BIND_RENDER_TARGET;
            auto r=t;r.BindFlags=0;r.Usage=D3D11_USAGE_STAGING;r.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
            p.failed=FAILED(device->CreatePixelShader(bvr_paint,sizeof(bvr_paint),nullptr,&p.shader)) ||
                FAILED(device->CreateTexture2D(&t,nullptr,&p.image)) || FAILED(device->CreateTexture2D(&r,nullptr,&p.read)) ||
                FAILED(device->CreateRenderTargetView(p.image.Get(),nullptr,&p.target));
            p.ready=!p.failed;
            if(p.failed) return;
        }
        draw->VSSetShader(vertex.Get(),nullptr,0);
        draw->VSSetConstantBuffers(0,1,constants.GetAddressOf());
        draw->PSSetShader(p.shader.Get(),nullptr,0);
        draw->PSSetShaderResources(1,1,split.coverView[split.now].GetAddressOf());
        draw->OMSetRenderTargets(1,p.target.GetAddressOf(),nullptr);
        D3D11_VIEWPORT vp{0,0,float(PaintMap::w),float(PaintMap::h),0,1};
        draw->RSSetViewports(1,&vp);
        draw->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        draw->Draw(3,0);
        draw->CopyResource(p.read.Get(),p.image.Get());
        ComPtr<ID3D11CommandList> list;
        if(FAILED(draw->FinishCommandList(FALSE,&list))) {p.failed=true;return;}
        immediate->ExecuteCommandList(list.Get(),TRUE);
        p.busy=true;p.asked=now;
    }
    // Begin a display update from one new image. baseline points from the left
    // to the right eye in game metres. The other eye needs no draw of its own.
    // reuse: 0 never show an eye's own last image, 1 where it is certain that
    // nothing moved, 2 wherever it still fits the new camera.
    bool beginSync(int side,V baseline,ULONGLONG now,int reuse=1) {
        sync.active=false;
        auto& a=frames[side];
        if(!initSync() || !a.valid || !a.depthReady || !a.measured || !a.camera.metric()) return false;
        const auto& c=a.camera;
        V target=c.pos+baseline*(side?-1.f:1.f),d=target-c.pos;
        SyncData s{};
        s.shift[0]=d.dot(c.right);s.shift[1]=d.dot(c.up);s.shift[2]=d.dot(c.forward);
        float px=.5f*a.width*s.shift[0]/c.tanX,py=.5f*a.height*s.shift[1]/c.tanY;
        s.shift[3]=std::max(1.e-3f,std::sqrt(px*px+py*py));
        s.lens[0]=c.tanX;s.lens[1]=c.tanY;s.lens[2]=c.za;s.lens[3]=c.zb;
        sync.lens[0]=c.za;sync.lens[1]=c.zb;sync.lens[2]=s.shift[3];sync.lens[3]=1;
        s.depth[0]=float(a.zWidth);s.depth[1]=float(a.zHeight);
        s.depth[2]=a.zWidth/16.f;s.depth[3]=a.zHeight/16.f;
        auto link=[&](const Frame& h,float (&rows)[3][4],float (&lens)[4]) {
            const auto& e=h.camera;
            if(!h.valid || !h.measured || !h.depthReady || !e.metric() || std::abs(static_cast<long long>(now-h.when))>120 ||
               h.width!=a.width || h.height!=a.height || h.zWidth!=a.zWidth || h.zHeight!=a.zHeight ||
               std::abs(e.tanX-c.tanX)>.002f*c.tanX || std::abs(e.tanY-c.tanY)>.002f*c.tanY) return;
            V shift=target-e.pos;
            const V axes[]={e.right,e.up,e.forward};
            for(int i=0;i<3;++i) {
                rows[i][0]=axes[i].dot(c.right);rows[i][1]=axes[i].dot(c.up);
                rows[i][2]=axes[i].dot(c.forward);rows[i][3]=axes[i].dot(shift);
            }
            lens[0]=e.za;lens[1]=e.zb;lens[2]=1;
        };
        link(frames[1-side],s.past,s.pastLens);
        link(sync.older,s.prev,s.prevLens);
        s.pastLens[3]=float(reuse);
        UINT cw=(a.zWidth+15)/16,ch=(a.zHeight+15)/16;
        if(cw!=sync.cellW || ch!=sync.cellH) {
            D3D11_TEXTURE2D_DESC t{};
            t.Width=cw;t.Height=ch;t.MipLevels=t.ArraySize=t.SampleDesc.Count=1;t.Format=DXGI_FORMAT_R32G32_FLOAT;
            t.BindFlags=D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE;
            for(int i=0;i<2;++i)
                if(FAILED(device->CreateTexture2D(&t,nullptr,sync.cells[i].ReleaseAndGetAddressOf())) ||
                   FAILED(device->CreateShaderResourceView(sync.cells[i].Get(),nullptr,sync.cellView[i].ReleaseAndGetAddressOf())) ||
                   FAILED(device->CreateRenderTargetView(sync.cells[i].Get(),nullptr,sync.cellTarget[i].ReleaseAndGetAddressOf()))) {
                    sync.failed=true;return false;
                }
            sync.cellW=cw;sync.cellH=ch;
        }
        UINT mw=std::max(1u,a.width/4),mh=std::max(1u,a.height/4);
        if(mw!=sync.maskW || mh!=sync.maskH) {
            D3D11_TEXTURE2D_DESC t{};
            t.Width=mw;t.Height=mh;t.MipLevels=t.ArraySize=t.SampleDesc.Count=1;t.Format=DXGI_FORMAT_R16_FLOAT;
            t.BindFlags=D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE;
            for(int i=0;i<2;++i)
                if(FAILED(device->CreateTexture2D(&t,nullptr,sync.maskImage[i].ReleaseAndGetAddressOf())) ||
                   FAILED(device->CreateShaderResourceView(sync.maskImage[i].Get(),nullptr,sync.maskView[i].ReleaseAndGetAddressOf())) ||
                   FAILED(device->CreateRenderTargetView(sync.maskImage[i].Get(),nullptr,sync.maskTarget[i].ReleaseAndGetAddressOf()))) {
                    sync.failed=true;return false;
                }
            sync.maskW=mw;sync.maskH=mh;sync.maskReady=false;
        }
        immediate->UpdateSubresource(sync.buffer.Get(),0,nullptr,&s,0,0);
        sync.drawn=side;
        bool verify=s.pastLens[2]>0 && !sync.checking && ++sync.sinceCheck>=45;
        // One command list covers the reach map and an occasional check.
        draw->VSSetShader(vertex.Get(),nullptr,0);
        draw->VSSetConstantBuffers(0,1,constants.GetAddressOf());
        draw->PSSetConstantBuffers(0,1,constants.GetAddressOf());
        draw->PSSetConstantBuffers(2,1,sync.buffer.GetAddressOf());
        draw->PSSetSamplers(0,1,sampler.GetAddressOf());
        draw->PSSetShaderResources(1,1,a.zView.GetAddressOf());
        draw->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        Projection blank{};blank.surface[0]=float(a.width);blank.surface[1]=float(a.height);
        a.baked.project(blank.previous);
        draw->UpdateSubresource(constants.Get(),0,nullptr,&blank,0,0);
        auto run=[&](ID3D11PixelShader* shader,ID3D11RenderTargetView* to,UINT w,UINT h) {
            D3D11_VIEWPORT vp{0,0,float(w),float(h),0,1};
            draw->OMSetRenderTargets(1,&to,nullptr);draw->RSSetViewports(1,&vp);
            draw->PSSetShader(shader,nullptr,0);draw->Draw(3,0);
        };
        run(sync.reach.Get(),sync.cellTarget[0].Get(),cw,ch);
        ID3D11RenderTargetView* none=nullptr;draw->OMSetRenderTargets(1,&none,nullptr);
        draw->PSSetShaderResources(4,1,sync.cellView[0].GetAddressOf());
        run(sync.spread.Get(),sync.cellTarget[1].Get(),cw,ch);
        // Not needed while the interface is kept apart.
        if(!noHud && !(splitWanted && hudCapture && hudCapture->locked && a.clean && !split.failed)) {
            auto& h=frames[1-side];
            const float zero[4]{};
            // A panel opened, closed or moved. Treat the area as interface
            // until the battlefield proves itself again on the next images.
            for(int i=0;i<HudRegions::count;++i) {
                auto& was=sync.maskHud.boxes[i];auto& is=a.baked.boxes[i];
                if(std::abs(was.x-is.x)>.01f || std::abs(was.y-is.y)>.01f ||
                   std::abs(was.w-is.w)>.01f || std::abs(was.h-is.h)>.01f) {
                    sync.maskReady=false;sync.maskHud=a.baked;break;
                }
            }
            if(!sync.maskReady) draw->ClearRenderTargetView(sync.maskTarget[sync.maskNow].Get(),zero);
            if(s.pastLens[2]>0) {
                draw->OMSetRenderTargets(1,&none,nullptr);
                ID3D11ShaderResourceView* views[]={sync.cellView[1].Get(),h.view.Get(),h.zView.Get(),sync.maskView[sync.maskNow].Get()};
                draw->PSSetShaderResources(0,1,a.view.GetAddressOf());
                draw->PSSetShaderResources(4,4,views);
                sync.maskNow=1-sync.maskNow;
                run(sync.mask.Get(),sync.maskTarget[sync.maskNow].Get(),mw,mh);
            }
            sync.maskReady=true;
        } else sync.maskReady=false;
        if(verify) {
            draw->OMSetRenderTargets(1,&none,nullptr);
            auto& h=frames[1-side];
            ID3D11ShaderResourceView* views[]={sync.cellView[1].Get(),h.view.Get(),h.zView.Get(),sync.older.view.Get()};
            draw->PSSetShaderResources(0,1,a.view.GetAddressOf());
            draw->PSSetShaderResources(4,4,views);
            run(sync.check.Get(),sync.checkTarget.Get(),SyncState::checkW,SyncState::checkH);
            draw->CopyResource(sync.checkRead.Get(),sync.checkImage.Get());
            sync.checking=true;sync.sinceCheck=0;
        }
        ComPtr<ID3D11CommandList> list;
        if(FAILED(draw->FinishCommandList(FALSE,&list))) {sync.failed=true;return false;}
        immediate->ExecuteCommandList(list.Get(),TRUE);
        return sync.active=true;
    }
    // Judge the depth by the picture, not by assumptions about its format.
    bool readCheck() {
        if(!sync.checking) return false;
        D3D11_MAPPED_SUBRESOURCE m{};
        HRESULT hr=immediate->Map(sync.checkRead.Get(),0,D3D11_MAP_READ,D3D11_MAP_FLAG_DO_NOT_WAIT,&m);
        if(hr==DXGI_ERROR_WAS_STILL_DRAWING) return false;
        sync.checking=false;
        if(FAILED(hr)) return false;
        double sum[4]{};
        for(UINT y=0;y<SyncState::checkH;++y) {
            auto row=reinterpret_cast<const uint16_t*>(static_cast<const char*>(m.pData)+y*m.RowPitch);
            for(UINT x=0;x<SyncState::checkW;++x) for(int i=0;i<4;++i)
                sum[i]+=DirectX::PackedVector::XMConvertHalfToFloat(row[4*x+i]);
        }
        immediate->Unmap(sync.checkRead.Get(),0);
        const double all=SyncState::checkW*SyncState::checkH;
        ++sync.checks;
        sync.hidden=float(sum[2]/all);
        if(sum[3]<all*.02) {sync.rebuiltError=sync.flatError=-1;return true;}
        sync.rebuiltError=float(sum[0]/sum[3]);sync.flatError=float(sum[1]/sum[3]);
        // Ignore scenes with too little parallax to judge either way.
        // Correct depth removes most of the difference. A cleared, mismatched
        // or upside-down buffer leaves it near the unshifted picture.
        const bool worse=sync.rebuiltError>sync.flatError*.9f;
        sync.bad=worse?sync.bad+1:0;
        return true;
    }
    void project(Frame& given,ID3D11RenderTargetView* target,int w,int h,const XrView& eye,Settings settings,int index=0) {
        const bool rebuild=sync.active && settings.paired() && index!=sync.drawn;
        Frame& f=rebuild?frames[sync.drawn]:given;
        f.lens(settings);
        Basis ref=yawBasis(f.axes,settings.reproject && !settings.overview ? f.yaw-viewYaw : 0.f);
        auto p=projection(ref,eye,f.aspect,settings,pointer,float(f.width),float(f.height),eyeOffset[index],depthValid,pairRoll);
        if(sceneLayout && sceneMatrix && settings.shared() && settings.reproject && !settings.overview) {
            auto physical=head(eye.pose.orientation);
            auto oriented=settings.correction.orient(settings.roll==100?physical:
                std::abs(pairRoll)<3.15f?tilt(level(physical.forward),pairRoll*settings.roll*.01f):
                rolled(physical,settings.roll));
            auto put=[&](V v,float* out) {
                V world=battlefield(sceneBase,sceneRig.local(v),settings.sign);
                out[0]=world.x;out[1]=world.y;out[2]=world.z;
            };
            put(oriented.right,p.worldRight);put(oriented.up,p.worldUp);put(oriented.forward,p.worldForward);
            p.worldRight[3]=float(settings.sign);
            p.expected[0]=expected.x;p.expected[1]=expected.y;p.expected[2]=expected.z;
            p.expected[3]=float(sceneLayout);
        }
        tools[0].project(p.cards,settings.controls.locked,movingPanel==0);
        for(int i=1;i<panelCount;i++) tools[i].project(p.sideTools[i-1],settings.controls.locked,movingPanel==i);
        if(groups.valid() && digits.get(device.Get())) {
            p.groups[0]=groups.x;p.groups[1]=groups.y;p.groups[2]=groups.pitch;p.groups[3]=groups.tall;
            // Fade with the unit bar when that option is on.
            p.groupState[0]=float(groupMask);p.groupState[1]=.35f+.61f*std::clamp((barFade-.18f)/.5f,0.f,1.f);
            p.groupState[2]=groupAssign?1.f:0.f;p.groupState[3]=float(groupHot);
        }
        panelImage=liveImage.Get();panelOther=nullptr;
        bool bare=false;
        auto plateOf=[&](int i,Frame& other)->Frame& {return frames[i].valid && splits(frames[i],settings)?frames[i]:other;};
        if(liveImage && settings.liveHud && settings.paired() && !noHud) {
            p.live[0]=1;
            float lit=std::clamp((barFade-.18f)/.5f,0.f,1.f);
            p.live[3]=lit*lit*(3-2*lit);
            // Successive game images alternate between two cameras. Showing
            // the newest one in both eyes makes see-through areas jump. Keep
            // each eye on its own camera. The panels are the same in both.
            auto& mine=frames[index];auto& his=frames[1-index];
            if(sync.active && mine.valid && his.valid && mine.measured && his.measured &&
               mine.width==his.width && mine.height==his.height &&
               std::abs(static_cast<long long>(mine.when-his.when))<=120) {
                panelImage=mine.view.Get();panelOther=sync.maskView[sync.maskNow].Get();p.live[2]=1;
            }
            p.live[1]=onHud(pointer,settings.controls.locked)?1.f:0.f;
            currentHud.project(p.regions);f.baked.project(p.previous);
            // The better way: the battlefield without its interface in 3D,
            // and this eye's own last interface laid flat over it.
            auto& plate=mine.valid && splits(mine,settings)?mine:f;
            if(splits(plate,settings) && splits(f,settings)) {
                updateCover(plate);updateCover(f);
                if(!split.failed) {
                    bare=true;p.live[2]=2;
                    panelImage=plate.view.Get();plate.baked.project(p.regions);plate.baked.project(p.shown,true);
                }
            }
        }
        // Without the separate layer the interface is part of the scene and
        // has to stay exactly over itself.
        hudShown=p.layout[0]=bare?settings.hudScale:1.f;
        hudMoved=bare && currentHud.moved;
        if(hudMoved && pointer.x>=0 && !onTools(pointer,settings.controls.locked) && currentHud.contains(pointer) && paint.map.painted(pointer)) {
            const auto at=currentHud.show(pointer);p.cursor[0]=at.x;p.cursor[1]=at.y;
        }
        overlay.project(p,eye);
        if(tipAway.valid()) {p.away[0]=tipAway.x;p.away[1]=tipAway.y;p.away[2]=tipAway.dx;p.away[3]=tipAway.dy;}
        if(settings.campaign && mapCursor.active) {
            p.mapIcon[0]=mapCursor.hotX;p.mapIcon[1]=mapCursor.hotY;
            p.mapIcon[2]=p.cursor[2]*3.5f;
        }
        if(modelsEnabled && scene.beam) p.cursor[0]=-1;
        // Most Touch frames have no overlays and a native laser. Avoid the
        // legacy cursor, HUD, depth and menu work on every eye pixel.
        bool simple=p.cursor[0]<0 && !p.board[3] && !p.panel[0] && !p.disparity[2] && !p.framing[2];
        bool cleaned=settings.clean && !settings.overview && prepare(f,settings.sharp,bare);
        if(cleaned) {
            // A filtered 4K source only needs one hardware bilinear sample
            // per eye pixel at high output sizes. Keep the four-tap resolve
            // when reducing the image or using the existing quality path.
            p.panel[3]=settings.fastEyes?2.f:1.f;
            p.surface[2]=0;
        }
        if(rebuild) {
            // Match the filtering of all three images or a still scene would
            // look like movement. Each is already cached from its own turn.
            auto& past=frames[1-sync.drawn];
            auto view=[&](Frame& g) {return cleaned && g.valid && prepare(g,settings.sharp,bare && g.clean)?g.filtered.Get():g.view.Get();};
            ID3D11ShaderResourceView* extra[]={sync.cellView[1].Get(),view(past),past.zView.Get(),view(sync.older)};
            if(bare) {splitInputs(plateOf(index,f).cleanView.Get(),split.coverView[split.now].Get());panelOther=coverImage;}
            pass(p,sync.eye.Get(),cleaned?f.filtered.Get():f.view.Get(),f.zView.Get(),target,w,h,&eye,extra);
            return;
        }
        if(bare) {splitInputs(plateOf(index,f).cleanView.Get(),split.coverView[split.now].Get());panelOther=coverImage;}
        pass(p,simple?plain.Get():pixel.Get(),cleaned?f.filtered.Get():f.view.Get(),depthValid?depthView.Get():nullptr,target,w,h,&eye);
    }
    void pass(const Projection& p,ID3D11PixelShader* shader,ID3D11ShaderResourceView* colour,
              ID3D11ShaderResourceView* depth,ID3D11RenderTargetView* target,int w,int h,const XrView* eye=nullptr,
              ID3D11ShaderResourceView* const* extra=nullptr) {
        draw->UpdateSubresource(constants.Get(),0,nullptr,&p,0,0);
        draw->VSSetShader(vertex.Get(),nullptr,0);
        ID3D11Buffer* matrices[]={constants.Get(),p.expected[3]?sceneMatrix.Get():nullptr};
        draw->VSSetConstantBuffers(0,2,matrices);
        draw->PSSetShader(shader,nullptr,0);
        draw->PSSetConstantBuffers(0,1,constants.GetAddressOf());
        draw->PSSetSamplers(0,1,sampler.GetAddressOf());
        ID3D11ShaderResourceView* inputs[]={colour,depth,p.board[3]>0?overlay.srv.Get():nullptr,p.live[0]?panelImage:colour};
        draw->PSSetShaderResources(0,4,inputs);
        if(eye && mapCursor.active) draw->PSSetShaderResources(15,1,mapCursor.view.GetAddressOf());
        if(bareImage) {
            draw->PSSetShaderResources(10,1,&bareImage);
            if(coverImage) draw->PSSetShaderResources(8,1,&coverImage);
            if(pastPlate[0]) draw->PSSetShaderResources(11,2,pastPlate);
        } else if(p.live[2]) draw->PSSetShaderResources(8,1,&panelOther);
        if(p.groups[2]>0) draw->PSSetShaderResources(13,1,digits.srv.GetAddressOf());
        if(p.board[3]>0 && (p.tip[2]>0 || p.away[2]>0)) {
            auto* kept=wheelKept(overlay.crop)?wheelView.Get():nullptr;
            draw->PSSetShaderResources(9,1,&kept);
            auto* text=tips.view();
            draw->PSSetShaderResources(14,1,&text);
        }
        if(extra) {
            draw->PSSetConstantBuffers(2,1,sync.buffer.GetAddressOf());
            draw->PSSetShaderResources(4,4,extra);
            draw->VSSetShader(sync.eyeVertex.Get(),nullptr,0);
            draw->VSSetShaderResources(4,1,extra);
        }
        draw->OMSetRenderTargets(1,&target,nullptr);
        D3D11_VIEWPORT vp{0,0,float(w),float(h),0,1};
        draw->RSSetViewports(1,&vp);
        draw->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        draw->Draw(3,0);
        bareImage=coverImage=pastPlate[0]=pastPlate[1]=nullptr;
        if(eye && modelsEnabled && (scene.handParts || !scene.parts.empty())) {
            ComPtr<ID3D11Resource> resource;
            ComPtr<ID3D11Texture2D> tex;
            target->GetResource(&resource);
            if(SUCCEEDED(resource.As(&tex))) {
                D3D11_TEXTURE2D_DESC d{};tex->GetDesc(&d);
                modelsEnabled=models.draw(device.Get(),draw.Get(),target,scene,*eye,p,d.Width,d.Height,
                                         p.live[0]?panelImage:colour);
            }
        }
        ComPtr<ID3D11CommandList> list;
        check(draw->FinishCommandList(FALSE,&list),"Finish eye draw");
        immediate->ExecuteCommandList(list.Get(),TRUE);
    }
};
}
