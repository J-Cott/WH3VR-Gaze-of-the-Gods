#pragma once
#include "lateview.h"

namespace bvr {
// WH3's main scene VS b0 contains a projection, current view-projection
// and another perspective matrix. Keep the buffer paired with its image.
// A delayed, nonblocking readback validates the layout and measures turns.
// Only the GPU's same-frame copy is used for eye rendering.
struct SceneView {
    LateView late;
    static constexpr int slots=5,eyeLag=2;
    // Current WH3 view-projection only. Solve the three plane equations
    // instead of assuming that the projection is centred or jitter-free.
    struct Camera {
        V pos{},forward{},right{},up{};
        float tanX=0,tanY=0,za=0,zb=0;
        SceneCamera view() const {return {pos,forward,right,up,tanX,tanY,za,zb};}
        bool read(const float* data,float aspect,float fov) {
            forward=SceneView::direction(data,10,aspect,fov);
            if(forward.dot(forward)<.99f) return false;
            V x{data[40],data[41],data[42]},y{data[44],data[45],data[46]},z{data[52],data[53],data[54]};
            V yz=y.cross(z);
            float det=x.dot(yz);
            if(std::abs(det)<1.e-6f) return false;
            pos=(yz*data[43]+z.cross(x)*data[47]+x.cross(y)*data[55])*(-1.f/det);
            // Row 2 of the same transform maps distance to the depth buffer.
            // Accept it only if it is a pure scale and offset along forward.
            za=zb=tanX=tanY=0;
            const double d[]={data[48],data[49],data[50],data[51]};
            double scale=d[0]*z.x+d[1]*z.y+d[2]*z.z,offset=d[3]-scale*data[55];
            V rest{float(d[0]-scale*z.x),float(d[1]-scale*z.y),float(d[2]-scale*z.z)};
            float lx=std::sqrt(x.dot(x)),ly=std::sqrt(y.dot(y));
            if(rest.dot(rest)<1.e-6f && std::abs(scale)<1.5 && std::abs(offset)>1.e-4 && std::abs(offset)<1.e4) {
                za=float(scale);zb=float(offset);
                right=(x-z*x.dot(z)).unit();up=(y-z*y.dot(z)).unit();
                tanX=1/lx;tanY=1/ly;
            }
            return pos.dot(pos)<1.e10f;
        }
    } drawn;
    Camera backlog{};
    int drawnSeq=0,backlogSeq=0,lastRead=0,lateReads=0;
    struct Sample {
        ComPtr<ID3D11Buffer> read;
        V expected{},aim{};
        float aspect=0,fov=0;
        UINT bytes=0;
        int sequence=0;
    } samples[slots];
    ComPtr<ID3D11Buffer> snapshot;
    UINT width=0,height=0,bytes=0,sceneWidth=0,sceneHeight=0;
    int seq=0,tries=0,good=0,layout=0,bad=0,missing=0,lastMeasured=0;
    bool copied=false,active=false,stageEarly=false;
    // The campaign map may start its frame with another draw than a battle.
    // Move on through the candidates until one holds a camera.
    static inline int skipDraws=0;
    bool searching=false;
    int passed=0,unread=0,searched=0;
    float dump[72]{};
    bool dumped=false;
    V measured{},candidates[4]{},reference{};
    int mapped=0;
    static V direction(const float* m,int index,float aspect,float fov) {
        int row=index>0?index:-index;
        auto axis=[&](int i) {
            auto p=m+row*4;
            return index>0?V{p[4*i],p[4*i+1],p[4*i+2]}:V{p[i],p[4+i],p[8+i]};
        };
        V x=axis(0),y=axis(1),z=axis(3);
        float t=halfTan(int(fov+.5f));
        if(!(std::abs(z.dot(z)-1)<.002f && std::abs(x.dot(z))<.008f &&
             std::abs(y.dot(z))<.008f && std::abs(x.dot(y))<.003f &&
             std::abs(y.dot(y)*t*t-1)<.015f && std::abs(x.dot(x)*t*t*aspect*aspect-1)<.015f))
            return {};
        return z.unit();
    }
    void arm(UINT w,UINT h,bool paired=false) {
        if(w!=width || h!=height) {*this={};width=w;height=h;}
        tries=0;passed=0;copied=false;active=true;stageEarly=paired;
    }
    void sample(ID3D11DeviceContext* ctx,ID3D11Device* d) {
        if(!active || copied || tries>=1600) return;
        ++tries;
        if(tries>12 && tries%17) return;
        D3D11_VIEWPORT vp{};UINT n=1;
        ctx->RSGetViewports(&n,&vp);
        if(n!=1) return;
        // WH3's Resolution Scale can shrink the scene but retain a full
        // resolution HUD. Exclude shadow maps, reflection slices and tiles.
        bool scaled=vp.Width!=width || vp.Height!=height;
        if(scaled && (!stageEarly || vp.TopLeftX!=0 || vp.TopLeftY!=0 ||
           vp.Width<width*.60f || vp.Height<height*.60f || vp.Width>width || vp.Height>height ||
           std::abs(vp.Width*height-vp.Height*width)>2.f*std::max(width,height))) return;
        ComPtr<ID3D11DepthStencilView> depth;
        ctx->OMGetRenderTargets(0,nullptr,&depth);
        if(!depth) return;
        ComPtr<ID3D11Buffer> source;
        ctx->VSGetConstantBuffers(0,1,&source);
        if(!source) return;
        D3D11_BUFFER_DESC desc{};source->GetDesc(&desc);
        if(scaled && desc.ByteWidth!=LateView::size) return;
        if(desc.ByteWidth<18*16 || desc.ByteWidth>65536) return;
        if(searching && passed++<skipDraws) return;
        if(!snapshot || bytes!=desc.ByteWidth) {
            D3D11_BUFFER_DESC b{};
            b.ByteWidth=desc.ByteWidth;b.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
            if(FAILED(d->CreateBuffer(&b,nullptr,snapshot.ReleaseAndGetAddressOf()))) return;
            bytes=b.ByteWidth;good=layout=bad=0;
        }
        if(!stageEarly && layout==10 && good>=5 && !bad && seq-lastMeasured<6 && bytes==LateView::size &&
           late.apply(ctx,d,source.Get(),float(width)/height)) {
            // Measure the buffer actually bound for the draw, never the CPU target.
            source.Reset();
            ctx->VSGetConstantBuffers(0,1,&source);
            if(!source) return;
            if(source.Get()==late.replacement.Get()) ++late.bound;
        }
        // In Paired mode start the tiny readback at the actual scene draw,
        // before post-processing, HUD and XR work. No GPU snapshot needed.
        if(stageEarly) {
            auto& item=samples[(seq+1)%slots];
            if(!stage(ctx,d,item,source.Get())) return;
        } else ctx->CopyResource(snapshot.Get(),source.Get());
        sceneWidth=UINT(vp.Width);sceneHeight=UINT(vp.Height);
        copied=true;
    }
    bool stage(ID3D11DeviceContext* ctx,ID3D11Device* device,Sample& item,ID3D11Buffer* source) {
        if(!item.read || item.bytes!=bytes) {
            D3D11_BUFFER_DESC desc{};desc.ByteWidth=bytes;desc.Usage=D3D11_USAGE_STAGING;
            desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
            if(FAILED(device->CreateBuffer(&desc,nullptr,item.read.ReleaseAndGetAddressOf()))) return false;
            item.bytes=bytes;
        }
        ctx->CopyResource(item.read.Get(),source);
        return true;
    }
    bool validate(const float* data,const Sample& s) {
        int chosen=0;
        ++mapped;reference=s.expected;
        int c=0;
        for(int idx:{10,-10,14,-14}) candidates[c++]=direction(data,idx,s.aspect,s.fov);
        V best{};
        // Row 5 is usually the lens alone. Reject it even if facing north.
        for(int idx:{10,-10,14,-14}) {
            if(layout && idx!=layout) continue;
            auto f=direction(data,idx,s.aspect,s.fov);
            if(f.dot(s.expected)>.975f && std::abs(f.y)<.9999f &&
               (std::abs(f.x)+std::abs(f.y)>.00001f)) {
                best=f;chosen=idx;break;
            }
        }
        if(!chosen) {
            if(++bad>=3) {layout=good=0;bad=0;}
            return false;
        }
        V error=best-s.aim;
        if(error.dot(error)<1.e-9f) ++late.verified;
        if(!layout) layout=chosen;
        bad=0;good=std::min(12,good+1);measured=best;
        return true;
    }
    bool finish(ID3D11DeviceContext* ctx,ID3D11Device* device,V expected,int fov,bool paired=false) {
        active=false;measured={};++seq;
        drawnSeq=backlogSeq=0;
        // Read the previous frame, retrying an older pending sample first
        // if the GPU was busy. No flush, wait or out-of-order delivery.
        auto inspect=[&](int age) {
            auto& past=samples[(seq+slots-age)%slots];
            if(past.sequence<=0 || past.sequence!=seq-age || !past.read || past.bytes!=bytes ||
               (paired && past.sequence<=lastRead)) return false;
            D3D11_MAPPED_SUBRESOURCE map{};
            if(FAILED(ctx->Map(past.read.Get(),0,D3D11_MAP_READ,D3D11_MAP_FLAG_DO_NOT_WAIT,&map))) {
                if(paired) ++lateReads;
                return false;
            }
            auto data=static_cast<const float*>(map.pData);
            if(paired) {
                lastRead=past.sequence;
                if(drawn.read(data,past.aspect,past.fov)) {
                    drawnSeq=past.sequence;
                    measured=drawn.forward;
                    unread=0;
                } else if(searching) {
                    memcpy(dump,data,sizeof dump);dumped=true;
                    if(++unread>=12) {unread=0;++searched;skipDraws=(skipDraws+1)%24;}
                }
            } else if(validate(data,past)) lastMeasured=seq;
            ctx->Unmap(past.read.Get(),0);
            return true;
        };
        if(!paired) inspect(3);
        else {
            // Drain both slots if a one-off GPU delay has cleared. Otherwise
            // a single busy frame would add one frame of lag for the session.
            if(inspect(eyeLag) && drawnSeq) {
                backlog=drawn;backlogSeq=drawnSeq;
                drawnSeq=0;
            }
            inspect(1);
            if(!drawnSeq && backlogSeq) {
                drawn=backlog;drawnSeq=backlogSeq;backlogSeq=0;
                measured=drawn.forward;
            }
        }
        auto& item=samples[seq%slots];item.sequence=0;
        if(!copied || !snapshot || expected.dot(expected)<.99f) {
            if(++missing>=4) good=layout=0;
            return false;
        }
        missing=0;
        if(!stageEarly && !stage(ctx,device,item,snapshot.Get())) return false;
        item.aim=late.frames && late.slope>0?late.aim:V{};
        item.expected=expected;item.aspect=float(width)/height;item.fov=float(fov);item.sequence=seq;
        return good>=5 && !bad && seq-lastMeasured<6;
    }
};
}
