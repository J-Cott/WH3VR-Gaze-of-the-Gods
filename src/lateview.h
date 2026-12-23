#pragma once
#include "render.h"
#include "late.h"

namespace bvr {
// Make a private scene constant buffer for the next render. Never write back
// to the game's buffer. Restore only bindings which still reference our copy.
struct LateView {
    static constexpr UINT size=1056;
    ComPtr<ID3D11ComputeShader> shader;
    ComPtr<ID3D11Buffer> source,replacement,params,output;
    ComPtr<ID3D11UnorderedAccessView> uav;
    ComPtr<ID3D11DeviceContext> commands;
    V aim{};
    float slope=0;
    bool failed=false;
    int frames=0,bound=0,verified=0;
    bool init(ID3D11Device* d) {
        if(failed) return false;
        if(shader) return true;
        failed=true;
        if(FAILED(d->CreateDeferredContext(0,&commands))) return false;
        D3D11_BUFFER_DESC b{};
        b.ByteWidth=size;b.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
        if(FAILED(d->CreateBuffer(&b,nullptr,&replacement))) return false;
        b.ByteWidth=32;
        if(FAILED(d->CreateBuffer(&b,nullptr,&params))) return false;
        b.ByteWidth=size;b.BindFlags=D3D11_BIND_UNORDERED_ACCESS;
        if(FAILED(d->CreateBuffer(&b,nullptr,&output))) return false;
        D3D11_UNORDERED_ACCESS_VIEW_DESC view{};
        view.Format=DXGI_FORMAT_R32G32B32A32_FLOAT;view.ViewDimension=D3D11_UAV_DIMENSION_BUFFER;
        view.Buffer.NumElements=size/16;
        if(FAILED(d->CreateUnorderedAccessView(output.Get(),&view,&uav))) return false;
        if(FAILED(d->CreateComputeShader(bvr_late,sizeof(bvr_late),nullptr,&shader))) return false;
        failed=false;
        return true;
    }
    void swapMatching(ID3D11DeviceContext* ctx,ID3D11Buffer* from,ID3D11Buffer* to) {
        if(!from || !to) return;
        auto swap=[&](auto get,auto set) {
            ComPtr<ID3D11Buffer> current;
            (ctx->*get)(0,1,&current);
            if(current.Get()==from) (ctx->*set)(0,1,&to);
        };
        swap(&ID3D11DeviceContext::VSGetConstantBuffers,&ID3D11DeviceContext::VSSetConstantBuffers);
        swap(&ID3D11DeviceContext::PSGetConstantBuffers,&ID3D11DeviceContext::PSSetConstantBuffers);
        swap(&ID3D11DeviceContext::GSGetConstantBuffers,&ID3D11DeviceContext::GSSetConstantBuffers);
        swap(&ID3D11DeviceContext::HSGetConstantBuffers,&ID3D11DeviceContext::HSSetConstantBuffers);
        swap(&ID3D11DeviceContext::DSGetConstantBuffers,&ID3D11DeviceContext::DSSetConstantBuffers);
    }
    void restore(ID3D11DeviceContext* ctx) {
        if(source) swapMatching(ctx,replacement.Get(),source.Get());
        source.Reset();
    }
    bool apply(ID3D11DeviceContext* ctx,ID3D11Device* d,ID3D11Buffer* original,float aspect) {
        if(source || slope<=0 || aim.dot(aim)<.99f || !init(d)) return false;
        float data[8]={aim.x,aim.y,aim.z,0,slope*aspect,slope,0,0};
        commands->UpdateSubresource(params.Get(),0,nullptr,data,0,0);
        commands->CSSetShader(shader.Get(),nullptr,0);
        ID3D11Buffer* cb[]={original,params.Get()};
        commands->CSSetConstantBuffers(0,2,cb);
        commands->CSSetUnorderedAccessViews(0,1,uav.GetAddressOf(),nullptr);
        commands->Dispatch(1,1,1);
        ID3D11UnorderedAccessView* none=nullptr;
        commands->CSSetUnorderedAccessViews(0,1,&none,nullptr);
        commands->CopyResource(replacement.Get(),output.Get());
        ComPtr<ID3D11CommandList> list;
        if(FAILED(commands->FinishCommandList(FALSE,&list))) {failed=true;return false;}
        ctx->ExecuteCommandList(list.Get(),TRUE);
        source=original;
        swapMatching(ctx,original,replacement.Get());
        ++frames;
        return true;
    }
};
}
