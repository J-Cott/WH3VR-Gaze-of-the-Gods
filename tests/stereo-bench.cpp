// Optional offscreen D3D11 benchmark. No game, headset, streaming or window.
// Draw a procedural 3D scene with alternating eye positions at 4K. Run the
// production capture, filtering and both eye projections once per source view.
#include "render.h"
#include <d3dcompiler.h>
#include <chrono>
#include <vector>
using namespace bvr;
static const char* scene=R"(
cbuffer Eye : register(b0) {float4 eye;}
struct Vertex {float4 p:SV_Position;float3 color:COLOR;};
Vertex VS(uint i:SV_VertexID,uint n:SV_InstanceID) {
    static const float2 quad[6]={float2(0,0),float2(0,1),float2(1,1),float2(0,0),float2(1,1),float2(1,0)};
    float depth=3+(n%13)*.23;
    float2 pos=(quad[i]+float2(n%64,n/64)-float2(32,18))/float2(32,18)*6;
    Vertex v;
    v.p=float4(pos-eye.xy,depth-.1,depth);
    v.color=frac(n*float3(.041,.027,.071))*(.5+.5*quad[i].x);
    return v;
}
float4 PS(Vertex v):SV_Target {return float4(v.color,1);}
)";
int main() try {
    ComPtr<ID3D11Device> d;
    ComPtr<ID3D11DeviceContext> ctx;
    check(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_HARDWARE,nullptr,0,nullptr,0,D3D11_SDK_VERSION,
                           &d,nullptr,&ctx),"Hardware D3D11");
    ComPtr<IDXGIDevice> dx;ComPtr<IDXGIAdapter> adapter;
    check(d.As(&dx),"DXGI");check(dx->GetAdapter(&adapter),"Adapter");
    DXGI_ADAPTER_DESC desc{};adapter->GetDesc(&desc);
    printf("Offscreen GPU only on %ls. No WH3 or XR runtime.\n",desc.Description);
    Renderer r;r.init(d.Get());
    auto compile=[](const char* entry,const char* target) {
        ComPtr<ID3DBlob> code,err;
        auto hr=D3DCompile(scene,strlen(scene),nullptr,nullptr,nullptr,entry,target,0,0,&code,&err);
        if(err) puts((const char*)err->GetBufferPointer());
        check(hr,entry);return code;
    };
    auto a=compile("VS","vs_5_0"),b=compile("PS","ps_5_0");
    ComPtr<ID3D11VertexShader> vs;ComPtr<ID3D11PixelShader> ps;
    check(d->CreateVertexShader(a->GetBufferPointer(),a->GetBufferSize(),nullptr,&vs),"VS");
    check(d->CreatePixelShader(b->GetBufferPointer(),b->GetBufferSize(),nullptr,&ps),"PS");
    ComPtr<ID3D11Buffer> pose;
    D3D11_BUFFER_DESC bd{};bd.BindFlags=D3D11_BIND_CONSTANT_BUFFER;bd.ByteWidth=16;
    check(d->CreateBuffer(&bd,nullptr,&pose),"eye buffer");
    auto texture=[&](int w,int h,ComPtr<ID3D11Texture2D>& tex) {
        D3D11_TEXTURE2D_DESC t{};t.Width=w;t.Height=h;t.ArraySize=t.MipLevels=t.SampleDesc.Count=1;
        t.Format=DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;t.BindFlags=D3D11_BIND_RENDER_TARGET;
        check(d->CreateTexture2D(&t,nullptr,&tex),"texture");
        ComPtr<ID3D11RenderTargetView> result;
        check(d->CreateRenderTargetView(tex.Get(),nullptr,&result),"RTV");return result;
    };
    ComPtr<ID3D11Texture2D> input,output[2];auto source=texture(3840,2160,input);
    // The scene writes clip z = distance - .1, as a real depth buffer would.
    ComPtr<ID3D11Texture2D> zmap;ComPtr<ID3D11DepthStencilView> dsv;ComPtr<ID3D11ShaderResourceView> zview;
    {
        D3D11_TEXTURE2D_DESC t{};t.Width=3840;t.Height=2160;t.ArraySize=t.MipLevels=t.SampleDesc.Count=1;
        t.Format=DXGI_FORMAT_R32_TYPELESS;t.BindFlags=D3D11_BIND_DEPTH_STENCIL|D3D11_BIND_SHADER_RESOURCE;
        check(d->CreateTexture2D(&t,nullptr,&zmap),"depth");
        D3D11_DEPTH_STENCIL_VIEW_DESC z{};z.Format=DXGI_FORMAT_D32_FLOAT;z.ViewDimension=D3D11_DSV_DIMENSION_TEXTURE2D;
        check(d->CreateDepthStencilView(zmap.Get(),&z,&dsv),"DSV");
        D3D11_SHADER_RESOURCE_VIEW_DESC s{};s.Format=DXGI_FORMAT_R32_FLOAT;s.ViewDimension=D3D11_SRV_DIMENSION_TEXTURE2D;s.Texture2D.MipLevels=1;
        check(d->CreateShaderResourceView(zmap.Get(),&s,&zview),"depth SRV");
    }
    auto left=texture(3072,3264,output[0]),right=texture(3072,3264,output[1]);
    auto query=[&](D3D11_QUERY type) {
        ComPtr<ID3D11Query> q;D3D11_QUERY_DESC desc{type,0};
        check(d->CreateQuery(&desc,&q),"query");return q;
    };
    auto result=[&](ID3D11Query* q,auto& out) {
        auto until=GetTickCount64()+2500;
        HRESULT hr;
        while((hr=ctx->GetData(q,&out,sizeof(out),0))==S_FALSE) {
            if(GetTickCount64()>=until) throw std::runtime_error("GPU timeout");
            Sleep(1);
        }
        check(hr,"query read");
    };
    auto range=query(D3D11_QUERY_TIMESTAMP_DISJOINT);
    constexpr int n=48;
    ComPtr<ID3D11Query> stamps[n][3];
    for(auto& frame:stamps) for(auto& s:frame) s=query(D3D11_QUERY_TIMESTAMP);
    Settings cfg;cfg.read(L".\\mod\\settings.ini");cfg.stereo=3;
    XrView eyes[2]{};
    for(int i=0;i<2;++i) {
        eyes[i].pose.orientation.w=1;eyes[i].pose.position.x=i?.03125f:-.03125f;
        eyes[i].fov={-.88f,.88f,.91f,-.91f};
    }
    auto axes=centre(eyes).axes;
    r.currentHud.boxes[0]={.28f,.78f,.42f,.16f};
    r.currentHud.boxes[1]={.17f,.64f,.08f,.16f};
    r.currentHud.boxes[2]={.69f,.65f,.08f,.16f};
    r.currentHud.boxes[3]={.12f,.14f,.12f,.41f};
    r.currentHud.boxes[4]={.86f,.05f,.12f,.21f};
    D3D11_VIEWPORT vp{0,0,3840,2160,0,1};
    ctx->VSSetConstantBuffers(0,1,pose.GetAddressOf());
    ctx->VSSetShader(vs.Get(),nullptr,0);ctx->PSSetShader(ps.Get(),nullptr,0);
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ctx->RSSetViewports(1,&vp);
    for(int sync:{0,1}) for(int scale:{100,85,75,100}) {
        r.sync.active=false;
        ctx->Begin(range.Get());
        for(int i=0;i<n;++i) {
            int j=i%2;
            float p[]={eyes[j].pose.position.x+.001f*(i/2),0,0,0};
            ctx->End(stamps[i][0].Get());
            ctx->UpdateSubresource(pose.Get(),0,nullptr,p,0,0);
            ctx->ClearDepthStencilView(dsv.Get(),D3D11_CLEAR_DEPTH,1,0);
            ctx->OMSetRenderTargets(1,source.GetAddressOf(),dsv.Get());
            ctx->DrawInstanced(6,64*36,0,0);
            ctx->OMSetRenderTargets(0,nullptr,nullptr);
            ctx->End(stamps[i][1].Get());
            if(sync) {
                std::swap(r.sync.older,r.frames[j]);
                r.capture(j,input.Get(),axes);
                auto& f=r.frames[j];
                f.camera={{p[0],0,0},{0,0,1},{1,0,0},{0,1,0},1,1,1,-.1f};f.measured=true;f.when=1000+i*11;
                r.storeDepth(f,zview.Get(),false);
                r.beginSync(j,{.0625f,0,0},f.when);r.readCheck();
            } else r.capture(j,input.Get(),axes);
            r.liveImage=r.frames[j].view;
            if(i) for(int eye=0;eye<2;++eye)
                r.project(r.frames[eye],eye?right.Get():left.Get(),3072*scale/100,3264*scale/100,eyes[eye],cfg,eye);
            ctx->End(stamps[i][2].Get());
        }
        ctx->End(range.Get());
        D3D11_QUERY_DATA_TIMESTAMP_DISJOINT clock{};result(range.Get(),clock);
        if(clock.Disjoint || !clock.Frequency) {puts("Clock changed, sample discarded");continue;}
        double sceneMs=0,modMs=0;std::vector<double> values;
        for(int i=8;i<n;++i) {
            UINT64 t[3];for(int j=0;j<3;++j) result(stamps[i][j].Get(),t[j]);
            sceneMs+=(t[1]-t[0])*1000./clock.Frequency;
            values.push_back((t[2]-t[1])*1000./clock.Frequency);
            modMs+=values.back();
        }
        std::sort(values.begin(),values.end());
        printf("%s | %d%% eye | synthetic draw %.3f ms | mod capture + filter + two eyes %.3f ms | p95 %.3f ms\n",
            sync?"both eyes every frame":"alternating eyes     ",scale,sceneMs/values.size(),modMs/values.size(),values[37]);
    }
    return 0;
} catch(const std::exception& e) {puts(e.what());return 1;}
