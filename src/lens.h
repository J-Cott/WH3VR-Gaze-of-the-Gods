#pragma once
#include "render.h"
#include <cstring>
#include <iterator>

namespace bvr {
// Inspect the scale of a perspective or rigid view-projection transform.
// Accept either matrix storage order. Filter out orthographic and scaled views.
struct Lens {
    float horizontal=0,vertical=0;
    static Lens detect(const float* m,float aspect) {
        for(int transpose=0;transpose<=1;++transpose) {
            auto row=[&](int i) {
                return transpose ? V{m[i],m[i+4],m[i+8]} : V{m[4*i],m[4*i+1],m[4*i+2]};
            };
            V x=row(0),y=row(1),z=row(3);
            if(!(std::abs(z.dot(z)-1)<.002f && std::abs(x.dot(z))<.008f &&
                 std::abs(y.dot(z))<.008f && std::abs(x.dot(y))<.002f)) continue;
            float a=std::sqrt(x.dot(x)), b=std::sqrt(y.dot(y));
            if(a>.15f && a<4 && b>.15f && b<5 && std::abs(b/a-aspect)<.008f)
                return {114.59156f*std::atan(1/a),114.59156f*std::atan(1/b)};
        }
        return {};
    }
};

// Diagnostic only. Inspect a few bound vertex constants on the presenting
// thread. Never replace game buffers, shaders, render targets or draw calls.
struct LensProbe {
    struct Sample {
        ComPtr<ID3D11Buffer> copy;
        UINT size=0,slot=0;
    };
    Sample samples[12];
    int used=0,tries=0,draws=0,requested=0,age=0;
    UINT width=0,height=0;
    void sample(ID3D11DeviceContext* context,ID3D11Device* device) {
        if(used>=12 || ++tries>1600 || draws>=4 || context->GetType()!=D3D11_DEVICE_CONTEXT_IMMEDIATE) return;
        if(draws && tries%71) return;
        UINT n=1;
        D3D11_VIEWPORT vp{};
        context->RSGetViewports(&n,&vp);
        if(!n || vp.Width!=width || vp.Height!=height) return;
        ComPtr<ID3D11DepthStencilView> depth;
        context->OMGetRenderTargets(0,nullptr,&depth);
        if(!depth) return;
        ++draws;
        ID3D11Buffer* buffers[D3D11_COMMONSHADER_CONSTANT_BUFFER_API_SLOT_COUNT]{};
        context->VSGetConstantBuffers(0,UINT(std::size(buffers)),buffers);
        int start=used;
        for(UINT i=0;i<std::size(buffers);++i) if(buffers[i]) {
            ComPtr<ID3D11Buffer> buf;buf.Attach(buffers[i]);
            if(used>=12 || used-start>=6) continue;
            D3D11_BUFFER_DESC d{};
            buf->GetDesc(&d);
            if(d.ByteWidth<64 || d.ByteWidth>65536) continue;
            bool known=false;
            for(int j=0;j<start;++j) if(samples[j].slot==i && samples[j].size==d.ByteWidth) known=true;
            if(known) continue;
            auto& s=samples[used];
            d.BindFlags=d.MiscFlags=d.StructureByteStride=0;
            d.CPUAccessFlags=D3D11_CPU_ACCESS_READ;d.Usage=D3D11_USAGE_STAGING;
            if(FAILED(device->CreateBuffer(&d,nullptr,&s.copy))) continue;
            s.size=d.ByteWidth;s.slot=i;
            context->CopyResource(s.copy.Get(),buf.Get());
            ++used;
        }
    }
    template<class Log> void read(ID3D11DeviceContext* context,const Log& log) {
        int found=0;
        for(int i=0;i<used;++i) {
            auto& s=samples[i];
            D3D11_MAPPED_SUBRESOURCE mem{};
            if(FAILED(context->Map(s.copy.Get(),0,D3D11_MAP_READ,D3D11_MAP_FLAG_DO_NOT_WAIT,&mem))) continue;
            for(UINT k=0;k+64<=s.size && found<10;k+=16) {
                float m[16];
                std::memcpy(m,static_cast<const BYTE*>(mem.pData)+k,sizeof m);
                auto lens=Lens::detect(m,float(width)/height);
                if(lens.horizontal) {
                    log.log("Projection candidate | request %d | H %.2f V %.2f deg | VS slot %u row %u",
                            requested,lens.horizontal,lens.vertical,s.slot,k/16);
                    ++found;k+=48;
                }
            }
            context->Unmap(s.copy.Get(),0);
        }
        log.log("Projection sample | request %d | draws %d | buffers %d | candidates %d",requested,draws,used,found);
        *this={};
    }
};
}
