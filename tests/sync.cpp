// Compare the rebuilt eye with a true render from that eye at the same moment.
// The scene has terrain, blocks at several distances, a fast mover and a
// banner without depth. The production matrix reader and matcher drive it.
#define _CRT_SECURE_NO_WARNINGS
#include "hand.h"
#include "battle.h"
// Camera commands and draws drift against each other in a busy battle. Replay
// repeats, skips, late replies, travel and terrain lift through both matchers.
static void busyBattle(Bench& b,bool shoulder=false) {
    XrView views[2]{{XR_TYPE_VIEW},{XR_TYPE_VIEW}};
    for(int i=0;i<2;i++) {views[i].pose.orientation.w=1;views[i].pose.position.x=i?.032f:-.032f;views[i].fov={-.8f,.8f,.6f,-.6f};}
    Pose mid=centre(views);
    double hz[2]{};int wrong=0;
    for(int sync:{0,1}) {
        Renderer r;r.init(b.d.Get());
        Settings cfg;cfg.stereo=3;cfg.syncEyes=sync;cfg.setDetail(3);cfg.vertical=true;
        PairedEyes pair;pair.targets({},{0,0,1},1,0,true);
        Rig rig;rig.reset(mid);
        V base{0,0,1};unsigned seed=7;
        auto chance=[&](int percent) {seed=seed*1664525u+1013904223u;return int((seed>>16)%100)<percent;};
        struct Eye {int id=0,side=0;V pos{};} now,mate;bool queued=false;
        const int draws=880;int identified=0;
        for(int k=1;k<=draws;k++) {
            // Fast travel, a slow continuous turn and rising ground.
            // In shoulder view a walking unit carries the camera instead.
            if(shoulder) rig.offset={}; else rig.offset=rig.offset+V{.35f,0,.55f};
            rig.yaw+=.004f;
            V carried=shoulder?V{k*.012f,0,k*.025f}:V{};
            float lift=shoulder?2+.1f*std::sin(k*.1f):30+2*std::sin(k*.05f);
            auto& q=pair.next(rig,mid,views,cfg,k-1,1000+k*11,k,shoulder?1:0);
            int callbacks=chance(9)?0:chance(9)?2:1;
            for(int c=0;c<callbacks;c++) {
                if(queued) {now=mate;queued=false;}
                else {
                    V at=battlefield(base,q.pose.pos,1)+V{0,lift,0}+carried,axis=battlefield(base,q.baseline,1)*.5f;
                    now={k,0,at-axis};mate={k,1,at+axis};queued=true;
                }
                if(!chance(12)) {
                    Link::Reply reply;reply.number=k;reply.current={now.id,now.side,now.pos};
                    pair.targets(reply,base,1,k,true);
                }
            }
            if(!now.id) continue;
            PairedEyes::Shot shot;shot.seq=k;shot.when=1000+k*11;
            r.copyFrame(shot.frame,b.colour.Get(),{});
            if(sync) r.storeDepth(shot.frame,b.zv.Get(),false);
            V f=battlefield(base,pair.requests[now.id%pair.capacity].pose.axes.forward,1);
            // The engine settles up to 1.5 cm from the request.
            V seen=now.pos;
            if(shoulder) seen=seen+V{.0106f*std::sin(k*2.1f),.004f,.0106f*std::cos(k*1.7f)};
            bool shown=pair.resolve(shot,b.camera(seen,f),r,cfg,base,1011+k*11);
            if(sync && shown) {++identified;wrong+=r.sync.drawn!=now.side;}
        }
        hz[sync]=(sync?pair.synced:pair.pairs)*88./draws;
        if(sync) printf("   draws shown %d of %d, unplaced %d, placed %d\n",identified,draws,pair.unplaced,pair.placed);
        if(sync) assert(identified>=draws*(shoulder?.93:.98));
    }
    printf("%s at 88 draws/s | alternating pairs %.1f/s | both eyes from every draw %.1f/s | wrong eye %d\n",shoulder?"Shoulder view":"Busy battle",hz[0],hz[1],wrong);
    assert(wrong<=(shoulder?4:0) && hz[1]>=(shoulder?80:86) && hz[0]<45);
}
// Each eye alternates between a drawn and a rebuilt picture. Measure the part
// of the change which reverses on every frame while a spirit without depth
// circles close to the camera, with the old rule and the new one.
static void spirits(bool save) {
    Bench b(960,540,512,544,false,true);b.banner=false;
    XrView views[2]{{XR_TYPE_VIEW},{XR_TYPE_VIEW}};
    const float half=.12f;
    for(int i=0;i<2;i++) {views[i].pose={{-std::sin(half),0,0,std::cos(half)},{i?.032f:-.032f,0,0}};views[i].fov={-.8f,.8f,.62f,-.62f};}
    Pose mid=centre(views);double flicker[2]{};
    for(int rule:{0,1}) {
        Renderer r;r.init(b.d.Get());PairedEyes pair;Rig rig;rig.reset({mid.pos,{{1,0,0},{0,1,0},{0,0,-1}}});
        Settings cfg;cfg.stereo=3;cfg.setDetail(3);cfg.clean=cfg.fastEyes=true;cfg.cursorSize=0;cfg.liveHud=false;cfg.syncEyes=rule?1:2;
        V base{0,0,1};std::vector<BYTE> shots[14];
        for(int k=1;k<=14;k++) {
            auto pose=mid;pose.pos=pose.pos+V{k*.0003f,0,0};
            auto& q=pair.next(rig,pose,views,cfg,k-1,1000+11*k,k);
            int side=(k+1)%2;V f=battlefield(base,q.pose.axes.forward,1),axis=battlefield(base,q.baseline,1);
            V at=V{0,32,0}+battlefield(base,q.pose.pos,1),here=at+axis*(side?.5f:-.5f);
            pair.acknowledge({k,0,at-axis*.5f},base,1,k,k);pair.acknowledge({k,1,at+axis*.5f},base,1,k,k);
            b.spirit=1+k*.011f;b.draw(here,f,1);
            PairedEyes::Shot shot;shot.seq=k;shot.when=1000+11*k;
            r.copyFrame(shot.frame,b.colour.Get(),{});r.storeDepth(shot.frame,b.zv.Get(),false);
            assert(pair.resolve(shot,b.camera(here,f),r,cfg,base,1011+11*k));
            r.eyeOffset[0]=vec(views[0].pose.position)-mid.pos;
            r.project(r.frames[0],b.out.Get(),b.EW,b.EH,views[0],cfg,0);
            char name[64];sprintf(name,"build/spirit-%d-%02d.ppm",rule,k);shots[k-1]=b.pixels(save?name:nullptr);
        }
        int n=0;
        for(int k=6;k<13;k++) for(size_t p=0;p<shots[0].size();p++,n++)
            flicker[rule]+=std::abs(int(shots[k][p])*2-shots[k-1][p]-shots[k+1][p])>40;
        flicker[rule]*=100./n;
    }
    printf("Spirit without depth | pixels flickering %.3f%% when always rebuilt, %.3f%% now\n",flicker[0],flicker[1]);
    assert(flicker[1]<flicker[0]*.35);
}
// A panel with a solid left part and a see-through right part, watched while
// the head turns and leans. The see-through part must match a run without it.
static void glass(bool save) {
    Bench b(960,540,512,544,false,true);b.banner=false;
    XrView views[2]{{XR_TYPE_VIEW},{XR_TYPE_VIEW}};
    const float half=.1745f,lean=.05f;
    XrQuaternionf q0{-std::sin(half)*std::cos(lean),-std::sin(half)*std::sin(lean),std::cos(half)*std::sin(lean),std::cos(half)*std::cos(lean)};
    V line=rotate(q0,{.032f,0,0});
    for(int i=0;i<2;i++) {V e=line*(i?1.f:-1.f);views[i].pose={q0,{e.x,e.y,e.z}};views[i].fov={-.8f,.8f,.62f,-.62f};}
    Pose mid=centre(views);
    std::vector<BYTE> clean[2],shown[2];double error[2]{},solid=0;
    for(int pass=0;pass<3;++pass) {
        Renderer r;r.init(b.d.Get());PairedEyes pair;Rig rig;rig.reset({mid.pos,{{1,0,0},{0,1,0},{0,0,-1}}});
        Settings cfg;cfg.stereo=3;cfg.setDetail(3);cfg.hudLift=2;cfg.clean=cfg.fastEyes=true;cfg.cursorSize=0;cfg.liveHud=pass>0;
        HudRegions hud;if(pass) hud.boxes[3]={.36f,.42f,.40f,.3f};
        V base{0,0,1};
        for(int k=1;k<=24;k++) {
            auto pose=mid;pose.pos=pose.pos+V{k*.0012f,0,-k*.0006f};rig.yaw=k*.012f;
            auto& q=pair.next(rig,pose,views,cfg,k-1,1000+11*k,k);
            int side=(k+1)%2;V f=battlefield(base,q.pose.axes.forward,1),axis=battlefield(base,q.baseline,1);
            V at=V{0,32,0}+battlefield(base,q.pose.pos,1),here=at+axis*(side?.5f:-.5f);
            pair.acknowledge({k,0,at-axis*.5f},base,1,k,k);pair.acknowledge({k,1,at+axis*.5f},base,1,k,k);
            b.draw(here,f,k*.05f);
            if(pass) {
                // Artwork which changes on every frame, like a live portrait.
                std::vector<UINT> red(960*540,0xff0000ffu);
                for(size_t n=0;n<red.size();n++) red[n]=0xff0000c8u+((n*7919u+k*104729u)>>7)%55;
                D3D11_BOX box{346,227,0,403,389,1};b.ctx->UpdateSubresource(b.colour.Get(),0,&box,red.data(),960*4,0);
            }
            PairedEyes::Shot shot;shot.seq=k;shot.when=1000+11*k;r.currentHud=hud;
            r.copyFrame(shot.frame,b.colour.Get(),{});r.storeDepth(shot.frame,b.zv.Get(),false);r.viewYaw=rig.yaw+.012f;
            assert(pair.resolve(shot,b.camera(here,f),r,cfg,base,1011+11*k));
        }
        if(pass) r.liveImage=r.frames[r.sync.drawn].view;
        for(int i=0;i<2;i++) {
            if(pass==1) r.frames[1-i].when+=1000;   // 0.34.0: newest image in both eyes
            r.eyeOffset[i]=vec(views[i].pose.position)-mid.pos;
            r.project(r.frames[i],b.out.Get(),b.EW,b.EH,views[i],cfg,i);
            if(pass==1) r.frames[1-i].when-=1000;
            char name[64];sprintf(name,"build/sync-glass-%d-%d.ppm",pass,i);
            shown[i]=b.pixels(save?name:nullptr);
            if(!pass) clean[i]=shown[i];
            else error[pass-1]+=compare(shown[i],clean[i],b.EW,b.EW*48/100,b.EH*42/100,b.EW*66/100,b.EH*62/100).mean/2;
            if(pass==2) {
                int n=0,all=0;
                for(int y=b.EH*44/100;y<b.EH*60/100;y++) for(int x=b.EW*32/100;x<b.EW*37/100;x++) {
                    auto p=&shown[i][3*(y*b.EW+x)];++all;n+=p[0]>200 && p[1]<40;
                }
                solid+=50.*n/all;
            }
        }
    }
    printf("See-through panel area while turning | error %.2f before, %.2f now | solid part intact %.1f%%\n",error[0],error[1],solid);
    assert(error[1]<error[0]*.4 && solid>98);
}
// A selected unit has a thin bright outline, painted after the scene and so
// without a depth of its own. Other units stand close behind it. Look for
// outline colour where the true eye has none, and for outline that is gone.
static const char* outliner=R"(
Texture2D c:register(t0);Texture2D<float> z:register(t1);cbuffer L:register(b0){float4 lens;}
float4 VS(uint i:SV_VertexID):SV_Position{float2 q=float2((i<<1)&2,i&2);return float4(q*float2(2,-2)+float2(-1,1),0,1);}
// 1/metre: zero for the open sky, never infinite.
float near(int2 p){return max(0,(z.Load(int3(clamp(p,0,int2(lens.zw)),0))-lens.x)/lens.y);}
float4 PS(float4 p:SV_Position):SV_Target{int2 at=int2(p.xy);float o=near(at),a=0;
 [loop]for(int y=-3;y<=3;y++)[loop]for(int x=-3;x<=3;x++){float n=near(at+int2(x,y));if(n>1/14.&&n>o*1.4)a=max(a,saturate(2.7-length(float2(x,y))));}
 return float4(lerp(c.Load(int3(at,0)).rgb,float3(.26,.68,.013),a),1);}
)";
struct Outliner {
    Bench& b;ComPtr<ID3D11VertexShader> vs;ComPtr<ID3D11PixelShader> ps;ComPtr<ID3D11Buffer> cb;
    ComPtr<ID3D11Texture2D> plain;ComPtr<ID3D11ShaderResourceView> plainView;
    explicit Outliner(Bench& bench):b(bench) {
        auto compile=[&](const char* entry,const char* profile) {
            ComPtr<ID3DBlob> code,e;
            if(FAILED(D3DCompile(outliner,strlen(outliner),0,nullptr,0,entry,profile,0,0,&code,&e))) throw std::runtime_error((char*)e->GetBufferPointer());
            return code;
        };
        auto code=compile("VS","vs_5_0");b.d->CreateVertexShader(code->GetBufferPointer(),code->GetBufferSize(),nullptr,&vs);
        code=compile("PS","ps_5_0");b.d->CreatePixelShader(code->GetBufferPointer(),code->GetBufferSize(),nullptr,&ps);
        float lens[4]={b.za,b.zb,float(b.W-1),float(b.H-1)};D3D11_BUFFER_DESC bd{};bd.ByteWidth=16;bd.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
        D3D11_SUBRESOURCE_DATA init{lens};b.d->CreateBuffer(&bd,&init,&cb);
        D3D11_TEXTURE2D_DESC d{};b.colour->GetDesc(&d);d.BindFlags=D3D11_BIND_SHADER_RESOURCE;
        b.d->CreateTexture2D(&d,nullptr,&plain);b.d->CreateShaderResourceView(plain.Get(),nullptr,&plainView);
    }
    // Over the picture that the bench has just drawn.
    void paint() {
        b.ctx->CopyResource(plain.Get(),b.colour.Get());
        ID3D11ShaderResourceView* in[]={plainView.Get(),b.zv.Get()},*none[2]{};
        b.ctx->VSSetShader(vs.Get(),nullptr,0);b.ctx->PSSetShader(ps.Get(),nullptr,0);
        b.ctx->PSSetConstantBuffers(0,1,cb.GetAddressOf());b.ctx->PSSetShaderResources(0,2,in);
        b.ctx->OMSetRenderTargets(1,b.rtv.GetAddressOf(),nullptr);b.ctx->Draw(3,0);
        b.ctx->OMSetRenderTargets(0,nullptr,nullptr);b.ctx->PSSetShaderResources(0,2,none);
    }
};
static void outline(bool save,int seed) {
    Bench b(1920,1080,1024,1088,false,true,seed);b.banner=false;
    Outliner line(b);
    auto draw=[&](V p,V f) {b.draw(p,f,0);line.paint();};
    XrView views[2]{{XR_TYPE_VIEW},{XR_TYPE_VIEW}};
    for(int i=0;i<2;i++) {views[i].pose.orientation.w=1;views[i].pose.position.x=i?.032f:-.032f;views[i].fov={-.5f,.5f,.3f,-.5f};}
    Pose mid=centre(views);
    Renderer r;r.init(b.d.Get());PairedEyes pair;Rig rig;rig.reset({mid.pos,{{1,0,0},{0,1,0},{0,0,-1}}});
    Settings cfg;cfg.stereo=3;cfg.setDetail(3);cfg.clean=cfg.fastEyes=true;cfg.cursorSize=0;cfg.liveHud=false;
    V base{0,0,1};int stray=0,lost=0,real=0;double wrong=0;const int total=11;
    for(int k=1;k<=total;k++) {
        auto pose=mid;pose.pos=pose.pos+V{k*.0012f,0,-k*.0008f};
        auto& q=pair.next(rig,pose,views,cfg,k-1,1000+11*k,k);
        int side=(k+1)%2,other=1-side;V f=battlefield(base,q.pose.axes.forward,1),axis=battlefield(base,q.baseline,1);
        V at=V{-3,3.4f,29}+battlefield(base,q.pose.pos,1),here=at+axis*(side?.5f:-.5f),there=at-axis*(side?.5f:-.5f);
        pair.acknowledge({k,0,at-axis*.5f},base,1,k,k);pair.acknowledge({k,1,at+axis*.5f},base,1,k,k);
        draw(there,f);Frame truth;r.sync.active=false;
        r.copyFrame(truth,b.colour.Get(),q.view.axes);truth.yaw=q.view.yaw;truth.cameraFov=q.view.fov;truth.baseFov=q.view.base;
        draw(here,f);
        PairedEyes::Shot shot;shot.seq=k;shot.when=1000+11*k;
        r.copyFrame(shot.frame,b.colour.Get(),{});r.storeDepth(shot.frame,b.zv.Get(),false);r.viewYaw=rig.yaw;
        assert(pair.resolve(shot,b.camera(here,f),r,cfg,base,1011+11*k));
        if(k<5) continue;
        auto show=[&](const char* name) {
            r.eyeOffset[other]=vec(views[other].pose.position)-mid.pos;
            r.project(r.frames[other],b.out.Get(),b.EW,b.EH,views[other],cfg,other);return b.pixels(name);
        };
        auto rebuilt=show(save && k>=total-1?k&1?"build/outline-a.ppm":"build/outline-b.ppm":nullptr);
        Frame kept=r.frames[other];r.sync.active=false;r.frames[other]=truth;
        auto right=show(save && k>=total-1?k&1?"build/outline-a-true.ppm":"build/outline-b-true.ppm":nullptr);
        r.frames[other]=kept;r.sync.active=true;
        auto green=[&](const std::vector<BYTE>& v,int x,int y,int level) {
            auto p=&v[3*(y*b.EW+x)];return p[1]>90 && p[1]-std::max(int(p[0]),int(p[2]))>level && p[2]<110;
        };
        auto around=[&](const std::vector<BYTE>& v,int x,int y) {
            for(int j=-2;j<=2;j++) for(int i=-2;i<=2;i++) if(green(v,x+i,y+j,15)) return true;
            return false;
        };
        for(int y=3;y<b.EH-3;y++) for(int x=3;x<b.EW-3;x++) {
            const bool a=green(rebuilt,x,y,55),t=green(right,x,y,55);
            real+=t;stray+=a && !around(right,x,y);lost+=t && !around(rebuilt,x,y);
        }
        wrong+=compare(rebuilt,right,b.EW).bad/(total-4);
    }
    printf("Selected unit outline, scene %d | %d outline pixels | stray %d | lost %d | visibly wrong %.2f%%\n",seed,real,stray,lost,wrong);
#ifndef BVR_MEASURE
    // Scene 9 looks along the flat side of a block, so that only one eye sees
    // it. The line then lies on different edges for the two eyes.
    const double hard=seed==9?4:1;
    assert(real>3000 && stray<real*.035*hard && lost<real*.045*hard && wrong<.7);
#endif
}
// Both eyes show the game's own picture on one frame and a rebuilt one on the
// next. Any difference between the two shows as flicker, even where each one
// alone looks right. Follow every eye through many frames and measure how its
// error changes. The game smooths its edges over several frames, so that its
// depth is off by a part of a pixel in another direction each time.
static void edges(bool save,int seed,bool chosen,bool sway,double limit,int mode=1,bool travel=false,bool near_=false) {
    Bench b(1280,720,683,725,false,false,seed,sway);b.banner=false;
    Outliner line(b);
    ComPtr<ID3D11Texture2D> depth;ComPtr<ID3D11ShaderResourceView> depthView;D3D11_TEXTURE2D_DESC dd{};
    b.depth->GetDesc(&dd);check(b.d->CreateTexture2D(&dd,nullptr,&depth),"depth copy");
    D3D11_SHADER_RESOURCE_VIEW_DESC sd{};b.zv->GetDesc(&sd);b.d->CreateShaderResourceView(depth.Get(),&sd,&depthView);
    XrView views[2]{{XR_TYPE_VIEW},{XR_TYPE_VIEW}};
    for(int i=0;i<2;i++) {views[i].pose.orientation.w=1;views[i].pose.position.x=i?.032f:-.032f;views[i].fov={-.5f,.5f,.3f,-.5f};}
    Pose mid=centre(views);
    Renderer r;r.init(b.d.Get());PairedEyes pair;Rig rig;rig.reset({mid.pos,{{1,0,0},{0,1,0},{0,0,-1}}});
    Settings cfg;cfg.stereo=3;cfg.setDetail(3);cfg.clean=cfg.fastEyes=true;cfg.cursorSize=0;cfg.liveHud=false;cfg.syncEyes=mode;
    V base{0,0,1};const int total=16;std::vector<int> before[2];double sum=0,visible=0,area=0,wrong=0,swing=0;
    std::vector<BYTE> past[2][2][2];
    const float jitter[4][2]={{-.375f,.125f},{.125f,-.375f},{.375f,-.125f},{-.125f,.375f}};
    for(int k=1;k<=total;k++) {
        auto pose=mid;pose.pos=pose.pos+(travel?V{k*.012f,0,-k*.006f}:V{k*.0004f,0,-k*.0003f});
        auto& q=pair.next(rig,pose,views,cfg,k-1,1000+11*k,k);
        int side=(k+1)%2;V f=battlefield(base,q.pose.axes.forward,1),axis=battlefield(base,q.baseline,1);
        V at=(near_?V{-3,2.4f,18}:V{-3,3.4f,25})+battlefield(base,q.pose.pos,1),eye[2]={at-axis*.5f,at+axis*.5f};
        pair.acknowledge({k,0,eye[0]},base,1,k,k);pair.acknowledge({k,1,eye[1]},base,1,k,k);
        auto draw=[&](V p,bool shift) {
            if(shift) {
                auto a=b.axes(f);auto& j=jitter[k%4];
                b.draw(p,(f+a.right*(j[0]*2*b.tx/b.W)+a.up*(j[1]*2*b.ty/b.H)).unit(),float(k));
                b.ctx->CopyResource(depth.Get(),b.depth.Get());
            }
            b.draw(p,f,float(k));if(chosen) line.paint();
        };
        draw(eye[1-side],false);Frame truth;r.sync.active=false;
        r.copyFrame(truth,b.colour.Get(),q.view.axes);truth.yaw=q.view.yaw;truth.cameraFov=q.view.fov;truth.baseFov=q.view.base;
        draw(eye[side],true);
        PairedEyes::Shot shot;shot.seq=k;shot.when=1000+11*k;
        r.copyFrame(shot.frame,b.colour.Get(),{});r.storeDepth(shot.frame,depthView.Get(),false);r.viewYaw=rig.yaw;
        bool ok=pair.resolve(shot,b.camera(eye[side],f),r,cfg,base,1011+11*k);assert(ok || !mode);
        if(k<4) continue;
        for(int e=0;e<2;e++) {
            r.eyeOffset[e]=vec(views[e].pose.position)-mid.pos;
            char name[2][40];sprintf_s(name[0],"build/edge-%d-%d.ppm",k,e);sprintf_s(name[1],"build/edge-%d-%d-true.ppm",k,e);
            const bool keep=save && k>total-3;
            r.project(r.frames[e],b.out.Get(),b.EW,b.EH,views[e],cfg,e);auto shown=b.pixels(keep?name[0]:nullptr);
            Frame kept=r.frames[e];const bool active=r.sync.active;
            // The drawn eye is its own reference.
            r.sync.active=false;if(e!=side) r.frames[e]=truth;
            r.project(r.frames[e],b.out.Get(),b.EW,b.EH,views[e],cfg,e);auto right=b.pixels(keep?name[1]:nullptr);
            r.frames[e]=kept;r.sync.active=active;
            // A pixel which goes back and forth, more than the scene itself does.
            if(!past[e][1][0].empty()) for(size_t i=0;i<shown.size();i+=3) {
                int turn=0;
                for(int c=0;c<3;c++) {
                    auto back=[&](int now,int last,int first) {int x=last-first,y=now-last;return x*y<0?std::min(std::abs(x),std::abs(y)):0;};
                    turn=std::max(turn,back(shown[i+c],past[e][0][0][i+c],past[e][1][0][i+c])-back(right[i+c],past[e][0][1][i+c],past[e][1][1][i+c]));
                }
                swing+=turn>20;
            }
            for(int n=0;n<2;n++) {past[e][1][n]=past[e][0][n];past[e][0][n]=n?right:shown;}
            std::vector<int> error(shown.size());
            for(size_t i=0;i<shown.size();i++) error[i]=int(shown[i])-int(right[i]);
            if(!before[e].empty()) for(size_t i=0;i<error.size();i+=3) {
                int d=0;for(int c=0;c<3;c++) d=std::max(d,std::abs(error[i+c]-before[e][i+c]));
                sum+=d;visible+=d>20;++area;wrong+=std::max({std::abs(error[i]),std::abs(error[i+1]),std::abs(error[i+2])})>20;
            }
            before[e]=error;
        }
    }
    printf("Edge flicker, scene %d%s%s | mean %.3f/255 | visible %.3f%% of the picture | back and forth %.3f%% | wrong %.2f%%\n",seed,chosen?", selected":"",sway?", moving":"",sum/area,100*visible/area,100*swing/area,100*wrong/area);
    assert(100*visible/area<limit);
    // An eye that shows its own picture has nothing to flicker between.
    if(mode==1 && !travel) assert(100*swing/area<.01);
}
// The interface as its own layer. Paint a round instrument with a glow, thin
// strokes, a see-through gradient and a nearly clear bar over the battlefield
// the way the game does, after a full-screen tint which is not interface.
// Compare the old mask with the separate layer beside every edge.
static const char* paint=R"(
float4 VS(uint i:SV_VertexID):SV_Position{float2 q=float2((i<<1)&2,i&2);return float4(q*float2(2,-2)+float2(-1,1),0,1);}
float4 Tint(float4 p:SV_Position):SV_Target{float2 q=p.xy/float2(960,540)-.5;return float4(0,0,0,.25*dot(q,q));}
float cover(float2 p,out float3 c){
 float r=length(p-float2(470,300)),a=0;c=float3(.10,.07,.05);
 float ring=abs(r-62);
 if(r<66){a=1;c=ring<4?float3(.85,.62,.25):float3(.10,.13,.12)+.05*sin(p.x*.6)*sin(p.y*.5);}
 else if(r<74){a=.75*(74-r)/8;c=float3(.9,.7,.3);}
 float2 t=p-float2(560,250);
 if(all(t>=0)&&t.x<140&&t.y<90){a=max(a,.55*(1-t.x/140));c=a>.9?c:float3(.05,.04,.08);if(frac(t.y/13)<.16&&t.x<110){a=1;c=float3(.95,.9,.75);}}
 float2 b=p-float2(330,430);
 if(all(b>=0)&&b.x<330&&b.y<56){a=frac(b.x/47)<.08?.02:.10;c=frac(b.y/19)<.3?float3(.9,.2,.1):float3(.2,.6,.9);}
 return a;}
float4 Plate(float4 p:SV_Position):SV_Target{float3 c;float a=cover(p.xy,c);clip(a-.001);return float4(c,a);}
// Red: clear but within 12 pixels of a painted one. Green: opaque. Blue: the faint bar.
float4 Class(float4 p:SV_Position):SV_Target{float3 c;float a=cover(p.xy,c),n=0;
 [loop]for(int i=0;i<24;i++){float3 k;float t=i*.2618;n=max(n,cover(p.xy+float2(cos(t),sin(t))*(i%3*5+2),k));}
 bool bar=p.x>334&&p.x<656&&p.y>434&&p.y<482;return float4(a<=0&&n>0,a>=1,bar,1);}
)";
static void layers(bool save) {
    Bench b(960,540,512,544,false,true);b.banner=false;
    auto compile=[&](const char* entry,const char* profile) {
        ComPtr<ID3DBlob> code,e;
        if(FAILED(D3DCompile(paint,strlen(paint),0,nullptr,0,entry,profile,0,0,&code,&e))) throw std::runtime_error((char*)e->GetBufferPointer());
        return code;
    };
    ComPtr<ID3D11VertexShader> vs;ComPtr<ID3D11PixelShader> tint,plate,kind;
    auto c=compile("VS","vs_5_0");b.d->CreateVertexShader(c->GetBufferPointer(),c->GetBufferSize(),nullptr,&vs);
    c=compile("Tint","ps_5_0");b.d->CreatePixelShader(c->GetBufferPointer(),c->GetBufferSize(),nullptr,&tint);
    c=compile("Plate","ps_5_0");b.d->CreatePixelShader(c->GetBufferPointer(),c->GetBufferSize(),nullptr,&plate);
    c=compile("Class","ps_5_0");b.d->CreatePixelShader(c->GetBufferPointer(),c->GetBufferSize(),nullptr,&kind);
    ComPtr<ID3D11BlendState> over;D3D11_BLEND_DESC bd{};auto& t=bd.RenderTarget[0];
    t.BlendEnable=TRUE;t.SrcBlend=D3D11_BLEND_SRC_ALPHA;t.DestBlend=D3D11_BLEND_INV_SRC_ALPHA;t.SrcBlendAlpha=D3D11_BLEND_ONE;t.DestBlendAlpha=D3D11_BLEND_INV_SRC_ALPHA;
    t.BlendOp=t.BlendOpAlpha=D3D11_BLEND_OP_ADD;t.RenderTargetWriteMask=15;b.d->CreateBlendState(&bd,&over);
    // The game's own output format. It blends display values, not light.
    D3D11_TEXTURE2D_DESC d{};b.colour->GetDesc(&d);d.Format=DXGI_FORMAT_R8G8B8A8_UNORM;d.BindFlags=D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE;
    ComPtr<ID3D11Texture2D> final,classes;ComPtr<ID3D11RenderTargetView> finalView,classView;ComPtr<ID3D11ShaderResourceView> classRead;
    b.d->CreateTexture2D(&d,nullptr,&final);b.d->CreateRenderTargetView(final.Get(),nullptr,&finalView);
    b.d->CreateTexture2D(&d,nullptr,&classes);b.d->CreateRenderTargetView(classes.Get(),nullptr,&classView);b.d->CreateShaderResourceView(classes.Get(),nullptr,&classRead);
    auto stroke=[&](ID3D11PixelShader* ps,ID3D11RenderTargetView* to,bool blend) {
        ID3D11Buffer* none=nullptr;b.ctx->VSSetConstantBuffers(0,1,&none);
        b.ctx->VSSetShader(vs.Get(),nullptr,0);b.ctx->PSSetShader(ps,nullptr,0);
        D3D11_VIEWPORT vp{0,0,960,540,0,1};b.ctx->RSSetViewports(1,&vp);
        b.ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        b.ctx->OMSetBlendState(blend?over.Get():nullptr,nullptr,~0u);
        b.ctx->OMSetRenderTargets(1,&to,nullptr);
    };
    stroke(kind.Get(),classView.Get(),false);b.ctx->Draw(3,0);b.ctx->OMSetRenderTargets(0,nullptr,nullptr);
    XrView views[2]{{XR_TYPE_VIEW},{XR_TYPE_VIEW}};
    const float half=.1745f;XrQuaternionf q0{-std::sin(half),0,0,std::cos(half)};
    for(int i=0;i<2;i++) {views[i].pose={q0,{i?.032f:-.032f,0,0}};views[i].fov={-.8f,.8f,.62f,-.62f};}
    Pose mid=centre(views);
    HudRegions hud;hud.boxes[2]={400.f/960,230.f/540,140.f/960,140.f/540};
    hud.boxes[3]={560.f/960,250.f/540,140.f/960,90.f/540};hud.boxes[0]={330.f/960,430.f/540,330.f/960,56.f/540};
    constexpr int frames=30,first=18;
    std::vector<BYTE> shots[3][2][frames],where[2];int chosen=-1;
    for(int run=0;run<3;++run) {
        Renderer r;r.init(b.d.Get());PairedEyes pair;Rig rig;rig.reset({mid.pos,{{1,0,0},{0,1,0},{0,0,-1}}});
        HudCapture tap;if(run==2) r.hudCapture=&tap;
        Settings cfg;cfg.stereo=3;cfg.setDetail(3);cfg.hudLift=2;cfg.clean=cfg.fastEyes=true;cfg.cursorSize=0;cfg.liveHud=run>0;
        r.splitWanted=run==2;V base{0,0,1};
        int found=0;
        // Give the search time to settle, then record.
        for(int k=1;k<=(run==2?140:0)+frames;k++) {
            const int shotAt=k-(run==2?140:0)-1;
            const int step=shotAt>=0?shotAt+1:(k%24);
            auto pose=mid;pose.pos=pose.pos+V{step*.0010f,0,-step*.0005f};rig.yaw=step*.010f;
            auto& q=pair.next(rig,pose,views,cfg,k-1,1000+11*k,k);
            int side=(k+1)%2;V f=battlefield(base,q.pose.axes.forward,1),axis=battlefield(base,q.baseline,1);
            V at=V{0,32,0}+battlefield(base,q.pose.pos,1),here=at+axis*(side?.5f:-.5f);
            pair.acknowledge({k,0,at-axis*.5f},base,1,k,k);pair.acknowledge({k,1,at+axis*.5f},base,1,k,k);
            b.draw(here,f,step*.05f);
            b.ctx->CopyResource(final.Get(),b.colour.Get());
            tap.bind(&b,finalView.Get());
            b.ctx->OMSetBlendState(nullptr,nullptr,~0u);b.ctx->OMSetRenderTargets(1,finalView.GetAddressOf(),nullptr);
            tap.draw(&b,b.ctx.Get(),3);                                        // tone mapping, opaque
            stroke(tint.Get(),finalView.Get(),true);tap.draw(&b,b.ctx.Get(),3);b.ctx->Draw(3,0);
            if(run) {stroke(plate.Get(),finalView.Get(),true);tap.draw(&b,b.ctx.Get(),3000);b.ctx->Draw(3,0);}
            b.ctx->OMSetBlendState(nullptr,nullptr,~0u);b.ctx->OMSetRenderTargets(0,nullptr,nullptr);
            PairedEyes::Shot shot;shot.seq=k;shot.when=1000+11*k;if(run) r.currentHud=hud;
            r.copyFrame(shot.frame,final.Get(),{});r.storeDepth(shot.frame,b.zv.Get(),false);r.viewYaw=rig.yaw+.006f;
            assert(pair.resolve(shot,b.camera(here,f),r,cfg,base,1011+11*k));
            if(run) r.liveImage=r.frames[r.sync.drawn].view;
            for(int i=0;i<2;i++) {
                r.eyeOffset[i]=vec(views[i].pose.position)-mid.pos;
                r.project(r.frames[i],b.out.Get(),b.EW,b.EH,views[i],cfg,i);
                if(shotAt<first) continue;
                char name[64];sprintf(name,"build/layer-%d-%d-%02d.ppm",run,i,shotAt);
                shots[run][i][shotAt]=b.pixels(save && shotAt>=frames-2?name:nullptr);
            }
            if(run==2) {
                float same,changed;
                b.settle();
                if(r.readSplitCheck(same,changed)) {int e=tap.judge(same,changed,1000+11*k);if(e==1) ++found;assert(e>=0);}
                r.requestSplitCheck(r.frames[r.sync.drawn],2);
                auto stored=Renderer::stored(final.Get());tap.next(&stored,true,1000+11*k);
            }
        }
        if(run==2) {
            assert(found==1 && tap.locked && tap.skip()==1);chosen=tap.skip();
            printf("Interface layer | found after %d full-screen tint | battlefield unchanged %.0f%% | panels painted %.0f%%\n",chosen,tap.same*100,tap.different*100);
            {
                // The campaign map shows a panel somewhere else. It must appear
                // there, leave bare ground behind, and be clickable there.
                HudRegions away=hud;for(int& g:away.group) g=6;
                away.group[2]=1;HudLayout l{};l[1]={-150,-240,100};
                auto shownAt=away.arrange(l)[1];assert(shownAt.valid());
                HudRegions kept[2];
                for(int i=0;i<2;i++) {kept[i]=r.frames[i].baked;r.frames[i].baked=away;}
                r.currentHud=away;
                const float t=calibration(cfg),ty=t,tx=t*r.frames[0].aspect;
                auto pixel=[&](float u,float v,int& x,int& y) {
                    const auto& e=views[0].fov;
                    float ex=(2*u-1)*tx,ey=(1-2*v)*ty+.02f*cfg.hudLift*ty;
                    x=int((ex-std::tan(e.angleLeft))/(std::tan(e.angleRight)-std::tan(e.angleLeft))*b.EW);
                    y=int((std::tan(e.angleUp)-ey)/(std::tan(e.angleUp)-std::tan(e.angleDown))*b.EH);
                };
                const float cu=hud.boxes[2].x+hud.boxes[2].w*.5f,cv=hud.boxes[2].y+hud.boxes[2].h*.5f;
                for(int i=0;i<2;i++) {
                    r.eyeOffset[i]=vec(views[i].pose.position)-mid.pos;
                    r.project(r.frames[i],b.out.Get(),b.EW,b.EH,views[i],cfg,i);
                    auto moved=b.pixels(save?"build/layer-moved.ppm":nullptr);
                    const auto &whole=shots[2][i][frames-1],&ground=shots[0][i][frames-1];
                    assert(r.hudMoved);
                    int x0,y0,x1,y1;pixel(cu,cv,x0,y0);pixel(cu-.15f,cv-.24f,x1,y1);
                    double here=0,behind=0,before=0;int n=0;
                    for(int dy=-12;dy<=12;dy++) for(int dx=-12;dx<=12;dx++) for(int c=0;c<3;c++) {
                        auto at=[&](const std::vector<BYTE>& v,int x,int y) {return int(v[3*((y+dy)*b.EW+x+dx)+c]);};
                        here+=std::abs(at(moved,x1,y1)-at(whole,x0,y0));
                        behind+=std::abs(at(moved,x0,y0)-at(ground,x0,y0));before+=std::abs(at(whole,x0,y0)-at(ground,x0,y0));++n;
                    }
                    printf("Moved panel, eye %d | differs from its original %.1f | ground left behind %.1f, under the panel before %.1f\n",i,here/n,behind/n,before/n);
                    assert(here/n<12 && behind/n<4 && before/n>25);
                }
                // The laser at the shown place reaches the game's own pixel.
                auto physical=tilt(mid.axes,stereoRoll(views));
                auto aim=[&](float u,float v) {
                    V ray=physical.forward+physical.right*((2*u-1)*tx)+physical.up*((1-2*v)*ty+.02f*cfg.hudLift*ty);
                    return pointAt(r.frames[0],views,cfg,rig.yaw,mid.pos,ray.unit(),&r);
                };
                auto click=aim(cu-.15f,cv-.24f);assert(std::abs(click.x-cu)<.003f && std::abs(click.y-cv)<.003f);
                click=aim(cu-.15f+.05f,cv-.24f);assert(std::abs(click.x-cu-.05f)<.003f);
                assert(aim(.1f,.2f).x>=0);
                {
                    // Half of a panel's box is empty here. The map shows
                    // there, so a click has to reach the map.
                    auto wide=away;auto& box=wide.boxes[2];
                    const float grow=.12f;box.y-=grow;box.h+=grow;
                    for(int& g:wide.group) g=6;wide.arrange(HudLayout{});r.currentHud=wide;
                    auto on=[&](float u,float v) {
                        Aim what;
                        V ray=physical.forward+physical.right*((2*u-1)*tx)+physical.up*((1-2*v)*ty+.02f*cfg.hudLift*ty);
                        pointAt(r.frames[0],views,cfg,rig.yaw,mid.pos,ray.unit(),&r,nullptr,nullptr,&what);return what;
                    };
                    const float empty=box.y+.05f;
                    assert(!r.paint.map.known && on(cu,empty)==Aim::Panel);
                    r.askPaint(true,5000);assert(r.paint.busy);
                    for(int k=0;k<400 && r.paint.busy;k++) {Sleep(2);r.askPaint(true,5010);}
                    assert(r.paint.map.known && r.paint.map.painted({cu,cv}) && !r.paint.map.painted({cu,empty}));
                    assert(on(cu,cv)==Aim::Panel && on(cu,empty)==Aim::Scene);
                    // The panel is shown elsewhere. Its painted part still
                    // hides the map from the game's mouse, the rest does not.
                    HudLayout off{};off[1]={-150,-240,100};wide.group[2]=1;wide.arrange(off);r.currentHud=wide;
                    const Aim under=on(cu,cv),beside=on(cu,empty);
                    assert(under==Aim::Hidden && beside==Aim::Scene);
                    r.askPaint(false,7000);assert(!r.paint.map.known && on(cu,empty)==Aim::Hidden);
                    puts("Empty part of a panel | clicks reach the map, painted parts still count as the panel");
                    // Rest on the map behind the painted part: ask for the
                    // panel to step aside, and keep asking once it is gone.
                    r.paint.map.known=true;
                    StepAside step;Aim what;Pointer place,flat;
                    V below=physical.forward+physical.right*((2*cu-1)*tx)+physical.up*((1-2*cv)*ty+.02f*cfg.hudLift*ty);
                    ULONGLONG t=10000;
                    auto rest=[&](V ray,int ms) {
                        for(int k=0;k<ms;k+=10) {
                            t+=10;
                            pointAt(r.frames[0],views,cfg,rig.yaw,mid.pos,ray.unit(),&r,&flat,nullptr,&what,&place);
                            step.update(what,place,flat,r.currentHud,r.paint.map,false,t);
                        }
                    };
                    const Pointer usual{.25f,.5f};
                    rest(below,60);assert(what==Aim::Hidden && place.x>=0 && !step.on && step.tell(usual).x==.25f);
                    rest(below,100);assert(step.on && std::abs(step.tell(usual).x-2-place.x)<1e-5f && step.tell(usual).y>2);
                    wide.boxes[2]={};wide.arrange(off);r.currentHud=wide;
                    rest(below,2000);assert(what==Aim::Scene && step.on);
                    rest(physical.forward*-1.f,200);assert(what==Aim::None && step.on);
                    rest(below,100);assert(step.on);
                    rest(physical.forward*-1.f,400);assert(!step.on && step.tell(usual).x==.25f);
                    puts("Panel in front of the map | steps aside while the laser rests behind it, returns afterwards");
                }
                for(int i=0;i<2;i++) r.frames[i].baked=kept[i];
                r.currentHud=hud;r.hudMoved=false;
            }
            {
                // A tooltip is painted wherever the game likes. While the
                // wrist shows it, its own place shows the battlefield.
                HudRegions rest=hud;const auto box=hud.boxes[2];rest.boxes[2]={};
                HudRegions kept[2];
                for(int i=0;i<2;i++) {kept[i]=r.frames[i].baked;r.frames[i].baked=rest;}
                r.currentHud=rest;
                const float t=calibration(cfg),tx=t*r.frames[0].aspect;
                const auto& e=views[0].fov;
                const float ex=(2*(box.x+box.w*.5f)-1)*tx,ey=(1-2*(box.y+box.h*.5f))*t+.02f*cfg.hudLift*t;
                const int x=int((ex-std::tan(e.angleLeft))/(std::tan(e.angleRight)-std::tan(e.angleLeft))*b.EW);
                const int y=int((std::tan(e.angleUp)-ey)/(std::tan(e.angleUp)-std::tan(e.angleDown))*b.EH);
                for(int gone=0;gone<2;gone++) for(int i=0;i<2;i++) {
                    r.tipAway={};
                    r.frames[0].filteredAt=r.frames[1].filteredAt=r.sync.older.filteredAt=-1; // Other boxes than before.
                    if(gone) {r.tipAway.x=box.x;r.tipAway.y=box.y;r.tipAway.dx=box.w;r.tipAway.dy=box.h;}
                    r.eyeOffset[i]=vec(views[i].pose.position)-mid.pos;
                    r.project(r.frames[i],b.out.Get(),b.EW,b.EH,views[i],cfg,i);
                    auto now=b.pixels(save?"build/layer-tip.ppm":nullptr);const auto& ground=shots[0][i][frames-1];
                    double off=0;int n=0;
                    for(int dy=-10;dy<=10;dy++) for(int dx=-10;dx<=10;dx++) for(int c=0;c<3;c++,++n) {
                        const size_t at=3*((y+dy)*b.EW+x+dx)+c;off+=std::abs(now[at]-ground[at]);
                    }
                    printf("A tooltip in the scene, eye %d | %s | differs from the ground by %.1f\n",i,gone?"taken out":"left in",off/n);
                    assert(gone?off/n<5:off/n>20);
                }
                r.tipAway={};
                for(int i=0;i<2;i++) {r.frames[i].baked=kept[i];r.frames[i].filteredAt=-1;}
                r.currentHud=hud;
            }
            // Where each kind of pixel lands in the eye.
            r.sync.active=false;r.hudCapture=nullptr;r.liveImage=classRead;
            for(int i=0;i<2;i++) {
                HudRegions all;all.boxes[3]={.3f,.3f,.5f,.65f};r.currentHud=all;
                r.eyeOffset[i]=vec(views[i].pose.position)-mid.pos;
                Frame f=r.frames[i];f.baked=all;r.project(f,b.out.Get(),b.EW,b.EH,views[i],cfg,i);where[i]=b.pixels(save?"build/layer-kind.ppm":nullptr);
            }
        }
    }
    double edge[2]{},bar[2]{},shake[2]{},shakeBase=0;int edges=0,bars=0,solids=0,wrong=0;
    for(int i=0;i<2;i++) for(int k=first+1;k<frames-1;k++) for(size_t p=0;p+2<where[i].size();p+=3) {
        auto* w=&where[i][p];
        auto off=[&](int run) {int m=0;for(int c=0;c<3;c++) m=std::max(m,std::abs(shots[run][i][k][p+c]-shots[0][i][k][p+c]));return m;};
        auto jump=[&](int run) {int m=0;for(int c=0;c<3;c++) m=std::max(m,std::abs(2*shots[run][i][k][p+c]-shots[run][i][k-1][p+c]-shots[run][i][k+1][p+c]));return m;};
        if(w[0]>250 && w[1]<5 && w[2]<5) {++edges;for(int m:{0,1}) edge[m]+=off(m+1);}
        if(w[2]>250 && w[0]<5) {++bars;for(int m:{0,1}) {bar[m]+=off(m+1);shake[m]+=jump(m+1);}shakeBase+=jump(0);}
        if(w[1]>250 && w[0]<5) {++solids;wrong+=jump(2)>10;}
    }
    for(int m:{0,1}) {edge[m]/=edges;bar[m]/=bars;shake[m]/=bars;}
    shakeBase/=bars;
    printf("Clear pixels beside an edge | error %.2f with the mask, %.2f as a layer\n",edge[0],edge[1]);
    printf("A 10%% bar while turning | flicker %.1f with the mask, %.1f as a layer, %.1f without any bar | solid parts unsteady %.2f%%\n",shake[0],shake[1],shakeBase,100.*wrong/solids);
    assert(edges>4000 && solids>4000 && edge[1]<edge[0]*.35 && edge[1]<2.5);
    assert(shake[1]<shakeBase*1.15+.5 && 100.*wrong/solids<1.5);
}
int main(int argc,char** argv) try {
    if(argc>1 && !strcmp(argv[1],"edges")) {
        // scene:kind:mode, kind bits: selected, moving, travelling camera, close by.
        for(int n=2;n<argc;n++) {
            int seed=1,kind=0,mode=1;sscanf(argv[n],"%d:%d:%d",&seed,&kind,&mode);
            printf("mode %d kind %d | ",mode,kind);
            edges(argc==3,seed,(kind&1)!=0,(kind&2)!=0,100,mode,(kind&4)!=0,(kind&8)!=0);
        }
        return 0;
    }
    setvbuf(stdout,nullptr,_IONBF,0);
    const bool save=argc>1;
    if(argc>1 && !strcmp(argv[1],"layers")) {layers(false);return 0;}
    {
        Bench tiny(320,180,64,64);
        tiny.draw({0,32,0},V{0,-.3f,1}.unit(),0);
        busyBattle(tiny);
        busyBattle(tiny,true);
    }
    {
        const char* only=getenv("BVR_SCENE");
        if(only) outline(save,atoi(only));
        else for(int seed:{1,4,8,9,10}) outline(save,seed);
        puts("PASS  the line around a selected unit stays on it, gaps beside it show what is behind");
        edges(false,1,false,true,.32);edges(false,1,false,false,.32,1,true);edges(false,1,false,false,.08,3);
        puts("PASS  unit edges stay steady between real and rebuilt pictures");
    }
    if(argc>1 && !strcmp(argv[1],"outline")) return 0;
    glass(save);
    layers(save);
    spirits(save);
    for(bool reversed:{false,true}) {
        const int W=save?1920:960;
        Bench b(W,W*9/16,W*8/15,W*17/30,reversed);
        Renderer renderer;renderer.init(b.d.Get());
        Settings cfg;cfg.stereo=3;cfg.scale=10;cfg.vertical=true;cfg.clean=true;cfg.fastEyes=true;cfg.setDetail(3);cfg.hudLift=2;cfg.controls.headSmooth=0;
        cfg.liveHud=false;cfg.cursorSize=0;
        XrView views[2]{{XR_TYPE_VIEW},{XR_TYPE_VIEW}};
        // Look 20 degrees down, as over a battlefield.
        // The second pass also tilts the head by 20 degrees.
        const float half=.1745f,tilt=reversed?.1745f:0.f;
        XrQuaternionf q0{-std::sin(half)*std::cos(tilt),-std::sin(half)*std::sin(tilt),std::cos(half)*std::sin(tilt),std::cos(half)*std::cos(tilt)};
        V line=rotate(q0,{.032f,0,0});
        for(int i=0;i<2;i++) {
            V e=line*(i?1.f:-1.f);
            views[i].pose={q0,{e.x,e.y,e.z}};views[i].fov={-.80f,.80f,.62f,-.62f};
        }
        Pose mid=centre(views);
        Rig rig;rig.reset({mid.pos,{{1,0,0},{0,1,0},{0,0,-1}}});
        V base{0,0,1},world{0,32,0};
        PairedEyes pair;
        double sum[4]{};int n=0;Error moverNew,moverOld;
        auto show=[&](int i,const char* name=nullptr) {
            renderer.eyeOffset[i]=vec(views[i].pose.position)-mid.pos;
            renderer.project(renderer.frames[i],b.out.Get(),b.EW,b.EH,views[i],cfg,i);
            return b.pixels(save || (name && (strstr(name,"hud") || strstr(name,"glass")))?name:nullptr);
        };
        const int total=save?14:8;
        for(int k=1;k<=total;k++) {
            // Walk forward, lean and turn slowly. The mover crosses at 9 m/s.
            auto pose=mid;pose.pos=pose.pos+V{k*.0004f,0,-k*.0003f};
            rig.yaw=k*.0025f;
            auto& q=pair.next(rig,pose,views,cfg,k-1,1000+11*k,k);
            int side=(k+1)%2;float move=k*.1f;
            V f=battlefield(base,q.pose.axes.forward,1),axis=battlefield(base,q.baseline,1);
            V at=world+battlefield(base,q.pose.pos,1),here=at+axis*(side?.5f:-.5f),there=at+axis*(side?-.5f:.5f);
            if(k==1 || k%3) {pair.acknowledge({k,0,at-axis*.5f},base,1,k,k);pair.acknowledge({k,1,at+axis*.5f},base,1,k,k);}
            // Truth: the undrawn eye rendered separately at the same moment.
            b.draw(there,f,move);
            Frame truth;renderer.sync.active=false;
            renderer.copyFrame(truth,b.colour.Get(),q.view.axes);truth.yaw=q.view.yaw;truth.cameraFov=q.view.fov;truth.baseFov=q.view.base;
            b.draw(here,f,move);
            PairedEyes::Shot shot;shot.seq=k;shot.when=1000+11*k;
            renderer.copyFrame(shot.frame,b.colour.Get(),{});
            assert(renderer.storeDepth(shot.frame,b.zv.Get(),false));
            renderer.viewYaw=rig.yaw;
            auto cam=b.camera(here,f);
            assert(pair.resolve(shot,cam,renderer,cfg,base,1011+11*k));
            assert(renderer.sync.active && renderer.sync.drawn==side && renderer.frames[side].measured);
            if(k<5) continue;
            char name[64];sprintf(name,"build/sync-%s-%d-new.ppm",reversed?"rev":"std",k);
            const int other=1-side;
            auto rebuilt=show(other,k>=total-1?name:nullptr);
            renderer.sync.active=false;
            auto stale=show(other);                         // 0.33: last real image of this eye
            Frame kept=renderer.frames[other];
            renderer.frames[other]=renderer.frames[side];
            auto flat=show(other);                          // no stereo at all
            sprintf(name,"build/sync-%s-%d-true.ppm",reversed?"rev":"std",k);
            renderer.frames[other]=truth;auto real=show(other,k>=total-1?name:nullptr);
            renderer.frames[other]=kept;renderer.sync.active=true;
            // Pixels covered by the fast block now or one frame ago.
            Error a=compare(rebuilt,real,b.EW),s=compare(stale,real,b.EW),z=compare(flat,real,b.EW);
            sum[0]+=a.mean;sum[1]+=s.mean;sum[2]+=z.mean;sum[3]+=a.bad;++n;
            int mx=b.EW/2,top=b.EH*350/1088,low=b.EH*760/1088,side1=mx+b.EW*2/5;
            auto m=compare(rebuilt,real,b.EW,mx,top,side1,low),o=compare(stale,real,b.EW,mx,top,side1,low);
            moverNew.mean+=m.mean;moverOld.mean+=o.mean;moverNew.bad+=m.bad;moverOld.bad+=o.bad;
        }
        printf("%s | rebuilt eye vs true eye %.2f/255 (%.2f%% visibly wrong) | previous image of that eye %.2f | no parallax %.2f | placed without reply %d\n",
               reversed?"Reversed depth, tilted head":"Standard depth",sum[0]/n,sum[3]/n,sum[1]/n,sum[2]/n,pair.placed);
        printf("   moving block area: rebuilt %.2f (%.1f%% wrong)  0.33 stale eye %.2f (%.1f%% wrong)\n",moverNew.mean/n,moverNew.bad/n,moverOld.mean/n,moverOld.bad/n);
        assert(pair.synced==total && pair.updates==total && !pair.unplaced && pair.placed>0);
        assert(sum[0]<sum[2]*.3 && sum[3]/n<.6 && moverNew.bad<moverOld.bad+.3*n);
        {
            // A panel painted over the image must stay single and in place in
            // the rebuilt eye, including right beside its edge during a turn.
            HudRegions hud;hud.boxes[0]={.36f,.42f,.24f,.3f};
            auto paint=[&](Frame& f) {
                std::vector<UINT> red(W*W*9/16,0xff0000ffu);
                D3D11_BOX box{UINT(W*.36f),UINT(W*9/16*.42f),0,UINT(W*.60f),UINT(W*9/16*.72f),1};
                b.ctx->UpdateSubresource(f.texture.Get(),0,&box,red.data(),W*4,0);
                f.baked=hud;f.filteredAt=-1;
            };
            for(auto* f:{&renderer.frames[0],&renderer.frames[1],&renderer.sync.older}) paint(*f);
            // A newly opened panel is recognised within six images.
            {
                V axis=renderer.frames[1].camera.pos-renderer.frames[0].camera.pos;
                const int drawn=renderer.sync.drawn;
                for(int n=0;n<6;++n) assert(renderer.beginSync(drawn,axis,renderer.frames[drawn].when));
            }
            renderer.currentHud=hud;cfg.liveHud=true;
            renderer.liveImage=renderer.frames[renderer.sync.drawn].view;
            int other=1-renderer.sync.drawn;
            auto shown=show(other,"build/sync-hud.ppm"),plainEye=show(1-other,"build/sync-hud-drawn.ppm");
            int outside=0,within=0;
            // Panels live in head space. Find the painted block, then require
            // that nothing red appears clear of its bounding box.
            int l=b.EW,t=b.EH,r=0,m=0;
            std::vector<int> column(b.EW),line(b.EH);
            auto red=[&](int x,int y) {auto p=&shown[3*(y*b.EW+x)];return p[0]>200 && p[1]<40 && p[2]<40;};
            for(int y=0;y<b.EH;y++) for(int x=0;x<b.EW;x++) if(red(x,y)) {++column[x];++line[y];}
            for(int x=0;x<b.EW;x++) if(column[x]>b.EH/20) {l=std::min(l,x);r=std::max(r,x);}
            for(int y=0;y<b.EH;y++) if(line[y]>b.EW/20) {t=std::min(t,y);m=std::max(m,y);}
            for(int y=0;y<b.EH;y++) for(int x=0;x<b.EW;x++) if(red(x,y)) (x<l-2||x>r+2||y<t-2||y>m+2?outside:within)++;
            printf("   panel %d x %d pixels, filled %.1f%%, stray panel pixels %d\n",r-l+1,m-t+1,100.*within/((r-l+1)*(m-t+1)),outside);
            assert(within>.94*(r-l+1)*(m-t+1) && outside<40);
            cfg.liveHud=false;renderer.liveImage.Reset();renderer.currentHud={};
            for(auto* f:{&renderer.frames[0],&renderer.frames[1],&renderer.sync.older}) f->baked={};
        }
        // The picture itself must accept this depth and reject a wrong one.
        auto judge=[&](bool upsideDown) {
            auto& s=renderer.sync;s.bad=0;
            for(auto* f:{&renderer.frames[0],&renderer.frames[1],&s.older}) {
                // Reuse each true camera. Only its depth image changes.
                b.draw(f->camera.pos,f->camera.forward,0);
                auto camera=f->camera;auto when=f->when;
                renderer.copyFrame(*f,b.colour.Get(),mid.axes);
                assert(renderer.storeDepth(*f,b.zv.Get(),upsideDown));
                f->camera=camera;f->measured=true;f->when=when;
            }
            s.sinceCheck=1000;s.checking=false;
            V axis=renderer.frames[1].camera.pos-renderer.frames[0].camera.pos;
            assert(renderer.beginSync(0,axis,renderer.frames[0].when));
            b.settle();
            for(int i=0;i<4000 && !renderer.readCheck();++i) Sleep(1);
            return s;
        };
        auto good=judge(false),wrong=judge(true);
        printf("   picture check: right depth %.4f of %.4f, upside-down depth %.4f of %.4f\n",good.rebuiltError,good.flatError,wrong.rebuiltError,wrong.flatError);
        assert(good.rebuiltError>=0 && !good.bad && wrong.rebuiltError>good.rebuiltError*3);
        // Without a depth image the alternating matcher must take over at once.
        PairedEyes::Shot plain;plain.seq=total+1;plain.when=1000+11*(total+1);
        renderer.copyFrame(plain.frame,b.colour.Get(),{});
        pair.resolve(plain,b.camera(world,base),renderer,cfg,base,plain.when+11);
        assert(!renderer.sync.active && pair.synced==total);
    }
    puts("PASS  both eyes from every game frame, measured against true renders, wrong and missing depth handled");
    return 0;
} catch(const std::exception& e) {puts(e.what());return 1;}
