#pragma once
#include "camera.h"
#include "meshes.h"
#include <vector>

namespace bvr {
// Draw the controller models into the controls page of the menu. A small
// software renderer, run once per side and then kept.
struct ControllerPicture {
    static constexpr int width=172,height=318;
    enum Spot {Stick,Upper,Lower,System,Trigger,Grip,Spots};
    struct Pixel {float r=0,g=0,b=0,a=0;};
    std::vector<Pixel> pixels;
    float spots[Spots][2]{};
    static const ControllerPicture& get(bool right) {
        static const ControllerPicture pictures[2]={ControllerPicture(false),ControllerPicture(true)};
        return pictures[right];
    }
    explicit ControllerPicture(bool right,V look=V{.75f,.55f,-.55f},float lean=-.55f) {
        const auto* vertices=reinterpret_cast<const unsigned char*>(right?rightVertices:leftVertices);
        const auto* indices=reinterpret_cast<const uint16_t*>(right?rightIndices:leftIndices);
        const auto& ranges=right?rightRanges:leftRanges;
        const auto* marks=reinterpret_cast<const unsigned char*>(right?rightMarks:leftMarks);
        constexpr int S=3,W=width*S,H=height*S;
        // Face on, turned far enough to show the trigger and grip as well.
        const float side=right?-1.f:1.f;
        look.x*=side;
        V f=look.unit(),r=V{lean*side,-.66f,-.72f}.cross(f).unit(),u=f.cross(r);
        struct Seen {float x,y,z;V n;float shade,s,t;int part;};
        auto read=[&](int i) {
            const unsigned char* p=vertices+16*i;
            int16_t q[3],uv[2];uint16_t part;memcpy(q,p,6);memcpy(&part,p+6,2);memcpy(uv,p+12,4);
            V v{q[0]/131068.f,q[1]/131068.f,q[2]/131068.f};
            V n{float(int8_t(p[8])),float(int8_t(p[9])),float(int8_t(p[10]))};
            n=n.unit();
            return Seen{v.dot(r),v.dot(u),v.dot(f),{n.dot(r),n.dot(u),n.dot(f)},p[11]/255.f,uv[0]/8192.f,uv[1]/8192.f,int(part)};
        };
        const int total=ranges[5][0]+ranges[5][1];
        float lo[2]={1e9f,1e9f},hi[2]={-1e9f,-1e9f};
        for(int i=0;i<total;i++) {
            auto s=read(indices[i]);
            lo[0]=std::min(lo[0],s.x);hi[0]=std::max(hi[0],s.x);lo[1]=std::min(lo[1],s.y);hi[1]=std::max(hi[1],s.y);
        }
        const float scale=std::min((W-10)/(hi[0]-lo[0]),(H-10)/(hi[1]-lo[1]));
        const float ox=W*.5f-(lo[0]+hi[0])*.5f*scale,oy=H*.5f+(lo[1]+hi[1])*.5f*scale;
        std::vector<float> depth(W*H,-1e9f);std::vector<Pixel> fine(W*H);
        const V key=V{-.35f,.42f,.84f}.unit();
        std::vector<signed char> owner(W*H,-1);
        double sum[Spots][3]{};
        const signed char spotOf[6]={-1,Lower,Upper,Grip,Trigger,Stick};
        for(int i=0;i+2<total;i+=3) {
            Seen t[3]={read(indices[i]),read(indices[i+1]),read(indices[i+2])};
            float x[3],y[3];
            for(int k=0;k<3;k++) {x[k]=ox+t[k].x*scale;y[k]=oy-t[k].y*scale;}
            const float area=(x[1]-x[0])*(y[2]-y[0])-(x[2]-x[0])*(y[1]-y[0]);
            // The system button is moulded into the face, around its sign.
            const float su=(t[0].s+t[1].s+t[2].s)/3,sv=(t[0].t+t[1].t+t[2].t)/3;
            const bool system=!t[0].part && t[0].shade<.5f && std::abs(su-.16f)<.13f && std::abs(sv-.5f)<.55f;
            const signed char spot=system?System:spotOf[t[0].part];
            if(std::abs(area)<1e-4f) continue;
            const int x0=std::max(0,int(std::min({x[0],x[1],x[2]}))),x1=std::min(W-1,int(std::max({x[0],x[1],x[2]}))+1);
            const int y0=std::max(0,int(std::min({y[0],y[1],y[2]}))),y1=std::min(H-1,int(std::max({y[0],y[1],y[2]}))+1);
            for(int py=y0;py<=y1;py++) for(int px=x0;px<=x1;px++) {
                const float gx=px+.5f,gy=py+.5f;
                float b=((gx-x[0])*(y[2]-y[0])-(x[2]-x[0])*(gy-y[0]))/area,c=((x[1]-x[0])*(gy-y[0])-(gx-x[0])*(y[1]-y[0]))/area,a=1-b-c;
                if(a<-1e-4f || b<-1e-4f || c<-1e-4f) continue;
                const float z=a*t[0].z+b*t[1].z+c*t[2].z;
                if(z<=depth[py*W+px]) continue;
                depth[py*W+px]=z;owner[py*W+px]=spot;
                V n=(t[0].n*a+t[1].n*b+t[2].n*c).unit();if(n.z<0) n=n*-1;
                V base=t[0].shade>.5f?V{.80f,.81f,.83f}:V{.17f,.17f,.185f};
                const V blue{.50f,.76f,.93f},teal{.20f,.86f,.76f};
                if(t[0].part || system) base=t[0].part==3 && !right?teal:blue;
                const float mu=a*t[0].s+b*t[1].s+c*t[2].s,mv=a*t[0].t+b*t[1].t+c*t[2].t;
                if(t[0].shade<.5f && mu>0 && mv>0 && mu<1 && mv<1) {
                    float ink=marks[int(mv*(markHeight-1)+.5f)*markWidth+int(mu*(markWidth-1)+.5f)]/255.f;
                    base=base*(1-ink)+V{.04f,.06f,.10f}*ink;
                }
                const float light=.42f+.62f*std::clamp(n.dot(key)*.9f+.1f,0.f,1.f);
                const float shine=std::pow(std::max(0.f,n.dot((key+V{0,0,1}).unit())),26.f)*.12f;
                const float rim=std::pow(1-n.z,3.f)*.35f;
                V out=base*(light*(1-rim))+V{shine,shine,shine};
                fine[py*W+px]={std::min(1.f,out.x),std::min(1.f,out.y),std::min(1.f,out.z),1};
            }
        }
        // The middle of what can be seen of each button.
        for(int y=0;y<H;y++) for(int x=0;x<W;x++) if(int k=owner[y*W+x];k>=0) {sum[k][0]+=x;sum[k][1]+=y;sum[k][2]++;}
        pixels.resize(width*height);
        for(int y=0;y<height;y++) for(int x=0;x<width;x++) {
            Pixel p;
            for(int j=0;j<S;j++) for(int i=0;i<S;i++) {
                auto& q=fine[(y*S+j)*W+x*S+i];p.r+=q.r;p.g+=q.g;p.b+=q.b;p.a+=q.a;
            }
            const float n=1.f/(S*S);
            pixels[y*width+x]={p.r*n,p.g*n,p.b*n,p.a*n};
        }
        for(int i=0;i<Spots;i++) if(sum[i][2]>0) {
            spots[i][0]=float(sum[i][0]/sum[i][2]/S);spots[i][1]=float(sum[i][1]/sum[i][2]/S);
        }
    }
    // Blend over a top-down 32-bit bitmap.
    void paint(DWORD* target,int stride,int left,int top) const {
        for(int y=0;y<height;y++) for(int x=0;x<width;x++) {
            const auto& p=pixels[y*width+x];
            if(p.a<=0) continue;
            DWORD& d=target[(top+y)*stride+left+x];
            auto mix=[&](int shift,float c) {return DWORD(std::clamp(int(((d>>shift)&255)*(1-p.a)+c*255+.5f),0,255))<<shift;};
            d=mix(16,p.r)|mix(8,p.g)|mix(0,p.b);
        }
    }
};
}
