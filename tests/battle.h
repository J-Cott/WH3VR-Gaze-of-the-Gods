#pragma once
// A small ray-traced battlefield for tests: terrain, blocks at many distances,
// one fast mover and a name plate without depth, drawn through a camera laid
// out like the game's. Nothing here is used by the add-on.
#include "paired.h"
#include <d3dcompiler.h>
#include <cassert>
#include <cstring>
#include <vector>
using namespace bvr;
static const char* world=R"(
cbuffer C:register(b0){float4 pos,r,u,f,lens,misc;}
struct O{float4 c:SV_Target;float z:SV_Depth;};
float4 VS(uint i:SV_VertexID):SV_Position{float2 q=float2((i<<1)&2,i&2);return float4(q*float2(2,-2)+float2(-1,1),0,1);}
#if SEED
// Whole numbers only, so every renderer builds the same scene.
float hash(float2 p){uint2 q=uint2(int2(p))+uint2(SEED*57,SEED*131);uint n=q.x*1597334673u+q.y*812015801u;
 n=(n^(n>>15))*1246822519u;n=(n^(n>>13))*1266489917u;n^=n>>16;return float(n>>8)/16777216.;}
#else
float hash(float2 p){return frac(sin(dot(p,float2(127.1,311.7)))*43758.5453);}
#endif
float noise(float2 p){float2 i=floor(p),t=frac(p);t=t*t*(3-2*t);
 return lerp(lerp(hash(i),hash(i+float2(1,0)),t.x),lerp(hash(i+float2(0,1)),hash(i+1),t.x),t.y);}
bool box(float3 o,float3 d,float3 c,float3 h,inout float t,out float3 n){
 float3 m=1/d,k=abs(m)*h,q=m*(o-c);float3 a=-q-k,b=-q+k;float x=max(max(a.x,a.y),a.z),y=min(min(b.x,b.y),b.z);n=0;
 if(x>y||x<0||x>=t)return false;t=x;n=-sign(d)*step(a.yzx,a.xyz)*step(a.zxy,a.xyz);return true;}
float3 shade(float2 px,out float dist){
 float2 ndc=float2(2,-2)*px/misc.xy+float2(-1,1);
 float3 d=f.xyz+r.xyz*ndc.x*lens.x+u.xyz*ndc.y*lens.y;float3 o=pos.xyz;
 float t=1e5;float3 c=float3(.45,.6,.8);
 if(d.y<0){t=-o.y/d.y;float3 p=o+d*t;float s=t*.004;
  float a=lerp(noise(p.xz*1.3),.5,saturate(s*.6)),b=noise(p.xz*.23);c=lerp(float3(.22,.3,.1),float3(.5,.42,.25),a*.6+b*.4);}
 float3 n,k;
 [loop]for(int i=0;i<26;i++){
  float3 at=float3((i%7-3)*6.+hash(float2(i,3))*3,2,24+i*7+hash(float2(i,9))*4),h=float3(1,2,1);
#if SWAY
  // Soldiers shifting on their feet, every one at its own time.
  at.x+=.35*sin(misc.z*.1+i*1.7);
#endif
  if(i==0){at=float3(-5,30,13);h=float3(.7,.7,.7);}
  if(i==1){at=float3(4+misc.z,29,16);h=float3(1,1,1);}
  if(box(o,d,at,h,t,k)){n=k;float3 p=o+d*t;float2 q=abs(k.x)>.5?p.zy:abs(k.y)>.5?p.xz:p.xy;
   float g=step(.5,frac(q.x*1.2))*.5+step(.5,frac(q.y*1.2))*.5;
   c=lerp(frac(float3(.31,.57,.83)*(i+1)),1,.25*g)*(.55+.45*abs(dot(n,normalize(float3(.4,1,-.6)))));}
 }
 dist=t;return c;}
O PS(float4 p:SV_Position){O o;float z;float3 c=0;
 [loop]for(int y=0;y<AA;y++)[loop]for(int x=0;x<AA;x++)c+=shade(p.xy+(float2(x,y)-(AA-1)*.5)/AA,z);
 if(AA>1) shade(p.xy,z);
 o.c=float4(c/(AA*AA),1);
 // A name plate drawn after the scene, at a unit 60 m away. No depth.
 float3 v=float3(8,18,70)-pos.xyz;float w=dot(v,f.xyz);
 float2 s=float2(dot(v,r.xyz),dot(v,u.xyz))/(w*lens.xy)*float2(.5,-.5)*misc.xy+.5*misc.xy-p.xy;
 if(misc.w>0&&abs(s.x)<46&&abs(s.y)<9)o.c=float4(abs(s.x)>43||abs(s.y)>6?float3(.9,.7,.2):float3(.35,.03,.03),1);
 // A glowing spirit drifting close by. Painted over the scene, no depth.
 if(pos.w>0){float3 g=float3(-2+3*sin(pos.w*2.1),30.5+sin(pos.w*3.3),15)-pos.xyz;float gw=dot(g,f.xyz);
  float2 q=(float2(dot(g,r.xyz),dot(g,u.xyz))/(gw*lens.xy)*float2(.5,-.5)*misc.xy+.5*misc.xy-p.xy)/(misc.y*.055);
  o.c.rgb=lerp(o.c.rgb,float3(.05,.9,.75),.85*(1-smoothstep(.7,1,length(q))));}
 o.z=saturate(lens.z+lens.w/z);return o;}
)";
struct Bench {
    ComPtr<ID3D11Device> d;ComPtr<ID3D11DeviceContext> ctx;
    ComPtr<ID3D11VertexShader> vs;ComPtr<ID3D11PixelShader> ps;ComPtr<ID3D11Buffer> cb;
    ComPtr<ID3D11Texture2D> colour,depth,eye,read;ComPtr<ID3D11RenderTargetView> rtv,out;
    ComPtr<ID3D11DepthStencilView> dsv;ComPtr<ID3D11ShaderResourceView> zv;ComPtr<ID3D11DepthStencilState> always;
    int W,H,EW,EH;float za,zb,tx,ty;bool banner=true;float spirit=0;
    Bench(int w,int h,int ew,int eh,bool reversed=false,bool fast=false,int seed=1,bool sway=false):W(w),H(h),EW(ew),EH(eh) {
        const float n=.7f,fa=3000;
        za=reversed?-n/(fa-n):fa/(fa-n);zb=reversed?n*fa/(fa-n):-n*fa/(fa-n);
        ty=std::tan(78*.00872664626f);tx=ty*W/H;
        check(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,nullptr,0,D3D11_SDK_VERSION,&d,nullptr,&ctx),"device");
        ComPtr<ID3DBlob> a,b,e;
        const auto layout=std::to_string(seed);
        D3D_SHADER_MACRO samples[]={{"AA",fast?"1":"3"},{"SEED",layout.c_str()},{"SWAY",sway?"1":"0"},{}};
        if(FAILED(D3DCompile(world,strlen(world),0,samples,0,"VS","vs_5_0",0,0,&a,&e)) || FAILED(D3DCompile(world,strlen(world),0,samples,0,"PS","ps_5_0",0,0,&b,&e))) {
            puts((char*)e->GetBufferPointer());throw std::runtime_error("scene");
        }
        d->CreateVertexShader(a->GetBufferPointer(),a->GetBufferSize(),0,&vs);d->CreatePixelShader(b->GetBufferPointer(),b->GetBufferSize(),0,&ps);
        D3D11_BUFFER_DESC bd{};bd.ByteWidth=96;bd.BindFlags=D3D11_BIND_CONSTANT_BUFFER;d->CreateBuffer(&bd,0,&cb);
        D3D11_TEXTURE2D_DESC t{};t.Width=W;t.Height=H;t.MipLevels=t.ArraySize=t.SampleDesc.Count=1;
        t.Format=DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;t.BindFlags=D3D11_BIND_RENDER_TARGET;
        check(d->CreateTexture2D(&t,0,&colour),"colour");d->CreateRenderTargetView(colour.Get(),0,&rtv);
        auto z=t;z.Format=DXGI_FORMAT_R32_TYPELESS;z.BindFlags=D3D11_BIND_DEPTH_STENCIL|D3D11_BIND_SHADER_RESOURCE;
        check(d->CreateTexture2D(&z,0,&depth),"depth");
        D3D11_DEPTH_STENCIL_VIEW_DESC dd{};dd.Format=DXGI_FORMAT_D32_FLOAT;dd.ViewDimension=D3D11_DSV_DIMENSION_TEXTURE2D;d->CreateDepthStencilView(depth.Get(),&dd,&dsv);
        D3D11_SHADER_RESOURCE_VIEW_DESC sd{};sd.Format=DXGI_FORMAT_R32_FLOAT;sd.ViewDimension=D3D11_SRV_DIMENSION_TEXTURE2D;sd.Texture2D.MipLevels=1;d->CreateShaderResourceView(depth.Get(),&sd,&zv);
        D3D11_DEPTH_STENCIL_DESC ds{};ds.DepthEnable=1;ds.DepthWriteMask=D3D11_DEPTH_WRITE_MASK_ALL;ds.DepthFunc=D3D11_COMPARISON_ALWAYS;d->CreateDepthStencilState(&ds,&always);
        t.Width=EW;t.Height=EH;check(d->CreateTexture2D(&t,0,&eye),"eye");d->CreateRenderTargetView(eye.Get(),0,&out);
        t.BindFlags=0;t.Usage=D3D11_USAGE_STAGING;t.CPUAccessFlags=D3D11_CPU_ACCESS_READ;d->CreateTexture2D(&t,0,&read);
    }
    Basis axes(V f) {V r=V{f.z,0,-f.x}.unit();return {r,f.cross(r),f};}
    void draw(V p,V f,float move) {
        auto a=axes(f);
        float c[24]={p.x,p.y,p.z,spirit,a.right.x,a.right.y,a.right.z,0,a.up.x,a.up.y,a.up.z,0,f.x,f.y,f.z,0,tx,ty,za,zb,float(W),float(H),move,banner?1.f:0.f};
        ctx->UpdateSubresource(cb.Get(),0,0,c,0,0);
        ctx->VSSetShader(vs.Get(),0,0);ctx->PSSetShader(ps.Get(),0,0);ctx->PSSetConstantBuffers(0,1,cb.GetAddressOf());
        ctx->OMSetRenderTargets(1,rtv.GetAddressOf(),dsv.Get());ctx->OMSetDepthStencilState(always.Get(),0);
        D3D11_VIEWPORT vp{0,0,float(W),float(H),0,1};ctx->RSSetViewports(1,&vp);
        ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);ctx->Draw(3,0);
        ctx->OMSetRenderTargets(0,0,0);
    }
    // Let queued work finish so results never depend on the speed of the PC.
    void settle() {
        ComPtr<ID3D11Query> q;D3D11_QUERY_DESC e{D3D11_QUERY_EVENT,0};check(d->CreateQuery(&e,&q),"fence");
        ctx->End(q.Get());ctx->Flush();
        BOOL done=FALSE;auto until=std::chrono::steady_clock::now()+std::chrono::seconds(20);
        while(ctx->GetData(q.Get(),&done,sizeof done,0)==S_FALSE) {
            if(std::chrono::steady_clock::now()>until) throw std::runtime_error("GPU timeout");
            Sleep(0);
        }
    }
    // The same layout the game keeps in rows 10 to 13 of its scene buffer.
    SceneView::Camera camera(V p,V f) {
        auto a=axes(f);float m[72]{};
        auto row=[&](int i,V v,float s,float o){m[4*i]=v.x*s;m[4*i+1]=v.y*s;m[4*i+2]=v.z*s;m[4*i+3]=-v.dot(p)*s+o;};
        row(10,a.right,1/tx,0);row(11,a.up,1/ty,0);row(12,f,za,zb);row(13,f,1,0);
        SceneView::Camera c;assert(c.read(m,float(W)/H,78) && c.view().metric());
        assert(std::abs(c.za-za)<1e-5f && std::abs(c.zb/zb-1)<2e-3f && std::abs(c.tanX-tx)<1e-4f && std::abs(c.tanY-ty)<1e-4f);
        assert(c.right.dot(a.right)>.99999f && c.up.dot(a.up)>.99999f);
        return c;
    }
    std::vector<BYTE> pixels(const char* save=nullptr) {
        ctx->CopyResource(read.Get(),eye.Get());D3D11_MAPPED_SUBRESOURCE m{};check(ctx->Map(read.Get(),0,D3D11_MAP_READ,0,&m),"read");
        std::vector<BYTE> v(EW*EH*3);
        for(int y=0;y<EH;y++) for(int x=0;x<EW;x++) memcpy(&v[3*(y*EW+x)],(BYTE*)m.pData+y*m.RowPitch+4*x,3);
        ctx->Unmap(read.Get(),0);
        if(save) {FILE* f=fopen(save,"wb");fprintf(f,"P6\n%d %d\n255\n",EW,EH);fwrite(v.data(),1,v.size(),f);fclose(f);}
        return v;
    }
};
struct Error {double mean=0,bad=0;};
static Error compare(const std::vector<BYTE>& a,const std::vector<BYTE>& b,int w,int x0=0,int y0=0,int x1=1<<30,int y1=1<<30) {
    Error e;int h=int(a.size()/3/w);double n=0;
    for(int y=y0;y<std::min(y1,h);y++) for(int x=x0;x<std::min(x1,w);x++) {
        int d=0;for(int c=0;c<3;c++) d=std::max(d,std::abs(a[3*(y*w+x)+c]-b[3*(y*w+x)+c]));
        e.mean+=d;e.bad+=d>24;++n;
    }
    e.mean/=n;e.bad*=100/n;return e;
}
