#pragma once
#include <windows.h>
#include <d3d11.h>
#include <wrl/client.h>
#include <atomic>
#include <mutex>
#include <utility>

namespace bvr {
// The game finishes its 3D picture first and paints the interface over it in
// the same 8-bit image. Copy that image just before the first interface draw.
// With a clean battlefield and the final image side by side, the headset can
// place the battlefield in stereo and lay the interface over it with its real
// transparency. Nothing here changes what the game draws.
//
// Which draw starts the interface is not documented, so try the likely ones
// and let the renderer judge each by its picture.
struct HudCapture {
    using Texture=Microsoft::WRL::ComPtr<ID3D11Texture2D>;
    using View=Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>;
    static inline std::atomic<bool> watching{false};
    std::mutex lock;
    D3D11_TEXTURE2D_DESC wanted{};     // Final image, as the add-on stores it
    Texture copy;View view;
    bool ready=false,allocated=true,captured=false;
    int starved=0;
    struct Slot {ID3D11Resource* target=nullptr;int draws=0;} slots[6]{};
    int count=0,lastCount=0;
    // Search state. Each candidate is one target counted from the last, and a
    // number of draws to let through first.
    static constexpr int skips[]={0,1,2,3,4,6,9,14};
    static constexpr int targets=3,choices=8*targets;
    int choice=0,settle=0,good=0,bad=0;
    bool locked=false;
    ULONGLONG restUntil=0,rest=8000;
    float same=0,different=0;
    int skip() const {return skips[choice/targets];}
    int slot() const {return lastCount-1-choice%targets;}
    static int family(DXGI_FORMAT f) {
        switch(f) {
            case DXGI_FORMAT_R8G8B8A8_TYPELESS:case DXGI_FORMAT_R8G8B8A8_UNORM:case DXGI_FORMAT_R8G8B8A8_UNORM_SRGB:return 1;
            case DXGI_FORMAT_B8G8R8A8_TYPELESS:case DXGI_FORMAT_B8G8R8A8_UNORM:case DXGI_FORMAT_B8G8R8A8_UNORM_SRGB:return 2;
            default:return 0;
        }
    }
    bool matches(ID3D11RenderTargetView* target,Microsoft::WRL::ComPtr<ID3D11Resource>& resource) const {
        target->GetResource(&resource);
        Microsoft::WRL::ComPtr<ID3D11Texture2D> t;
        if(!resource || FAILED(resource.As(&t))) return false;
        D3D11_TEXTURE2D_DESC d{};t->GetDesc(&d);
        return d.Width==wanted.Width && d.Height==wanted.Height && d.SampleDesc.Count==1 &&
               d.ArraySize==1 && d.MipLevels==1 && family(d.Format) && family(d.Format)==family(wanted.Format);
    }
    // One command list is only recorded by one thread at a time.
    struct Bound {const void* list=nullptr;bool wanted=false;};
    static Bound& bound() {static thread_local Bound b;return b;}
    void bind(const void* list,ID3D11RenderTargetView* target) {
        auto& b=bound();b.list=list;b.wanted=false;
        if(!watching.load(std::memory_order_relaxed) || !target) return;
        Microsoft::WRL::ComPtr<ID3D11Resource> resource;
        std::lock_guard<std::mutex> guard(lock);
        b.wanted=matches(target,resource);
    }
    void draw(const void* list,ID3D11DeviceContext* context,uint64_t vertices) {
        auto& b=bound();
        if(!b.wanted || b.list!=list || !watching.load(std::memory_order_relaxed) || !context) return;
        // A single opaque quad or triangle is a full-screen pass that still
        // belongs to the 3D picture.
        if(vertices<=6) {
            Microsoft::WRL::ComPtr<ID3D11BlendState> state;FLOAT factor[4];UINT mask;
            context->OMGetBlendState(&state,factor,&mask);
            D3D11_BLEND_DESC d{};
            if(state) state->GetDesc(&d);
            if(!state || !d.RenderTarget[0].BlendEnable) return;
        }
        Microsoft::WRL::ComPtr<ID3D11RenderTargetView> target;
        context->OMGetRenderTargets(1,&target,nullptr);
        if(!target) return;
        Microsoft::WRL::ComPtr<ID3D11Resource> resource;
        std::lock_guard<std::mutex> guard(lock);
        if(!matches(target.Get(),resource)) return;
        int i=0;
        while(i<count && slots[i].target!=resource.Get()) ++i;
        if(i==count) {
            if(count==6) return;
            slots[count++]={resource.Get(),0};
        }
        const int drawn=slots[i].draws++;
        // Nothing more to learn from this target until the game binds it again.
        if(drawn>=skip()) b.wanted=false;
        if(drawn!=skip() || i!=slot() || !allocated) return;
        if(!copy) {
            Microsoft::WRL::ComPtr<ID3D11Device> device;context->GetDevice(&device);
            if(FAILED(device->CreateTexture2D(&wanted,nullptr,&copy)) ||
               FAILED(device->CreateShaderResourceView(copy.Get(),nullptr,&view))) {copy.Reset();allocated=false;return;}
        }
        context->CopyResource(copy.Get(),resource.Get());
        ready=captured=true;
    }
    // Give the copy to the frame of the same game image. Exchange the textures
    // instead of copying a second time.
    bool take(Texture& into,View& intoView,const D3D11_TEXTURE2D_DESC& stored) {
        std::lock_guard<std::mutex> guard(lock);
        if(!ready || !copy) return false;
        D3D11_TEXTURE2D_DESC d{};copy->GetDesc(&d);
        if(d.Width!=stored.Width || d.Height!=stored.Height || d.Format!=stored.Format) return false;
        if(into) {
            into->GetDesc(&d);
            if(d.Width!=stored.Width || d.Height!=stored.Height || d.Format!=stored.Format) {into.Reset();intoView.Reset();}
        }
        std::swap(into,copy);std::swap(intoView,view);
        ready=false;
        return true;
    }
    // Called once per game image after it has been used.
    // Returns -2 after a round in which no candidate fitted.
    int next(const D3D11_TEXTURE2D_DESC* stored,bool on,ULONGLONG now=0) {
        std::lock_guard<std::mutex> guard(lock);
        int result=0;
        if(watching.load() && on && !locked && now>=restUntil) {
            // This target or draw does not exist in the game's frame.
            starved=captured?0:starved+1;
            if(starved>8) {starved=0;result=advance(now);}
        }
        captured=false;
        lastCount=count;
        for(int i=0;i<count;++i) slots[i]={};
        count=0;ready=false;
        if(stored && (stored->Width!=wanted.Width || stored->Height!=wanted.Height || stored->Format!=wanted.Format)) {
            wanted=*stored;copy.Reset();view.Reset();allocated=true;
            choice=good=bad=settle=0;locked=false;
        }
        watching.store(on && wanted.Width>0 && (locked || now>=restUntil));
        return result;
    }
    // The textures belong to the device of the current session.
    void release() {
        watching.store(false);
        std::lock_guard<std::mutex> guard(lock);
        copy.Reset();view.Reset();wanted={};ready=captured=locked=false;
        count=lastCount=choice=good=bad=settle=starved=0;restUntil=0;rest=8000;
    }
    // same: share of the battlefield that the interface left alone.
    // different: share of the known panels that changed after the copy.
    // Returns 1 when newly found, -1 when lost, -2 after a fruitless round.
    int judge(float unchanged,float changed,ULONGLONG now) {
        if(settle>0) {--settle;return 0;}
        same=unchanged;different=changed;
        const bool fits=unchanged>.72f && changed>.05f;
        if(fits) {
            bad=0;
            if(!locked && ++good>=2) {locked=true;rest=8000;return 1;}
            return 0;
        }
        good=0;
        if(locked) {
            if(++bad<4) return 0;
            locked=false;bad=0;choice=0;settle=2;
            return -1;
        }
        return advance(now);
    }
    int advance(ULONGLONG now) {
        settle=2;good=0;
        if(++choice<choices) return 0;
        choice=0;restUntil=now+rest;rest=rest<60000?rest*2:rest;
        return -2;
    }
};
}
