#include "render.h"
#include "hand.h"
#include "link.h"
#include "timing.h"
#include "lens.h"
#include "paired.h"
#include <cassert>
using namespace bvr;
void testPartial(ID3D11Device* device,ID3D11DeviceContext* ctx);
void testSession(ID3D11Device* device,const Frame* frames);
static bool close(float a, float b){return fabsf(a-b)<.0001f;}
static void testLens(ID3D11Device* d,ID3D11DeviceContext* ctx) {
    float matrix[16]={.75f,0,0,0,0,1,0,0,0,0,1.001f,-.1001f,0,0,1,0};
    auto a=Lens::detect(matrix,4.f/3);
    assert(close(a.vertical,90) && close(a.horizontal,106.2602f));
    std::swap(matrix[11],matrix[14]);
    assert(close(Lens::detect(matrix,4.f/3).vertical,90));
    assert(!Lens::detect(matrix,16.f/9).vertical);
    D3D11_BUFFER_DESC b{};
    b.ByteWidth=sizeof(matrix);b.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
    D3D11_SUBRESOURCE_DATA data{matrix,0,0};
    ComPtr<ID3D11Buffer> cb;
    check(d->CreateBuffer(&b,&data,&cb),"Test VS constants");
    ctx->VSSetConstantBuffers(2,1,cb.GetAddressOf());
    D3D11_TEXTURE2D_DESC depth{};
    depth.Width=64;depth.Height=48;depth.MipLevels=depth.ArraySize=depth.SampleDesc.Count=1;
    depth.Format=DXGI_FORMAT_D32_FLOAT;depth.BindFlags=D3D11_BIND_DEPTH_STENCIL;
    ComPtr<ID3D11Texture2D> tex;
    ComPtr<ID3D11DepthStencilView> view;
    check(d->CreateTexture2D(&depth,nullptr,&tex),"Test DSV");
    check(d->CreateDepthStencilView(tex.Get(),nullptr,&view),"Test depth attachment");
    D3D11_VIEWPORT vp{0,0,64,48,0,1};
    ctx->RSSetViewports(1,&vp);ctx->OMSetRenderTargets(0,nullptr,view.Get());
    LensProbe l;
    l.width=64;l.height=48;l.requested=90;
    l.sample(ctx,d);
    assert(l.used==1 && l.samples[0].slot==2);
    D3D11_MAPPED_SUBRESOURCE mem{};
    check(ctx->Map(l.samples[0].copy.Get(),0,D3D11_MAP_READ,0,&mem),"Test sample ready");
    ctx->Unmap(l.samples[0].copy.Get(),0);
    struct Log {
        mutable bool found=false;
        void log(const char* format,...) const {if(strstr(format,"Projection candidate")) found=true;}
    } log;
    l.read(ctx,log);
    assert(log.found && !l.used);
    ComPtr<ID3D11Buffer> bound;ctx->VSGetConstantBuffers(2,1,&bound);
    assert(bound.Get()==cb.Get());
    // Exercise the real VS capture ring and delayed GPU readback. A repeated
    // image must lower the measured count even while the headset keeps moving.
    {
        float scene[72]{};
        b.ByteWidth=sizeof(scene);
        ComPtr<ID3D11Buffer> camera;
        check(d->CreateBuffer(&b,nullptr,&camera),"Scene VS fixture");
        ctx->VSSetConstantBuffers(0,1,camera.GetAddressOf());
        MotionTiming stats;
        SceneView view;
        for(int i=0;i<=372;i++) {
            float a=(i==100?99:i)*.003f+.12f;
            float c=std::cos(a),s=std::sin(a);
            float mat[]={.75f*c,0,-.75f*s,0,0,1,0,0,s,0,c,-.1f,s,0,c,0};
            memcpy(scene+40,mat,sizeof mat);
            ctx->UpdateSubresource(camera.Get(),0,nullptr,scene,0,0);
            view.arm(64,48);view.sample(ctx,d);
            assert(view.copied);
            bool picked=view.finish(ctx,d,{s,0,c},90);
            // Fence the fixture only. Production Map always uses DO_NOT_WAIT.
            auto staging=view.samples[view.seq%SceneView::slots].read.Get();
            check(ctx->Map(staging,0,D3D11_MAP_READ,0,&mem),"Wait for test scene");
            ctx->Unmap(staging,0);
            if(i<12) continue;
            assert(picked && view.layout==10);
            stats.scene(view.measured,picked);
            stats.frame({s,0,c},MotionTiming::Stamp{}+std::chrono::duration_cast<MotionTiming::Clock::duration>(
                std::chrono::nanoseconds((i-12)*1000000000LL/72)));
        }
        auto w=stats.latest;
        assert(w.frames==360 && w.sceneFrames==360 && w.sceneSamples==360 && w.sceneTurns==359);
        view.arm(64,48);
        assert(!view.finish(ctx,d,{0,0,1},90));
        SceneView pair;
        for(int i=0;i<7;++i) {
            const float x=10+(i%2?.32f:-.32f);
            float mat[]={.75f,0,.0003f,-.75f*x-.006f,0,1,0,-40,0,0,1,-20.1f,0,0,1,-20};
            memcpy(scene+40,mat,sizeof mat);
            ctx->UpdateSubresource(camera.Get(),0,nullptr,scene,0,0);
            pair.arm(64,48,true);pair.sample(ctx,d);
            pair.finish(ctx,d,{0,0,1},90,true);
            auto staging=pair.samples[pair.seq%SceneView::slots].read.Get();
            check(ctx->Map(staging,0,D3D11_MAP_READ,0,&mem),"Wait for paired test scene");
            ctx->Unmap(staging,0);
            if(!i) assert(!pair.drawnSeq);
            else {
                assert(pair.drawnSeq==i);
                assert(close(pair.drawn.pos.x,10+(i%2?-.32f:.32f)) && close(pair.drawn.pos.y,40) && close(pair.drawn.pos.z,20));
            }
        }
        // Simulate a busy read that left two valid matrices pending.
        pair.lastRead=pair.seq-2;
        pair.arm(64,48,true);pair.sample(ctx,d);
        pair.finish(ctx,d,{0,0,1},90,true);
        assert(pair.drawnSeq==7 && pair.backlogSeq==6 && close(pair.drawn.pos.x,9.68f) && close(pair.backlog.pos.x,10.32f));
        {
            SceneView reduced;
            reduced.arm(80,60,true);
            reduced.sample(ctx,d);
            assert(!reduced.copied); // small fixture is not a WH3 buffer
            D3D11_BUFFER_DESC full=b;full.ByteWidth=LateView::size;
            ComPtr<ID3D11Buffer> game;
            check(d->CreateBuffer(&full,nullptr,&game),"scaled WH3 buffer");
            ctx->VSSetConstantBuffers(0,1,game.GetAddressOf());
            reduced.arm(80,80,true);reduced.sample(ctx,d);
            assert(!reduced.copied);
            reduced.arm(80,60,true);reduced.sample(ctx,d);
            assert(reduced.copied && reduced.sceneWidth==64 && reduced.sceneHeight==48);
            ctx->VSSetConstantBuffers(0,1,camera.GetAddressOf());
            puts("PASS  80 percent scene with full-size HUD and mismatched viewport rejection");
        }
        puts("PASS  temporary GPU backlog drains in order and returns to one frame");
        puts("PASS  paired GPU readback resolves translated cameras with projection jitter");
        puts("PASS  GPU capture ring measures 359/360 direction changes with one repeated input matrix");
    }
    {
        float scene[264]{};
        b.ByteWidth=sizeof(scene);
        ComPtr<ID3D11Buffer> camera;
        check(d->CreateBuffer(&b,nullptr,&camera),"Scene draw fixture");
        ctx->VSSetConstantBuffers(0,1,camera.GetAddressOf());
        ctx->PSSetConstantBuffers(0,1,camera.GetAddressOf());
        MotionTiming stats;
        SceneView view;
        for(int i=0;i<=372;++i) {
            // Engine repeats its pose for up to three draws. The scene draw
            // should now use a fresh view at every submitted orientation.
            float a=(i-i%3)*.0145444f+.12f,latest=i*.0145444f+.12f;
            float c=std::cos(a),s=std::sin(a);
            float mat[]={.75f*c,0,-.75f*s,-.75f*(10*c-20*s),0,1,0,-3,
                         s,0,c,-.1f-10*s-20*c,s,0,c,-10*s-20*c};
            memcpy(scene+40,mat,sizeof mat);
            scene[263]=47;
            ctx->UpdateSubresource(camera.Get(),0,nullptr,scene,0,0);
            view.arm(64,48);
            view.late.aim={std::sin(latest),0,std::cos(latest)};
            view.late.slope=1;
            view.sample(ctx,d);
            ctx->VSGetConstantBuffers(0,1,bound.ReleaseAndGetAddressOf());
            if(i>=12) assert(bound.Get()==view.late.replacement.Get());
            view.late.restore(ctx);
            ctx->PSGetConstantBuffers(0,1,bound.ReleaseAndGetAddressOf());
            assert(bound.Get()==camera.Get());
            bool picked=view.finish(ctx,d,{s,0,c},90);
            auto staging=view.samples[view.seq%SceneView::slots].read.Get();
            check(ctx->Map(staging,0,D3D11_MAP_READ,0,&mem),"Test draw camera");
            auto v=static_cast<float*>(mem.pData);
            if(i>=12) {
                assert(v[263]==47 && close(v[52],std::sin(latest)) && close(v[54],std::cos(latest)));
                assert(close(v[52]*10+v[54]*20+v[55],0) && close(v[40]*10+v[42]*20+v[43],0));
            }
            ctx->Unmap(staging,0);
            if(i<12) continue;
            stats.scene(view.measured,picked);
            stats.frame({s,0,c},MotionTiming::Stamp{}+std::chrono::duration_cast<MotionTiming::Clock::duration>(
                std::chrono::nanoseconds((i-12)*1000000000LL/72)));
        }
        auto w=stats.latest;
        assert(w.frames==360 && w.sceneSamples==360 && w.sceneTurns==360 && view.late.verified>=360);
        puts("PASS  Draw camera GPU readback 360/360 turns with 24 Hz input, preserved pivot and restored bindings");
    }
    ctx->ClearState();
    puts("PASS  read-only D3D11 perspective detection, aspect rejection and preserved VS binding");
}
static void testPipeline() {
    Settings cfg;
    PosePipeline pipe;
    pipe.discard(1);
    auto post=[&](int seq,int action=0){
        assert(pipe.canSend(cfg));
        pipe.publish(seq,{{level({0,0,-1}),seq*.1f,70+seq,78},ULONGLONG(seq*10),action});
    };
    post(2);post(3);post(4);
    auto reply=pipe.acknowledge(2,54);
    assert(reply && reply->sent==20 && reply->view.fov==72 && close(reply->view.yaw,.2f));
    assert(pipe.waiting() && pipe.canSend(cfg) && !pipe.acknowledge(2,55) && !pipe.acknowledge(5,55));
    post(5,1);
    assert(!pipe.canSend(cfg));
    assert(pipe.acknowledge(4,60)->view.fov==74 && !pipe.canSend(cfg));
    assert(!pipe.acknowledge(3,61) && pipe.acknowledge(5,62) && !pipe.waiting());
    for(int i=6;i<6+pipe.capacity;i++) post(i,1);
    assert(!pipe.canSend(cfg) && pipe.stalled(1270)==1210);
    assert(pipe.acknowledge(6,1270)->view.fov==76 && pipe.stalled(1271)==1);
    post(14,1);
    assert(pipe.acknowledge(14,1280)->view.fov==84);
    post(15,1);
    cfg.poseStream=false;assert(!pipe.canSend(cfg));cfg.poseStream=true;
    cfg.delay=1;assert(!pipe.canSend(cfg));cfg.delay=0;
    cfg.stereo=2;assert(!pipe.canSend(cfg));
    cfg.stereo=3;assert(pipe.canSend(cfg) && cfg.paired() && !cfg.shared() && !cfg.pairFallback && cfg.rollingEyes);
    cfg.overview=true;assert(cfg.shared() && !cfg.paired());cfg.overview=false;cfg.stereo=1;
    cfg.overview=true;assert(!pipe.canSend(cfg));cfg.overview=false;
    cfg.tactical=true;assert(!pipe.canSend(cfg));cfg.tactical=false;
    pipe.discard(15);
    post(16,1);assert(!pipe.acknowledge(15,1290) && pipe.acknowledge(16,1300));
    puts("PASS  bounded camera history, late/skipped replies, action barrier, timeout, resets and serial modes");
    // Model a game that responds two renders after sampling the mailbox.
    for(bool stream:{false,true}) {
        cfg.poseStream=stream;
        PosePipeline q;
        int sent=0,replies=0,due[2]{};
        for(int frame=0;frame<82;frame++) {
            int& id=due[frame%2];
            if(id) {
                auto ack=q.acknowledge(id,frame*13);
                assert(ack && ack->view.fov==frame-2);
                ++replies;id=0;
            }
            if(frame<80 && q.canSend(cfg)) {
                id=++sent;
                q.publish(id,{{{},0,frame,78},ULONGLONG(frame*13),0});
            }
        }
        assert(!q.waiting() && replies==sent && sent==(stream?80:40));
    }
    puts("PASS  simulated two-frame latency, 80 matched replies versus 40 serial over 80 input frames plus drain");
}
static void testLink() {
    Link link;
    link.folder=L"build\\test\\BattlefieldVR";
    link.connect();
    STARTUPINFOW startup{};
    startup.cb=sizeof(startup);
    PROCESS_INFORMATION child{};
    wchar_t command[]=L"lua.exe ..\\..\\tests\\camera.lua link";
    const auto lua=fs::absolute(L"build\\lua.exe");
    assert(CreateProcessW(lua.c_str(),command,nullptr,nullptr,FALSE,CREATE_NO_WINDOW,
                          nullptr,L"build\\test",&startup,&child));
    auto wait=[&](int status) {
        Link::Reply r;
        do {
            Sleep(1);
            r=link.receive();
        } while (r.status!=status && GetTickCount64()-link.sent<2000);
        assert(r.status==status);
        return r;
    };
    wait(1);
    Pose p{};
    p.axes.forward={0,0,1};
    for(int i=0;i<120;++i) {
        HANDLE lock=INVALID_HANDLE_VALUE;
        // Exercise the exclusive fallback on one packet, then share again.
        if(i==42) {link.direct=false;Link::shut(link.poseFile);}
        if(i==43) link.direct=true;
        if(i==9 || i==42) {
            auto path=link.folder/(i==9?L"reply.txt":L"pose.txt");
            lock=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
            assert(lock!=INVALID_HANDLE_VALUE);
        }
        p.pos.x=i%2?.32f:-.32f;
        Settings ray;
        if(i==116 || i==117) {
            ray.stereo=3;ray.eyeClock=false;
            p.pos.x=0;
            link.send(2,p,ray,{},{},0,{.64f,0,0},118);
        } else if(i==119) {
            ray.stereo=3;
            ray.controls.laser.range=3;ray.fov=90;
            link.send(2,p,ray,{},{.5f,.75f},1.5f);
        } else link.send(2,p);
        if(lock!=INVALID_HANDLE_VALUE) {
            Sleep(60);
            assert(!link.receive().status);
            if(i==42) assert(link.pending!=0);
            CloseHandle(lock);
        }
        auto ack=wait(2);
        if(i==42) assert(link.poseFile==INVALID_HANDLE_VALUE && link.replyFile==INVALID_HANDLE_VALUE);
        else assert(link.direct && link.proved && link.poseFile!=INVALID_HANDLE_VALUE && link.replyFile!=INVALID_HANDLE_VALUE);
        assert(ack.base.z==1.f && ack.base.x==0);
        assert(ack.ticks>=ack.processed && ack.processed==i+1 && ack.moved==1 && close(ack.observed.z,i?1.f:.6f));
        if(i==116 || i==117) {
            assert(ack.current.rig==118 && ack.current.side==i-116 && close(ack.current.pos.x,10+(i==116?-.32f:.32f)));
            if(i==117) assert(ack.prior.rig==118 && !ack.prior.side && close(ack.prior.pos.x,9.68f));
        }
        if(i==119) {
            assert(ack.hasDestination && close(ack.destination.x,10.32f) && close(ack.destination.z,20.f));
            assert(ack.terrain>=7.59f && ack.terrain<7.65f);
            puts("PASS  native projected ray to live Lua ground sample and returned laser distance");
        } else assert(!ack.terrain);
        assert(!i || (close(ack.error,0)&&close(ack.dot,1)));
    }
    // Send multiple commands to the real Lua bridge between native reads.
    // Whether Lua skips or evaluates intermediate poses, only the latest
    // acknowledgement must unlock the next group and restore the right FoV.
    PosePipeline stream;
    stream.discard(link.seq);
    int processed=120;
    for(int group=0;group<12;++group) {
        for(int j=0;j<4;++j) {
            Settings cfg;
            cfg.fov=71+group+j;
            p.pos.x=float(group*4+j+1);
            assert(stream.canSend(cfg));
            link.send(2,p,cfg);
            stream.publish(link.seq,{{p.axes,0,cfg.fov,78},link.sent,0});
            while(link.pending && GetTickCount64()-link.sent<1500) {Sleep(1);link.flush();}
            assert(!link.pending);
        }
        while(stream.waiting() && GetTickCount64()-link.sent<2000) {
            auto r=link.receive(stream.accepted+1);
            if(!r.status) {Sleep(1);continue;}
            assert(r.processed>processed && r.processed<=124+4*group);
            processed=r.processed;
            auto ticket=stream.acknowledge(r.number,GetTickCount64());
            assert(r.status==2 && ticket && ticket->view.fov==74+group-(link.seq-r.number));
        }
        assert(!stream.waiting());
    }
    link.stop();
    assert(link.poseFile==INVALID_HANDLE_VALUE && link.replyFile==INVALID_HANDLE_VALUE);
    assert(WaitForSingleObject(child.hProcess,3000)==WAIT_OBJECT_0);
    DWORD code;
    assert(GetExitCodeProcess(child.hProcess,&code)&&code==0);
    CloseHandle(child.hThread);
    CloseHandle(child.hProcess);
    puts("PASS  native-to-Lua bursts, 48 poses in 12 groups with exact metadata, final pose and clean stop");
    FILE* f=nullptr;
    // fopen_s asks Windows for exclusive access. Lua shares the file.
    link.closeFiles();
    assert(!fopen_s(&f,"build/test/BattlefieldVR/reply.txt","wb"));
    fprintf(f,"BVR1 %d %d 2 0.0 1.0 %d S 3392 1908 2131 1406 284 2 2135 1310 28 2213 1355 28 K 23 L 3392 1908 500 500 300 1 500 500 22 K 24 I 3392 1908 400 200 240 480 M 3392 1908 3093 55 174 174 C 6 1 T 13.25 B 2000 1500 550 1050 900 300 P 2000 1500 420 780 240 240 W 2000 1500 1300 880 245 245 D 2000 1500 330 200 300 470 BAR 2000 1500 300 1000 1400 400 A 2000 1500 1450 700 60 180 U 2000 1500 778 0 443 126 N 2000 1500 1682 0 318 244 H 2000 1500 1100 300 411 520 FADE 10 FOLLOW 9 1 EYE -45.125 30 67\n",
            link.id,link.seq,link.seq);
    fclose(f);
    auto result=link.receive();
    assert(result.army.valid() && close(result.army.w,.03f) && close(result.army.h,.12f));
    assert(result.bar.valid() && close(result.bar.w,.7f) && result.followId==9 && result.followState==1);
    assert(result.hasDestination && close(result.destination.x,-45.125f) && close(result.destination.y,30));
    puts("PASS  paired camera position and independent portrait bounds in the same reply");
    for(auto rect:result.panels) assert(rect.valid());
    assert(close(result.panels[4].x,.389f) && close(result.panels[4].y,0) && close(result.panels[5].w,.159f));
    assert(result.tip.valid() && close(result.tip.x,.55f) && close(result.tip.dy,520/1500.f) && close(result.barFade,.1f));
    assert(close(result.panels[1].x,.21f) && close(result.panels[2].x,.65f) && close(result.panels[3].x,.165f));
    assert(result.spells.token==23 && result.radar.valid() && result.click==6 && result.result==1 && close(result.terrain,13.25f));
    assert(result.spells.target(.514f,.162f).button==1 && result.spells.target(.789f,.321f).button==2);
    assert(result.abilities.token==24 && result.abilities.target(.5f,.5f).button==1 && result.info.dy>0);
    assert(result.abilities.parse(" L 3392 1908 500 500 300 0 K 25") && result.abilities.valid());
    assert(!result.abilities.target(.5f,.5f).button);
    // Simulate a delayed mailbox read when the next two poses have already been sent.
    const int old=link.seq;
    link.seq+=2;
    assert(!link.receive().status);
    auto late=link.receive(old);
    assert(late.status==2 && late.number==old && late.click==6);
    assert(!link.receive(old+1).status);
    // fopen_s asks Windows for exclusive access. Lua shares the file.
    link.closeFiles();
    assert(!fopen_s(&f,"build/test/BattlefieldVR/reply.txt","wb"));
    fprintf(f,"BVR1 %d %d 2 0.0 1.0 %d\n",link.id,old,old+1);
    fclose(f);
    assert(!link.receive(old).status);
    puts("PASS  mailbox sequence range rejects duplicate and malformed delayed replies");
    puts("PASS  separate ability and spell tokens and read-only portrait");
    puts("PASS  live Quest HUD dimensions, two spell targets, radar and acknowledgement in one reply");
    puts("PASS  native to Lua link, locked reply and pose recovery, 120 positions and clean stop");
}
static void testHand() {
    Controls cfg;
    assert(cfg.headSmooth==2 && cfg.aimSmooth==3);
    configure(cfg,Command::HeadSmooth);configure(cfg,Command::AimSmooth);
    assert(!Settings{}.lateView && Settings{}.renderCamera);
    cfg.hud[0].scale=100;
    cfg.hud[1]={-103,51,75};cfg.hud[2]={324,-83,150};cfg.hud[3]={-64,100,125};
    cfg.hud[4]={-210,340,100};cfg.hud[5]={-55,120,100};
    cfg.hud[0].x=-123;cfg.hud[0].y=25;cfg.locked=false;
    configure(cfg,Command::Model);configure(cfg,Command::Radar);configure(cfg,Command::Modifier);
    configure(cfg,Command::AltRight);configure(cfg,Command::Right);
    assert(cfg.dwell);
    configure(cfg,Command::HeadSelect);
    for(auto cmd:{Command::Colour,Command::Width,Command::Range,Command::Reticle,Command::Pitch,
                  Command::Yaw,Command::HandRoll,Command::Opacity}) assert(configure(cfg,cmd));
    auto file=fs::absolute(L"build\\test\\BattlefieldVR\\controllers.ini").wstring();
    assert(cfg.save(file));
    Controls copy;copy.load(file);
    assert(copy.headSmooth==3 && copy.aimSmooth==4 && !copy.locked && copy.hud[0].x==-123 && copy.hud[0].y==25);
    for(int i=0;i<panelCount;i++) {
        assert(copy.hud[i].x==cfg.hud[i].x && copy.hud[i].y==cfg.hud[i].y && copy.hud[i].scale==cfg.hud[i].scale);
    }
    auto controlsOnly=copy;configure(controlsOnly,Command::Restore);
    assert(controlsOnly.hud[2].scale==150 && controlsOnly.hud[3].x==-64 && !controlsOnly.locked);
    for(int i=0;i<6;i++) configure(copy,Command::HeadSmooth);
    assert(copy.headSmooth==3 && copy.aimSmooth==4);
    assert(configure(copy,Command::ResetCards) && copy.locked && !copy.hud[0].x && !copy.hud[0].y);
    for(auto pos:copy.hud) assert(!pos.x && !pos.y && pos.scale==100);
    puts("PASS  four independent HUD sizes and offsets persist, HUD reset separate from controls, draw rotation opt-in");
    puts("PASS  independent smoothing, legacy layout, signed card offsets, lock and reset");
    assert(copy.code()==cfg.code() && copy.touch && !copy.dwell && copy.modifier==Controls::None);
    Controls migrated;assert(migrated.decode(10111211) && migrated.modifier==Controls::Grip);
    assert(copy.extras()==cfg.extras() && !copy.radar && copy.model==Controls::Bones);
    assert(copy.laser.code()==cfg.laser.code() && copy.laser.distance()==80);
    assert(copy.laser.pitch==1 && copy.laser.yaw==1 && copy.laser.roll==1);
    Laser legacy;legacy.decode(101103001);
    assert(legacy.pitch==270 && legacy.yaw==0 && legacy.roll==0);
    configure(copy,Command::PitchDown);configure(copy,Command::PitchDown);
    assert(copy.laser.pitch==359 && Laser::signedDegrees(copy.laser.pitch)==-1);
    copy.laser.yaw=176;copy.laser.roll=298;assert(copy.save(file));
    Controls restored;restored.load(file);
    assert(restored.laser.angles()==copy.laser.angles());
    puts("PASS  legacy -90 pitch, signed 1 degree trim and all-axis persistence");
    auto original=copy.laser.code();copy.laser.decode(199999999);assert(original==copy.laser.code());
    configure(copy,Command::ResetLaser);assert(copy.laser.code()==Laser{}.code());
    configure(copy,Command::HeadSelect);assert(copy.dwell && copy.magic && copy.touch);
    assert(copy.decode(10111111) && copy.modifier==Controls::Grip);
    assert(!copy.decode(19999999));
    configure(copy,Command::Restore);assert(copy.code()==Controls{}.code());
    puts("PASS  controller layout persistence, invalid data and restore defaults");
    struct Keyboard {
        bool active=true,key=false,fail=false;
        int transitions=0;
        bool focus() const {return active;}
        bool ctrl=false;
        bool controlled() const {return ctrl;}
        bool sendControl(bool down) {
            assert(ctrl!=down && (!down || (!key && !alt)));
            if(fail) return false;
            ctrl=down;return true;
        }
        bool alt=false;
        bool altDown() const {return alt;}
        bool sendAlt(bool down) {
            assert(alt!=down && (!down || !key));
            if(fail) return false;
            alt=down;return true;
        }
        bool shifted() const {return key;}
        bool sendShift(bool down) {
            assert(key!=down);
            if(fail) return false;
            ++transitions;key=down;return true;
        }
    } kb;
    OrderModifier hold;
    hold.drive(kb,true,1);assert(!kb.key);
    hold.drive(kb,true,0);hold.drive(kb,true,.8f);
    for(int i=0;i<8;++i) hold.drive(kb,true,.41f);
    assert(kb.transitions==1 && hold.held && kb.key);
    kb.active=false;hold.drive(kb,true,1);assert(!kb.key && !hold.held);
    kb.active=true;hold.drive(kb,true,1);assert(!kb.key);
    kb.key=true;hold.drive(kb,true,0);hold.drive(kb,true,1);hold.drive(kb,true,0);
    assert(kb.key && kb.transitions==2);
    kb.key=false;hold.drive(kb,true,1);assert(kb.key);
    kb.fail=true;hold.drive(kb,false,-1);assert(hold.held);
    kb.fail=false;hold.stop(kb);assert(!hold.held && !kb.key);
    hold.drive(kb,true,0);hold.drive(kb,true,.35f);
    assert(kb.key && !hold.ready && hold.blocked(.35f));
    hold.drive(kb,true,.21f);assert(hold.ready && !hold.blocked(.21f));
    kb.key=false;hold.drive(kb,true,.6f);assert(kb.key && !hold.ready);
    hold.drive(kb,true,0,true);assert(hold.ready && kb.key);
    hold.drive(kb,true,0);assert(!kb.key);
    auto k=WindowMouse::cinemaKey(true),ku=WindowMouse::cinemaKey(false);
    assert(k.ki.wScan && k.ki.wScan==MapVirtualKeyW('K',MAPVK_VK_TO_VSC) && k.ki.dwFlags==KEYEVENTF_SCANCODE);
    assert(ku.ki.wScan==k.ki.wScan && (ku.ki.dwFlags&KEYEVENTF_KEYUP));
    puts("PASS  early queue trigger, lost Shift recovery, release after order and K scan codes");
    auto down=WindowMouse::shiftKey(true),up=WindowMouse::shiftKey(false);
    assert(down.type==INPUT_KEYBOARD && down.ki.wScan==0x2a && down.ki.dwFlags==KEYEVENTF_SCANCODE);
    assert(up.ki.wScan==0x2a && up.ki.dwFlags==(KEYEVENTF_SCANCODE|KEYEVENTF_KEYUP));
    puts("PASS  left Shift scan code, hold hysteresis, physical key, focus loss and release retries");
    struct FakeMouse {
        int held=0,starts=0,ends=0;
        bool active=true,blocked=false;
        Pointer pos;
        bool busy() {return blocked;}
        bool move(Pointer p) {pos=p;return active;}
        bool send(int button,bool down) {
            if(down) {assert(!held);held=button;++starts;}
            else {assert(held==button);held=0;++ends;}
            return true;
        }
    } mouse;
    Hand hand;
    Pointer a{.25f,.3f},b{.7f,.9f};
    hand.drive(mouse,Hand::Battle,a,true,false);
    assert(!mouse.starts);
    hand.drive(mouse,Hand::Battle,a,false,false);
    hand.drive(mouse,Hand::Battle,a,true,false);
    hand.drive(mouse,Hand::Battle,b,true,false);
    assert(mouse.starts==1 && mouse.held==1 && close(mouse.pos.x,b.x));
    hand.drive(mouse,Hand::Battle,b,false,false);
    hand.drive(mouse,Hand::Battle,a,false,true);assert(mouse.held==2);
    mouse.active=false;hand.drive(mouse,Hand::Battle,b,false,true);
    assert(!mouse.held && mouse.ends==2);
    mouse.active=true;hand.drive(mouse,Hand::Battle,b,false,true);assert(!mouse.held);
    hand.drive(mouse,Hand::Battle,b,false,false);
    mouse.blocked=true;hand.drive(mouse,Hand::Battle,b,true,false);
    mouse.blocked=false;hand.drive(mouse,Hand::Battle,b,true,false);assert(!mouse.held);
    hand.drive(mouse,Hand::Battle,a,false,false);
    hand.drive(mouse,Hand::Battle,a,false,true);
    hand.drive(mouse,Hand::Inactive,{},false,true);assert(mouse.ends==3);
    auto queueStep=[&](bool enabled,float trigger,bool order,Pointer pt) {
        hold.drive(kb,enabled,trigger,hand.held==2 || hand.pending());
        hand.drive(mouse,Hand::Battle,pt,false,order,&hold,trigger);
    };
    queueStep(true,0,false,a);queueStep(true,.65f,true,a);
    assert(kb.key && hand.pending() && !mouse.held);
    queueStep(true,0,false,b);
    assert(kb.key && mouse.held==2 && !hand.pending() && close(mouse.pos.x,a.x));
    queueStep(true,0,false,b);assert(!mouse.held && kb.key);
    queueStep(true,0,false,b);assert(!kb.key);
    queueStep(true,.9f,true,a);queueStep(false,.9f,true,a);assert(!kb.key && !mouse.held && !hand.pending());
    queueStep(true,0,false,b);queueStep(true,.6f,false,a);
    int start=mouse.starts;
    for(int i=0;i<4;++i) {
        queueStep(true,.6f,true,a);
        assert(mouse.held==2 && kb.key && hold.ready);
        queueStep(true,.6f,false,a);assert(!mouse.held && kb.key);
    }
    queueStep(true,0,false,b);assert(!kb.key && mouse.starts==start+4);
    queueStep(false,.8f,false,b);queueStep(true,.8f,false,b);
    assert(!kb.key && !hold.ready && !hold.requested);
    queueStep(true,0,false,b);queueStep(true,.8f,false,b);assert(kb.key);
    queueStep(true,0,false,b);assert(!kb.key);
    puts("PASS  a left trigger held after wrist selection must release before Shift can rearm");
    auto altDown=WindowMouse::altKey(true),altUp=WindowMouse::altKey(false);
    assert(altDown.ki.wScan==0x38 && altDown.ki.dwFlags==KEYEVENTF_SCANCODE);
    assert(altUp.ki.wScan==0x38 && altUp.ki.dwFlags==(KEYEVENTF_SCANCODE|KEYEVENTF_KEYUP));
    auto formation=[&](float pull,float grip,bool click,Pointer target) {
        hold.drive(kb,true,pull,hand.held!=0 || hand.pending(),grip);
        hand.drive(mouse,Hand::Battle,target,click,false,&hold,pull);
        assert(!(kb.key && kb.alt));
    };
    formation(0,0,false,a);formation(1,0,false,a);formation(1,0,false,a);
    assert(hold.indicator()==1);
    formation(1,.8f,true,a);
    assert(!kb.key && kb.alt && hand.pending() && !hand.held);
    formation(1,.8f,true,b);
    assert(hold.indicator()==2 && mouse.held==1 && close(mouse.pos.x,a.x));
    formation(.8f,.4f,true,b);assert(kb.alt && close(mouse.pos.x,b.x));
    formation(0,0,false,b);assert(!mouse.held && kb.alt);
    formation(0,0,false,b);assert(!kb.alt && !kb.key);
    formation(0,1,false,a);formation(1,1,false,a);formation(1,1,false,a);
    assert(hold.indicator()==2);
    formation(1,0,false,a);formation(1,0,false,a);
    assert(!kb.alt && kb.key && hold.indicator()==1);
    formation(1,1,false,a);kb.active=false;formation(1,1,false,a);
    assert(!kb.alt && !kb.key && !hold.held);
    kb.active=true;formation(1,1,false,a);assert(!kb.alt);
    formation(0,0,false,a);kb.alt=true;formation(1,1,true,a);
    assert(hold.ready && hold.alt && !hold.held && mouse.held==1);
    formation(0,0,false,a);formation(0,0,false,a);assert(kb.alt);kb.alt=false;
    formation(1,1,false,a);kb.fail=true;hold.stop(kb);assert(hold.held && kb.alt);
    kb.fail=false;hold.stop(kb);assert(!hold.held && !kb.alt);
    puts("PASS  left Alt scan code, Shift handoff, both squeeze orders, simultaneous press, drag, physical Alt and focus loss");
    assert(allowPointer(true,false,false,false) && allowPointer(false,true,false,false));
    assert(!allowPointer(true,true,false,false) && !allowPointer(false,true,true,false) && !allowPointer(false,false,false,true));
    auto ctrlDown=WindowMouse::controlKey(true),ctrlUp=WindowMouse::controlKey(false);
    assert(ctrlDown.ki.wScan==0x1d && ctrlDown.ki.dwFlags==KEYEVENTF_SCANCODE);
    assert(ctrlUp.ki.wScan==0x1d && ctrlUp.ki.dwFlags==(KEYEVENTF_SCANCODE|KEYEVENTF_KEYUP));
    auto multi=[&](bool x,bool click,Pointer point) {
        hold.drive(kb,true,0,hand.held || hand.pending(),0,x);
        hand.drive(mouse,Hand::Battle,point,click,false,&hold,x?1.f:0.f);
    };
    multi(false,false,a);multi(true,true,a);
    assert(kb.ctrl && !hand.held && hand.pending());
    multi(true,true,b);assert(mouse.held==1 && close(mouse.pos.x,a.x) && hold.indicator()==3);
    multi(true,false,a);assert(kb.ctrl && !mouse.held);
    multi(true,true,b);assert(mouse.held==1 && close(mouse.pos.x,b.x));
    multi(false,false,b);assert(!mouse.held && kb.ctrl);
    multi(false,false,b);assert(!kb.ctrl && !hold.held);
    kb.ctrl=true;multi(true,true,a);assert(mouse.held==1 && !hold.held);
    multi(false,false,a);multi(false,false,a);assert(kb.ctrl);kb.ctrl=false;
    multi(true,false,a);kb.active=false;hold.drive(kb,true,0,false,0,true);
    assert(!kb.ctrl && !hold.requested);
    kb.active=true;multi(true,false,b);assert(!kb.ctrl);
    multi(false,false,b);multi(true,false,b);assert(kb.ctrl);
    hold.stop(kb);assert(!kb.ctrl);
    puts("PASS  Ctrl multi-select on two targets, early tap, release order, physical Ctrl, shortcut protection and focus recovery");
    puts("PASS  simultaneous one-frame Shift and A, cancellation on tracking loss and four chained orders");
    assert(WindowMouse::absolute(0,-1920,3840)==32776);
    assert(WindowMouse::absolute(0,0,3840)==8);
    WindowMouse sink;
    auto pos=MOUSEEVENTF_MOVE|MOUSEEVENTF_ABSOLUTE|MOUSEEVENTF_VIRTUALDESK;
    assert(sink.button(1,true).mi.dwFlags==(pos|MOUSEEVENTF_LEFTDOWN));
    assert(sink.button(1,false).mi.dwFlags==MOUSEEVENTF_LEFTUP);
    assert(sink.button(2,true).mi.dwFlags==(pos|MOUSEEVENTF_RIGHTDOWN));
    assert(sink.button(2,false).mi.dwFlags==MOUSEEVENTF_RIGHTUP);
    puts("PASS  native Windows move, right trigger click and right grip click event flags");
    puts("PASS  mouse arbitration, drag, order, focus loss and virtual desktop offsets");
    SpellMap m;
    assert(!m.parse(" S 2000 1500 1570 920 278 16") && !m.valid());
    assert(m.parse(" S 2000 1500 1570 920 278 3 1570 850 28 1600 920 28 1570 1000 20 K 9 G 1 1500 900 28 X 1 M 1"));
    assert(m.count==3 && m.extras==1 && m.resting==1 && !m.changesWheel(2) && m.changesWheel(3) && !m.changesWheel(4));
    assert(m.parse(" S 2000 1500 1570 920 278 1 1570 850 28 K 9 X 1") && m.changesWheel(1));
    assert(!m.parse(" S 2000 1500 1570 920 278 1 1570 850 28 K 9 X 2") && !m.valid());
    assert(!m.parse(" S 2000 1500 1570 920 278 1 20 10 30") && !m.valid());
    assert(m.parse(" S 2000 1500 1570 920 278 0 K 9 G 1 1570 850 28") && m.valid() && !m.count && m.resting==1);
    assert(m.target(.5f,.25f).x<0 && close(m.peek(.5f,.25f).x,.785f) && m.peek(.1f,.1f).x<0);
    assert(!m.parse(" S 2000 1500 1570 920 278 0 K 9") && !m.parse(" S 2000 1500 1570 920 278 0 K 9 G 13 1 1 1"));
    puts("PASS  spells on cooldown can be read but never cast");
    // Army abilities above the wheel: a taller window with the same wheel.
    assert(m.parse(" S 2000 1500 1570 920 278 1 1570 850 28 K 9") && m.tall()==1 && !m.rise);
    const float base=m.y,wide=m.dx;
    assert(!m.parse(" S 2000 1500 1570 920 278 2 1570 850 28 1570 600 38 K 9") && !m.valid());
    assert(m.parse(" S 2000 1500 1570 920 278 2 1570 850 28 1570 600 38 K 9 X 1 Y 238"));
    assert(close(m.tall(),516.f/278) && close(m.y,base-238/1500.f) && close(m.dy,516/1500.f) && m.dx==wide);
    assert(m.target(.5f,57.f/516).button==2 && m.target(.5f,307.f/516).button==1);
    assert(!m.parse(" S 2000 1500 1570 920 278 1 1570 850 28 K 9 Y 500") && !m.valid());
    puts("PASS  a taller window reaches the army abilities above the wheel");
    assert(m.parse(" S 2000 1500 1570 920 278 1 1570 850 28\n"));
    assert(close(m.target(.5f,.25f).x,.785f) && m.target(.5f,.5f).x<0);
    puts("PASS  spell payload validation and snap restricted to button circles");
}
// Depth stereo moves the picture by its depth. The interface in it must stay
// put in both eyes, together with the unit group numbers drawn over it.
static void testFlatHud(ID3D11Device* dev,ID3D11DeviceContext* ctx) {
    constexpr int W=1280,H=720,E=700;
    Renderer r;r.init(dev);
    D3D11_TEXTURE2D_DESC d{};
    d.Width=W;d.Height=H;d.MipLevels=d.ArraySize=d.SampleDesc.Count=1;
    d.Format=DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;d.BindFlags=D3D11_BIND_SHADER_RESOURCE;
    std::vector<unsigned> game(W*H,0xff303030u);
    // A green mark on the bar and a red one in the battlefield above it.
    for(int y=0;y<H;y++) for(int x=636;x<644;x++) {
        if(y>H*.80f && y<H*.90f) game[y*W+x]=0xff00ff00u;
        if(y>H*.30f && y<H*.45f) game[y*W+x]=0xff0000ffu;
    }
    D3D11_SUBRESOURCE_DATA init{game.data(),W*4,0};
    ComPtr<ID3D11Texture2D> image,out,read,deep;
    check(dev->CreateTexture2D(&d,&init,&image),"hud picture");
    std::vector<float> z(W*H,0.f);
    init={z.data(),W*4,0};d.Format=DXGI_FORMAT_R32_FLOAT;
    check(dev->CreateTexture2D(&d,&init,&deep),"hud depth");
    ComPtr<ID3D11ShaderResourceView> srv;check(dev->CreateShaderResourceView(deep.Get(),nullptr,&srv),"hud depth view");
    d.Width=d.Height=E;d.Format=DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;d.BindFlags=D3D11_BIND_RENDER_TARGET;
    check(dev->CreateTexture2D(&d,nullptr,&out),"hud eye");
    ComPtr<ID3D11RenderTargetView> target;check(dev->CreateRenderTargetView(out.Get(),nullptr,&target),"hud target");
    d.BindFlags=0;d.Usage=D3D11_USAGE_STAGING;d.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    check(dev->CreateTexture2D(&d,nullptr,&read),"hud read");
    Settings cfg;cfg.stereo=1;cfg.depthStrength=20;cfg.sharp=0;cfg.clean=false;cfg.fov=cfg.initialFov=78;
    r.capture(0,image.Get(),head({0,0,0,1}));
    r.currentHud.boxes[0]={.30f,.76f,.40f,.20f,1.f*W/H,.03f};
    r.groups.place(r.currentHud.boxes[0],false,true);
    r.snapshotDepth(srv.Get(),cfg);assert(r.depthValid);
    double at[2][2]{};
    for(int e=0;e<2;e++) {
        XrView v{XR_TYPE_VIEW};v.pose.orientation.w=1;v.pose.position.x=e?.032f:-.032f;
        v.fov={-.70f,.70f,.62f,-.62f};r.eyeOffset[e]={v.pose.position.x,0,0};
        r.project(r.frames[0],target.Get(),E,E,v,cfg,e);
        ctx->CopyResource(read.Get(),out.Get());
        D3D11_MAPPED_SUBRESOURCE m{};check(ctx->Map(read.Get(),0,D3D11_MAP_READ,0,&m),"hud map");
        double sum[2]{},n[2]{};
        for(int y=0;y<E;y++) {
            auto row=reinterpret_cast<unsigned*>(static_cast<char*>(m.pData)+y*m.RowPitch);
            for(int x=0;x<E;x++) for(int c=0;c<2;c++) {
                const int one=row[x]>>(c?0:8)&255,other=row[x]>>(c?8:0)&255;
                if(one>200 && other<90) {sum[c]+=x;++n[c];}
            }
        }
        ctx->Unmap(read.Get(),0);
        for(int c=0;c<2;c++) {assert(n[c]>50);at[e][c]=sum[c]/n[c];}
    }
    printf("      between the eyes: unit bar %.2f px, battlefield %.2f px\n",at[1][0]-at[0][0],at[1][1]-at[0][1]);
    assert(std::abs(at[1][0]-at[0][0])<.5 && std::abs(at[1][1]-at[0][1])>3);
    puts("PASS  depth stereo leaves the interface and its unit numbers in one place for both eyes");
}
static void testModels(ID3D11Device* dev,ID3D11DeviceContext* ctx) {
    Renderer r;r.init(dev);
    assert(r.modelsEnabled);
    constexpr int w=960,h=540;
    D3D11_TEXTURE2D_DESC d{};
    d.Width=w;d.Height=h;d.MipLevels=d.ArraySize=d.SampleDesc.Count=1;
    d.Format=DXGI_FORMAT_B8G8R8A8_UNORM_SRGB;
    d.BindFlags=D3D11_BIND_RENDER_TARGET;
    ComPtr<ID3D11Texture2D> tex,read;
    ComPtr<ID3D11RenderTargetView> target;
    check(dev->CreateTexture2D(&d,nullptr,&tex),"model target");
    check(dev->CreateRenderTargetView(tex.Get(),nullptr,&target),"model RTV");
    d.Usage=D3D11_USAGE_STAGING;d.CPUAccessFlags=D3D11_CPU_ACCESS_READ;d.BindFlags=0;
    check(dev->CreateTexture2D(&d,nullptr,&read),"model readback");
    std::vector<unsigned> background(w*h,getenv("BVR_FAINT")?0xff5a7ba0u:0xff112237u);
    ctx->UpdateSubresource(tex.Get(),0,nullptr,background.data(),w*4,0);
    const Pose viewer{{},head({0,0,0,1})};
    r.capture(0,tex.Get(),viewer.axes);
    XrView view{XR_TYPE_VIEW};view.pose.orientation.w=1;
    view.fov={-.62f,.62f,.382f,-.382f};
    Settings cfg;
    Wrist wrist;
    wrist.grips[0]={{.14f,.20f,.095f,.964f},{-.132f,-.032f,-.36f}};
    wrist.grips[1]={{.14f,-.20f,-.095f,.964f},{.132f,-.032f,-.36f}};
    wrist.tracked[0]=wrist.tracked[1]=wrist.aimValid=true;
    wrist.rayStart={.139f,.005f,-.397f};
    wrist.ray=V{-.153f,.24f,-1}.unit();
    for(int style:{Controls::Quest,Controls::Bones}) {
        cfg.controls.model=style;cfg.controls.laser.opacity=style!=Controls::Bones?0:getenv("BVR_FAINT")?0:2;
        if(getenv("BVR_PREVIEW")) {wrist.bDown=wrist.xDown=true;wrist.rightPull=.8f;wrist.stickPos[0]={1,.4f};}
        for(int i=0;i<40;i++) r.scene.build(wrist,cfg.controls,viewer,true,0,.02f);
        wrist.bDown=wrist.xDown=false;wrist.stickPos[0]={};
        assert(r.scene.limbCount()==(style==Controls::Bones?30:12) && r.scene.beam && close(r.scene.beamEnd.z,-20));
        assert(r.scene.ghosts==(style==Controls::Bones?30u:0u) && r.scene.parts.size()==2+r.scene.mist);
        if(style==Controls::Bones) {
            assert((r.scene.beamStart-r.scene.indexTip).dot(r.scene.beamStart-r.scene.indexTip)<1e-8f);
            assert((r.scene.indexTip-r.scene.indexBase).unit().dot((r.scene.beamEnd-r.scene.beamStart).unit())>.99999f);
            auto old=r.scene.indexTip;
            wrist.rightPull=1;r.scene.build(wrist,cfg.controls,viewer,true);
            assert((old-r.scene.indexTip).dot(old-r.scene.indexTip)<1e-8f);
            wrist.rightPull=0;
            puts("PASS  fingertip points at the laser endpoint and stays extended through a drag");
        }
        double prev=0;
        for(int eye=0;eye<2;eye++) {
            view.pose.position.x=eye?.03f:-.03f;
            r.project(r.frames[0],target.Get(),w,h,view,cfg);
            assert(r.modelsEnabled);
            ctx->CopyResource(read.Get(),tex.Get());
            D3D11_MAPPED_SUBRESOURCE m{};
            check(ctx->Map(read.Get(),0,D3D11_MAP_READ,0,&m),"model pixel read");
            double sum=0;int count=0;
            for(int y=0;y<h;y++) {
                auto row=reinterpret_cast<unsigned*>(static_cast<char*>(m.pData)+y*m.RowPitch);
                for(int x=0;x<w;x++) if(((row[x]>>8)&255)>90) {sum+=x;count++;}
            }
            if(getenv("BVR_PREVIEW") && eye==0) {
                FILE* f=nullptr;
                assert(!fopen_s(&f,style?"build/skeleton.bmp":"build/quest.bmp","wb"));
                BITMAPINFOHEADER info{};info.biSize=sizeof(info);info.biWidth=w;info.biHeight=-h;
                info.biPlanes=1;info.biBitCount=32;
                BITMAPFILEHEADER hdr{};hdr.bfType=0x4d42;hdr.bfOffBits=sizeof(hdr)+sizeof(info);
                hdr.bfSize=hdr.bfOffBits+w*h*4;
                fwrite(&hdr,sizeof(hdr),1,f);fwrite(&info,sizeof(info),1,f);
                for(int y=0;y<h;y++) fwrite(static_cast<char*>(m.pData)+y*m.RowPitch,4,w,f);
                fclose(f);
            }
            ctx->Unmap(read.Get(),0);
            assert(getenv("BVR_FAINT") || (count>3500 && count<w*h/2));
            if(eye && !getenv("BVR_FAINT")) assert(prev>sum/count+30);
            prev=sum/count;
        }
    }
    auto ghostLight=[&](int opacity) {
        cfg.controls.laser.opacity=opacity;
        r.scene.build(wrist,cfg.controls,viewer,true);
        r.project(r.frames[0],target.Get(),w,h,view,cfg);
        ctx->CopyResource(read.Get(),tex.Get());
        D3D11_MAPPED_SUBRESOURCE m{};
        check(ctx->Map(read.Get(),0,D3D11_MAP_READ,0,&m),"transparency read");
        int sum=0;
        for(int y=0;y<h;y++) {
            auto row=reinterpret_cast<unsigned*>(static_cast<char*>(m.pData)+y*m.RowPitch);
            for(int x=0;x<w;++x) sum+=(row[x]>>8)&255;
        }
        ctx->Unmap(read.Get(),0);
        return sum;
    };
    int faint=ghostLight(0),medium=ghostLight(1),solid=ghostLight(3);
    printf("      hand light %d %d %d\n",faint,medium,solid);
    assert(medium>faint+3000 && solid>medium+10000);
    puts("PASS  ghost hand transparency measured across three opacity settings");
    // The vapour appears, stays near the hands, moves on and leaves with them.
    cfg.controls.laser.opacity=0;
    float reach=0;V wasAt{};
    for(int i=0;i<240;i++) {
        r.scene.build(wrist,cfg.controls,viewer,true,0,.014f);
        if(i<20) continue;
        assert(r.scene.mist>10 && r.scene.mist<=UINT(TrackedScene::wispCount) && r.scene.parts.size()<=ModelPass::maxParts);
        for(auto& w:r.scene.wisps) if(w.life>0) {
            V a=w.pos-vec(wrist.grips[0].position),b=w.pos-vec(wrist.grips[1].position);
            reach=std::max(reach,std::sqrt(std::min(a.dot(a),b.dot(b))));
        }
        if(i==100) wasAt=r.scene.wisps[3].pos;
        if(i==101) {V d=r.scene.wisps[3].pos-wasAt;assert(d.dot(d)>0);}
    }
    assert(reach>.03f && reach<.25f);
    wrist.tracked[0]=wrist.tracked[1]=false;
    for(int i=0;i<300;i++) r.scene.build(wrist,cfg.controls,viewer,true,0,.014f);
    assert(!r.scene.mist);
    wrist.tracked[0]=wrist.tracked[1]=true;
    printf("PASS  %d light wisps stay within %.0f cm of the hands and fade when tracking stops\n",TrackedScene::wispCount,reach*100);
    {
        // A unit under control: a sword and a guard in skeletal hands, three
        // bars above the left hand and no laser until the unit shoots.
        cfg.controls.laser.opacity=2;
        auto& f=r.scene.fighter;
        wrist.leftGrip=1;f.on=f.sword=f.block=true;f.health=.7f;f.stamina=.4f;f.ammo=.9f;
        const auto left=wrist.grips[0],right=wrist.grips[1];
        // Fists upright, as the runtime reports a held sword.
        wrist.grips[1].orientation={.50f,-.16f,-.06f,.85f};wrist.grips[1].position={.17f,-.10f,-.55f};
        wrist.grips[0].orientation={.42f,.10f,.05f,.90f};wrist.grips[0].position={-.17f,-.05f,-.50f};
        for(int i=0;i<60;i++) r.scene.build(wrist,cfg.controls,viewer,false,0,.014f);
        assert(!r.scene.beam && !r.scene.marker && r.scene.parts.size()<=ModelPass::maxParts);
        const auto parts=r.scene.parts.size()-r.scene.mist;assert(parts==5+12+6);
        const V tip=r.scene.parts[0].centre+r.scene.parts[0].z,hand=vec(wrist.grips[1].position);
        assert(tip.y>hand.y+.45f && (tip-hand).unit().dot(head(wrist.grips[1].orientation).forward.unit())>.999f);
        r.project(r.frames[0],target.Get(),w,h,view,cfg);assert(r.modelsEnabled);
        ctx->CopyResource(read.Get(),tex.Get());
        D3D11_MAPPED_SUBRESOURCE m{};check(ctx->Map(read.Get(),0,D3D11_MAP_READ,0,&m),"sword");
        if(getenv("BVR_PREVIEW")) {
            FILE* o=nullptr;fopen_s(&o,"build/sword.ppm","wb");fprintf(o,"P6 %d %d 255\n",w,h);
            for(int y=0;y<h;y++) for(int x=0;x<w;x++) {
                auto c=reinterpret_cast<unsigned*>(static_cast<char*>(m.pData)+y*m.RowPitch)[x];
                fputc(c>>16&255,o);fputc(c>>8&255,o);fputc(c&255,o);
            }
            fclose(o);
        }
        ctx->Unmap(read.Get(),0);
        // Shooting: the laser is back and reaches as far as the shot.
        f.sword=f.block=false;f.beam=true;
        const V place=wrist.rayStart+wrist.ray*40;
        r.scene.build(wrist,cfg.controls,viewer,true,0,.014f,&place);
        assert(r.scene.beam && r.scene.marker==2 && close(r.scene.beamEnd.z,place.z));
        assert(r.scene.parts.size()<=ModelPass::maxParts);
        wrist.leftGrip=0;f={};wrist.grips[0]=left;wrist.grips[1]=right;
        r.scene.build(wrist,cfg.controls,viewer,true);
        puts("PASS  sword, guard and strength bars of a unit under control");
    }
    cfg.controls.model=Controls::Hidden;
    r.scene.build(wrist,cfg.controls,viewer,true);
    assert(r.scene.parts.size()==2 && r.scene.marker && !r.scene.handParts);
    {
        auto& icon=r.mapCursor;
        assert(icon.load(dev,LoadCursorW(nullptr,MAKEINTRESOURCEW(32512))));
        assert(icon.view && icon.changes==1 && icon.hotX<.5f);
        assert(icon.load(dev,LoadCursorW(nullptr,MAKEINTRESOURCEW(32515))));
        assert(icon.changes==2 && icon.hotX>.2f);
        // The same picture again costs no new texture.
        assert(icon.load(dev,LoadCursorW(nullptr,MAKEINTRESOURCEW(32515))) && icon.changes==2 && icon.size>0);
        {
            // WH3 draws in a child of its window, and only the outer one can
            // be in front. 0.46.0 compared the two and never showed a cursor.
            HWND outer=CreateWindowExW(0,L"STATIC",L"Game",WS_OVERLAPPEDWINDOW|WS_VISIBLE,60,60,320,240,nullptr,nullptr,nullptr,nullptr);
            HWND inner=CreateWindowExW(0,L"STATIC",L"Warscape",WS_CHILD|WS_VISIBLE,0,0,300,200,outer,nullptr,nullptr,nullptr);
            HWND other=CreateWindowExW(0,L"STATIC",L"Other",WS_OVERLAPPEDWINDOW,60,60,320,240,nullptr,nullptr,nullptr,nullptr);
            assert(outer && inner && other);
            assert(sameWindow(inner,outer) && sameWindow(outer,inner) && sameWindow(inner,inner));
            assert(!sameWindow(inner,other) && !sameWindow(inner,nullptr) && !sameWindow(nullptr,outer));
            SetForegroundWindow(outer);
            SetCursor(LoadCursorW(nullptr,MAKEINTRESOURCEW(32512)));
            MapCursor live;
            live.update(dev,inner,true);
            // Windows may refuse to bring a test window to the front.
            const bool front=GetForegroundWindow()==outer;
            assert(front==MapCursor::inFront(inner));
            if(front) assert(strcmp(live.state,"other window"));
            else assert(!live.active);
            printf("Cursor of a game that draws in a child window | in front %d | %s\n",int(front),live.state);
            DestroyWindow(other);DestroyWindow(outer);
        }
        icon.active=true;cfg.campaign=true;
        V location={0,0,-2};
        r.scene.build(wrist,cfg.controls,viewer,true,2,0,&location);
        r.scene.placeIcon(viewer,.1f,.75f);
        auto& iconQuad=r.scene.parts.back();
        V error=iconQuad.centre+iconQuad.x*(-.8f)+iconQuad.y*(-.5f)-location;
        assert(r.scene.marker==2 && iconQuad.z.x==7 && error.dot(error)<1e-8f);
        r.project(r.frames[0],target.Get(),w,h,view,cfg);
        assert(r.modelsEnabled);
        auto pixelsAtTarget=[&]() {
            ctx->CopyResource(read.Get(),tex.Get());
            D3D11_MAPPED_SUBRESOURCE m{};
            check(ctx->Map(read.Get(),0,D3D11_MAP_READ,0,&m),"campaign cursor read");
            std::vector<unsigned> pixels;
            for(int y=h/2-50;y<h/2+50;y++) {
                auto row=reinterpret_cast<unsigned*>(static_cast<char*>(m.pData)+y*m.RowPitch);
                pixels.insert(pixels.end(),row+w/2-70,row+w/2+70);
            }
            ctx->Unmap(read.Get(),0);return pixels;
        };
        auto cross=pixelsAtTarget();
        assert(icon.load(dev,LoadCursorW(nullptr,MAKEINTRESOURCEW(32512))));
        r.project(r.frames[0],target.Get(),w,h,view,cfg);
        assert(cross!=pixelsAtTarget());
        r.scene={};r.pointer={.5f,.5f};
        r.project(r.frames[0],target.Get(),w,h,view,cfg);
        auto mouseIcon=pixelsAtTarget();
        icon.update(dev,nullptr,false);assert(!icon.active && !strcmp(icon.state,"not wanted"));
        r.project(r.frames[0],target.Get(),w,h,view,cfg);
        assert(mouseIcon!=pixelsAtTarget());
        r.pointer={};
        cfg.campaign=false;r.scene.build(wrist,cfg.controls,viewer,true);
        assert(!r.scene.iconMarker && r.scene.marker==1);
        puts("PASS  Windows campaign cursor changes, laser hotspot, ground ring and fallback");
        // The rings behind the hands: every shade from black to pale blue,
        // and inside a see-through view of the wheel in the game picture.
        std::vector<unsigned> game(w*h,0xffb08a5cu);
        const int cx=w*3/4,cy=h/2,side=h/3;
        for(int y=0;y<side;y++) for(int x=0;x<side;x++) {
            float a=x-side*.5f,b=y-side*.5f,d=std::sqrt(a*a+b*b)/side;
            game[(cy-side/2+y)*w+cx-side/2+x]=d<.16f?0xfff0d020u:d<.40f && std::fmod(std::atan2(b,a)*1.9f+9.f,1.5f)<.8f?0xff60d0e0u:0xff203040u;
        }
        ctx->UpdateSubresource(tex.Get(),0,nullptr,game.data(),w*4,0);
        r.capture(0,tex.Get(),viewer.axes);
        const bool show=getenv("BVR_PREVIEW")!=nullptr;
        if(show) cfg.controls.model=Controls::Quest;
        bool aimed=wrist.aimValid;wrist.aimValid=false;
        auto shoot=[&](float fade,float gaze) {
            for(int i=0;i<2;i++) {
                auto& p=wrist.portals[i];
                p.place=Wrist::portalAt(wrist.grips[i])+(show?V{0,.01f,-.20f}:V{});p.filled=i!=0 || !show;p.fade=fade;p.gaze=gaze;
                p.crop.x=float(cx-side/2)/w;p.crop.y=float(cy-side/2)/h;p.crop.dx=float(side)/w;p.crop.dy=float(side)/h;
            }
            for(int i=0;i<30;i++) r.scene.build(wrist,cfg.controls,viewer,true,0,.02f);
            assert(r.scene.rings==(fade>0?2u:0u));
            view.pose.position.x=0;
            r.project(r.frames[0],target.Get(),w,h,view,cfg);
            assert(r.modelsEnabled);
            ctx->CopyResource(read.Get(),tex.Get());
            D3D11_MAPPED_SUBRESOURCE m{};
            check(ctx->Map(read.Get(),0,D3D11_MAP_READ,0,&m),"ring read");
            std::vector<unsigned> out(w*h);
            for(int y=0;y<h;y++) memcpy(&out[y*w],static_cast<char*>(m.pData)+y*m.RowPitch,w*4);
            ctx->Unmap(read.Get(),0);
            return out;
        };
        auto none=shoot(0,0),rings=shoot(1,0),near_=shoot(1,1);
        auto count=[&](const std::vector<unsigned>& a) {
            int n[4]{};
            for(size_t i=0;i<a.size();i++) if(a[i]!=none[i]) {
                const int blue=a[i]&255,green=a[i]>>8&255,red=a[i]>>16&255;
                ++n[0];
                n[1]+=green<52 && blue<58;n[2]+=green>70 && green<175 && red<green-35;n[3]+=blue>205 && green>195;
            }
            return std::array<int,4>{n[0],n[1],n[2],n[3]};
        };
        auto a=count(rings),b=count(near_);
        printf("      wrist rings %d pixels | black %d, teal %d, pale %d | looked at %d pixels\n",a[0],a[1],a[2],a[3],b[0]);
        if(show) {
            int n=0;
            for(auto* p:{&rings,&near_}) {
                FILE* f=nullptr;assert(!fopen_s(&f,n++?"build/ring2.ppm":"build/ring1.ppm","wb"));
                fprintf(f,"P6 %d %d 255\n",w,h);for(auto v:*p) {v=(v>>16&255)|(v&0xff00)|(v&255)<<16;fwrite(&v,1,3,f);}
                fclose(f);
            }
        } else assert(a[1]>a[0]/100 && a[2]>a[0]/40 && a[3]>a[0]/100 && b[0]>a[0]*1.2f);
        for(auto& p:wrist.portals) p={};
        wrist.aimValid=aimed;cfg.controls.model=Controls::Hidden;
        puts("PASS  wrist rings mix black to pale blue around a see-through wheel and swell when looked at");
        ctx->UpdateSubresource(tex.Get(),0,nullptr,background.data(),w*4,0);
        r.capture(0,tex.Get(),viewer.axes);
        r.scene.build(wrist,cfg.controls,viewer,true);
    }
    auto ringPixels=[&](int ring,int tone=0) {
        wrist.orderRing=ring;
        r.scene.build(wrist,cfg.controls,viewer,true);
        r.project(r.frames[0],target.Get(),w,h,view,cfg);
        ctx->CopyResource(read.Get(),tex.Get());
        D3D11_MAPPED_SUBRESOURCE m{};
        check(ctx->Map(read.Get(),0,D3D11_MAP_READ,0,&m),"queue reticle");
        int gold=0;
        for(int y=0;y<h;++y) {
            auto row=reinterpret_cast<unsigned*>(static_cast<char*>(m.pData)+y*m.RowPitch);
            for(int x=0;x<w;++x) {
                auto red=(row[x]>>16)&255;
                if(tone==2 ? red<110 && ((row[x]>>8)&255)>140 && (row[x]&255)>235 :
                    (tone?red<100:red>235) && ((row[x]>>8)&255)>205 && (row[x]&255)<160) ++gold;
            }
        }
        ctx->Unmap(read.Get(),0);
        return gold;
    };
    auto& laser=cfg.controls.laser;
    for(int style=0;style<3;++style) {
        laser.reticle=style;
        assert(ringPixels(3,2)>ringPixels(0,2)+20);
        int idle=ringPixels(0);assert(ringPixels(1)>idle+20);
        assert(ringPixels(2,true)>ringPixels(0,true)+20 && ringPixels(2)<=idle+2);
    }
    wrist.orderRing=0;
    puts("PASS  blue Ctrl, gold Shift and green Alt rings visible on ring, cross and dot in GPU readback");
    laser.range=2;laser.width=3;laser.colour=2;laser.reticle=1;
    r.scene.build(wrist,cfg.controls,viewer,true);
    assert(r.scene.parts.size()==2 && close(r.scene.beamEnd.z,-80));
    auto end=r.scene.beamEnd;
    wrist.oriented[0]=wrist.oriented[1]=true;
    wrist.aims[0].orientation.w=wrist.aims[1].orientation.w=1;
    cfg.controls.model=Controls::Quest;
    r.scene.build(wrist,cfg.controls,viewer,true);
    TrackedScene::Limb idle[12];
    for(int k=0;k<12;k++) {assert(r.scene.limbs[k].size()==1);idle[k]=r.scene.limbs[k][0];}
    wrist.aDown=true;wrist.leftClick=true;wrist.stickPos[1]={1,0};
    r.scene.build(wrist,cfg.controls,viewer,true);
    auto changed=[&](int i) {
        float d=0;for(int a=0;a<3;a++) for(int b=0;b<4;b++) d+=std::abs(idle[i].row[a][b]-r.scene.limbs[i][0].row[a][b]);
        return d>1e-6f;
    };
    // The left stick is pressed, A is down and the right stick leans over.
    const int R=TrackedScene::RightPart;
    assert(changed(5) && changed(R+1) && changed(R+5));
    for(int k:{0,1,2,3,4,R,R+2,R+3,R+4}) assert(!changed(k));
    wrist.aDown=wrist.leftClick=false;wrist.stickPos[1]={};
    puts("PASS  rendered A button, thumbstick travel and stick click respond independently");
    float before=r.scene.limbs[0][0].row[1][2];
    laser.pitch=90;
    r.scene.build(wrist,cfg.controls,viewer,true);
    assert(close(end.x,r.scene.beamEnd.x) && close(end.z,r.scene.beamEnd.z));
    assert(std::abs(before-r.scene.limbs[0][0].row[1][2])>1e-3f);
    laser.pitch=1;
    assert(close(TrackedScene::aligned({0,0,0,1},laser,true).forward.y,.0174524f));
    laser.pitch=0;laser.yaw=90;
    auto rotated=TrackedScene::aligned({0,0,0,1},laser,true);
    assert(close(rotated.forward.x,1) && close(rotated.up.y,1));
    laser.yaw=0;laser.roll=90;
    rotated=TrackedScene::aligned({0,0,0,1},laser,true);
    assert(close(rotated.right.y,1) && close(rotated.forward.z,-1));
    laser.reticle=2;cfg.controls.model=Controls::Hidden;
    r.scene.build(wrist,cfg.controls,viewer,true,2);
    assert(r.scene.parts.size()==2 && close(r.scene.beamEnd.z,-2));
    puts("PASS  selectable reticles, 80 m endpoint, model-only rotation and 2 m HUD");
    wrist.suspend();r.scene.build(wrist,cfg.controls,viewer,true);assert(r.scene.parts.empty());
    puts("PASS  stereoscopic mesh readback, Quest shells, skeletons, laser and tracking loss");
    wrist.visible=wrist.magic=true;
    wrist.panel.place({0,-.15f,-.50f},viewer.pos);
    wrist.panel.right={.24f,0,0};wrist.panel.up={0,.24f,0};
    wrist.dwell.u=wrist.dwell.v=.5f;wrist.dwell.slot=1;
    assert(wrist.crop.parse(" S 2000 1500 1570 920 278 1 1570 920 28 K 2"));
    view.pose.position={};
    int previous=-1;
    for(float progress:{.1f,.5f,.9f}) {
        wrist.dwell.progress=progress;
        assert(r.overlay.update(dev,ctx,wrist,viewer,cfg,{w,h},true));
        r.project(r.frames[0],target.Get(),w,h,view,cfg);
        ctx->CopyResource(read.Get(),tex.Get());
        D3D11_MAPPED_SUBRESOURCE m{};
        check(ctx->Map(read.Get(),0,D3D11_MAP_READ,0,&m),"dwell read");
        int green=0;
        for(int y=h/2-44;y<h/2+44;y++) {
            auto row=reinterpret_cast<unsigned*>(static_cast<char*>(m.pData)+y*m.RowPitch);
            for(int x=w/2-44;x<w/2+44;x++) if(((row[x]>>8)&255)>210) ++green;
        }
        ctx->Unmap(read.Get(),0);
        assert(green>previous+50);previous=green;
    }
    puts("PASS  spell timer fills progressively at 10, 50 and 90 percent");
}
int main() {
    setvbuf(stdout,nullptr,_IONBF,0);
    DesktopChord chord;
    assert(!chord.update(true,true,true));
    assert(!chord.update(true,true,false) && chord.update(true,true,true) && !chord.update(true,true,true));
    assert(!chord.update(false,true,false) && !chord.update(true,true,true));
    assert(!chord.update(true,false,false) && !chord.update(true,false,true) && !chord.update(true,true,true));
    puts("PASS  Ctrl+Space and desktop gamepad guard held buttons, focus changes and reconnection");
    testHand();
    testPipeline();
    testLink();
    XrView views[2]{};
    for(int i=0;i<2;i++) {
        views[i].pose={{0,0,0,1},{1+(i?.032f:-.032f),1.5f,3}};
        views[i].fov={-.78539816f,.78539816f,.78539816f,-.78539816f};
    }
    Pose mid=centre(views);
    for(int hz:{44,72,90,120}) for(int n=0;n<=5;++n) for(bool live:{false,true}) {
        Settings cfg;cfg.liveLook=live;cfg.controls.headSmooth=n;
        MotionFilter filter;
        XrView eyes[2]={views[0],views[1]};
        Basis source=mid.axes;
        float lastAngle=0,lastRequest=0;
        constexpr float deg=3.14159265f/180.f;
        for(int i=0;i<=hz*2;++i) {
            float angle=i*60*deg/hz;
            for(auto& eye:eyes) eye.pose.orientation={0,-std::sin(angle/2),0,std::cos(angle/2)};
            auto next=headMotion(filter,cfg,eyes,1+1000000000LL*i/hz,true);
            // Hold a camera frame across several submissions, updating at about 10 Hz.
            auto p=projection(source,eyes[0],1,cfg);
            V ray=source.right*p.forward[0]+source.up*p.forward[1]+source.forward*p.forward[2];
            float seen=std::atan2(ray.x,-ray.z)/deg;
            float request=std::atan2(next.axes.forward.x,-next.axes.forward.z)/deg;
            if(i && (live || i>hz/2)) assert(std::abs((seen-lastAngle)*hz-60)<.02f);
            if(i>hz/2) assert(std::abs((request-lastRequest)*hz-60)<.02f);
            if(i%(hz/10)==0) source=next.axes;
            lastAngle=seen;lastRequest=request;
        }
        headMotion(filter,cfg,eyes,3000000000LL,false);
        assert(!filter.previous && !cfg.correction.raw.forward.z);
    }
    puts("PASS  steady 60 deg/s yaw with slow source updates at 44, 72, 90 and 120 Hz across all smoothing levels");
    {
        CapturePose capture;
        Pose slight=mid;slight.axes=yawBasis(mid.axes,.001f);
        capture.select(mid,true,true);
        assert(capture.select(slight,true,true).axes.forward.x>.0009f);
        MotionTiming budget;
        using namespace std::chrono;
        MotionTiming::Stamp t{};
        budget.reply({},-1,0,0,10,20,2);
        budget.frame({},t);
        budget.publish();budget.publish();budget.publish();
        budget.reply({},-1,2,1,12,24,3);
        budget.frame({},t+milliseconds(27),7,0,20,t+milliseconds(12),t+milliseconds(21));
        assert(budget.finish(.01) && budget.latest.longGaps==1 && budget.latest.outside==12 &&
               budget.latest.setup==2 && budget.latest.submit==6 && budget.latest.blocked==7);
        assert(budget.latest.ticks==4 && budget.latest.misses==1);
        assert(budget.latest.sent==3 && budget.latest.replies==1 && budget.latest.processed==2 &&
               budget.latest.skipped==2 && budget.latest.behind==1);
        puts("PASS  distinct camera request, Lua processing and native reply counts");
        puts("PASS  frame budget distinguishes hook interval, XR wait, CPU setup and submission");
        MotionTiming stats;
        for(int i=0;i<=360;++i) {
            if(i%2==0) stats.reply(yawBasis(mid.axes,float(i/8)*.01f).forward,i%8==0);
            bool complete=stats.frame(yawBasis(mid.axes,i*.005f).forward,
                MotionTiming::Stamp{}+std::chrono::duration_cast<MotionTiming::Clock::duration>(std::chrono::nanoseconds(i*1000000000LL/72)));
            assert(complete==(i==360));
        }
        auto& w=stats.latest;
        assert(w.rate(w.frames)==72 && w.rate(w.replies)==36 && w.rate(w.turns)==9 && w.rate(w.heads)==72);
        assert(w.moves==45 && w.peak>13.8 && w.peak<14);
        puts("PASS  distinguish 72 XR submissions, 36 Lua replies and 9 camera direction changes per second");
    }
    {
        Settings cfg;cfg.hudLift=0;cfg.fov=cfg.initialFov=90;
        Frame f;f.valid=true;f.axes=mid.axes;f.aspect=1;
        V d{.5f,.25f,-1};
        auto aim=[&]() {return pointAt(f,views,cfg,0,mid.pos,d);};
        assert(close(aim().x,.75f)&&close(aim().y,.375f));
        for(int n=0;n<=5;n++) {
            MotionFilter look,aimFilter;
            V pos=mid.pos,dir=mid.axes.forward,handPos=mid.pos,handRay=mid.axes.forward;
            look.apply(pos,dir,1,n,false);aimFilter.apply(handPos,handRay,1,n,true);
            dir=V{.008f,.003f,-1}.unit();handRay=V{.032f,.02f,-1}.unit();
            look.apply(pos,dir,12500001,n,false,.009f);aimFilter.apply(handPos,handRay,12500001,n,true);
            cfg.correction={mid.axes,tilt(level(dir),look.bank)};
            auto proj=projection(mid.axes,views[0],1,cfg);
            auto hit=pointAt(f,views,cfg,0,handPos,handRay);
            auto axis=[&](int i) {return proj.forward[i]*(-handRay.z)+proj.right[i]*handRay.x+proj.up[i]*handRay.y;};
            assert(close(hit.x,.5f+.5f*axis(0)/axis(2)) && close(hit.y,.5f-.5f*axis(1)/axis(2)));
        }
        cfg.correction={};
        puts("PASS  projection and filtered laser hit agree at every strength");
        for(int range=0;range<4;range++) {
            cfg.controls.laser.range=range;cfg.terrain=6;
            V emitter=mid.pos+V{.2f,0,-.3f};
            auto hit=pointAt(f,views,cfg,0,emitter,{0,0,-1});
            assert(close(hit.x,.5f+.1f/cfg.reach()));
        }
        puts("PASS  offset controller targets match selected beam depth including terrain");
        cfg.viewPercent=120;assert(close(aim().x,.8f));
        cfg.overview=true;assert(close(aim().x,.5f+.25f/.68f));
        d={1,0,-1};assert(aim().x<0);
        d={0,0,1};assert(aim().x<0);
        puts("PASS  hand aim matches scene zoom and overview, ignoring margins and rear rays");
    }
    auto oldViews=views[0];
    auto oldRight=views[1];
    for(int i=0;i<2;i++) {
        float half=i?.032f:-.032f;
        views[i].pose.position={1+half*.8660254f,1.5f+half*.5f,3};
        views[i].pose.orientation={0,0,.25881905f,.96592583f};
    }
    assert(close(stereoRoll(views),.52359878f));
    Settings rollTest;
    rollTest.initialFov=105;
    auto rollProjection=projection(mid.axes,views[0],16.f/9,rollTest,{},3840,2160,{},false,stereoRoll(views));
    assert(close(rollProjection.right[1],.5f));
    // A ray aimed at the same fixed landmark should keep its source coordinates
    // while a viewer tilts either ear. Include the actual eye quaternion in the test.
    for(float angle:{-.72f,-.25f,.25f,.72f}) {
        XrView test=views[0];
        test.pose.orientation={0,0,std::sin(angle*.5f),std::cos(angle*.5f)};
        auto ray=head(test.pose.orientation).local({.4f,0,-1});
        auto p=projection(mid.axes,test,16.f/9,rollTest,{},3840,2160,{},false,angle);
        assert(close((ray.x*p.right[1]+ray.y*p.up[1]+p.forward[1]-p.coverage[2])/p.coverage[1],-.04f));
        assert(close(ray.x*p.right[0]+ray.y*p.up[0]+p.forward[0],.4f));
    }
    puts("PASS  fixed landmark aligned to world horizon across four left and right tilts");
    cycleRoll(rollTest);assert(rollTest.roll==0);
    cycleRoll(rollTest);assert(rollTest.roll==-100);
    rollTest.stereo=1;
    auto tiltStereo=projection(mid.axes,views[0],16.f/9,rollTest,{},3840,2160,vec(views[0].pose.position)-mid.pos,true,stereoRoll(views));
    assert(tiltStereo.disparity[0]<0 && tiltStereo.disparity[1]<0);
    rollTest.overview=true;
    auto hud=projection(mid.axes,views[0],16.f/9,rollTest,{},3840,2160,vec(views[0].pose.position)-mid.pos,true,stereoRoll(views));
    assert(close(hud.panel[2],-.016f) && hud.disparity[2]==0);
    rollTest.overview=false;
    {
        CapturePose anchor;
        auto tiny=mid;
        tiny.pos.x+=.0005f;
        tiny.axes=level({.002f,0,-.999998f});
        anchor.select(mid,true);
        auto held=anchor.select(tiny,true);
        assert(held.axes.forward.x==0 && held.pos.x==mid.pos.x && anchor.kept==1);
        auto eye=views[0];eye.pose.orientation={0,-.001f,0,.9999995f};
        auto rays=projection(held.axes,eye,1,Settings{});
        assert(rays.forward[0]>.0019f);
        tiny.pos.y+=.002f;
        assert(anchor.select(tiny,true).pos.y==tiny.pos.y);
        tiny.axes=level({.01f,0,-.99995f});
        assert(anchor.select(tiny,true).axes.forward.x>.009f);
        assert(anchor.select(mid,false).pos.y==mid.pos.y && !anchor.valid);
        puts("PASS  stable capture still follows eye rotation, intentional lean and large turns");
    }
    {
        CaptureHistory h;
        for(int i=0;i<9;++i) {
            CaptureHistory::Stamp s{yawBasis(mid.axes,i*.01f),float(i),78+i,78};
            auto matched=h.match(s,1);
            assert(matched.yaw==float(std::max(i-1,0)) && matched.fov==78+matched.yaw);
        }
        assert(h.match({mid.axes,9,90,90},2).yaw==7);
        assert(h.match({mid.axes,10,90,90},0).yaw==10);
        puts("PASS  camera metadata alignment without skipping commands, including FoV changes");
    }
    Settings defaults;
    defaults.read(fs::absolute(L"mod\\settings.ini").wstring());
    assert(defaults.overlap==Settings::Early && defaults.fastEyes && defaults.detail==3 && defaults.initialFov==78 && defaults.clean && defaults.eyePercent==100);
    float clear=defaults.centreDensity(3840,2160);
    defaults.setDetail(1);
    assert(defaults.detail==1 && defaults.initialFov==94 && clear>1.32f*defaults.centreDensity(3840,2160));
    float fine=defaults.centreDensity(3840,2160);
    defaults.setDetail(2);
    assert(defaults.initialFov==84 && defaults.centreDensity(3840,2160)>fine*1.18f);
    defaults.setDetail(0);
    assert(defaults.fov==105 && fine>defaults.centreDensity(3840,2160)*1.21f);
    defaults.changeFov(-1);defaults.setDetail(1);
    assert(defaults.fov==89 && defaults.initialFov==94);
    Frame saved;saved.cameraFov=100;saved.baseFov=105;saved.lens(defaults);
    assert(defaults.fov==100 && defaults.initialFov==105);
    defaults.read(fs::absolute(L"mod\\settings.ini").wstring());
    puts("PASS  scene detail increases angular sampling, retains zoom and uses matched lens for pending captures");
    assert(defaults.stereo==3 && Settings{}.stereo==1 && defaults.depthStrength==10 && defaults.poseStream && defaults.eyeLimit==150);
    assert(defaults.roll==100 && defaults.turnSpeed==60 && defaults.controllers && defaults.eyePercent==100);
    for(int n:{75,60,40,150,125,100}) {defaults.cycleEye(100);assert(defaults.eyePercent==n);}
    defaults.eyePercent=125;
    for(int n:{100,75,60,40,150,125}) {defaults.cycleEye(125);assert(defaults.eyePercent==n);}
    defaults.eyePercent=defaults.eyeLimit=100;
    for(int n:{75,60,40,100}) {defaults.cycleEye(100);assert(defaults.eyePercent==n);}
    defaults.zoom(14);assert(defaults.viewPercent==155);
    assert(close(projection(mid.axes,views[0],16.f/9,defaults).framing[0],1.55f));
    defaults.changeDepth(1);assert(defaults.depthStrength==11);
    defaults.changeDepth(-1);assert(defaults.depthStrength==10);
    defaults.changeDepth(-1);assert(defaults.depthStrength==9);
    defaults.changeDepth(20);assert(defaults.depthStrength==18);
    defaults.changeDepth(-20);assert(defaults.depthStrength==1);
    puts("PASS  tracked roll by default, locked and reverse options, 60 deg/sec, zoom, depth and eye presets");
    rollTest.roll=0;
    assert(close(projection(mid.axes,views[0],16.f/9,rollTest,{},3840,2160,{},false,stereoRoll(views)).right[1],0));
    views[0]=oldViews;views[1]=oldRight;
    assert(sideInset(views,16.f/9,rollTest)>.28f);
    assert(sideInset(views,4.f/3,rollTest)<.27f);
    puts("PASS  measured 30 degree binocular roll, level override and 4K HUD insets");
    Overview mode{};
    assert(!mode.update(false,false,false,45,true));
    assert(mode.update(false,true,false,45,true));
    assert(mode.update(false,true,false,45,true));
    assert(!mode.update(false,false,false,45,true));
    assert(mode.update(false,false,true,45,true));
    assert(!mode.update(false,false,true,45,false));
    assert(mode.update(true,false,false,45,true));
    assert(mode.update(false,true,false,45,true));
    assert(mode.update(false,false,false,45,true));
    assert(!mode.update(true,false,false,45,true));
    assert(!mode.update(false,true,false,5,true));
    assert(mode.update(false,false,true,5,true));
    assert(!mode.update(false,false,true,0,true));
    assert(mode.update(false,false,false,0,true,true) && !mode.update(false,false,false,0,false,true));
    puts("PASS  G5 and Back hold, release, focus loss, F10 latch and remap");
    for(bool pointer:{false,true}) {
        float previous=1;
        for(int n=0;n<=5;n++) {
            MotionFilter test;
            V pos{},dir{0,0,-1};
            test.apply(pos,dir,1,n,pointer);
            pos.x=.001f;dir=V{.003f,0,-1}.unit();
            test.apply(pos,dir,12500001,n,pointer,.003f);
            assert(dir.x>0 && dir.x<previous && pos.x>0);
            if(n) {
                float tau=(pointer?.035f:.0175f)*n;
                if(pointer) tau*=1-.001f*.001f/(.060f*.060f);
                float decay=std::exp(-.0125f/tau);
                if(!pointer) decay/=std::sqrt(1+(1-decay*decay)/36.f);
                assert(std::abs(pos.x-.001f*(1-decay))<1e-8f);
            }
            previous=dir.x;
            if(!n) assert(close(pos.x,.001f) && close(dir.x,.003f));
            else if(!pointer) assert(test.bank>0 && test.bank<.003f && pos.x<.001f);
            pos.x=.1f;dir={1,0,0};
            test.apply(pos,dir,25000001,n,pointer);
            assert((pointer?close(pos.x,.1f):std::abs(pos.x-.1f)<.011f) && close(dir.x,1));
            pos.x=.102f;
            test.apply(pos,dir,200000001,n,pointer);
            assert(close(pos.x,.102f));
        }
    }
    puts("PASS  head and pointer filter constants for all five levels, fast movement and tracking gaps");
    {
        CardRect bar;CardDrag drag;Controls c;bool save=false;
        assert(!bar.parse(" B 2000 1500 -2 980 900 200"));
        assert(bar.parse(" B 2000 1500 550 1050 900 300"));
        auto press=[&](float x,float y,bool down,bool ok=true) {
            save=false;return drag.update(c,HudRects{bar},{x,y},down,ok,save);
        };
        assert(!press(.64f,.68f,false) && !press(.64f,.68f,true));
        press(.71f,.68f,false);
        assert(press(.71f,.68f,true) && save && !c.locked);
        assert(press(.71f,.68f,true) && !save && !c.locked);
        press(.64f,.68f,false);
        assert(press(.64f,.68f,true) && drag.dragging);
        assert(press(.55f,.58f,true) && c.hud[0].x==-90 && c.hud[0].y==-100);
        assert(press(.01f,.01f,true) && c.hud[0].x==-275 && c.hud[0].y==-653);
        assert(press(.98f,.99f,true) && c.hud[0].x==275 && c.hud[0].y==100);
        assert(press(.98f,.99f,true,false) && save && !drag.dragging);
        assert(press(.4f,.5f,true) && !drag.dragging);
        assert(!press(.4f,.5f,false) && !press(.6f,.75f,true));
        HudRects panels{};
        for(int i=0;i<4;i++) {
            auto& b=panels[i];
            b={.4f,.25f+.16f*i,.18f,.11f,16.f/9};
            auto button=[&](float d,bool press,float dx=0,float dy=0) {
                save=false;
                return drag.update(c,panels,{b.edge()-d*b.unit()+dx,b.y-.02f+dy},press,true,save);
            };
            c.hud[i]={};
            if(!i) {
                // The unit bar has a lock and a grip only.
                b.fixed=true;button(4.5f,false);
                assert(!button(4.5f,true) && !save && c.hud[0].scale==100);button(4.5f,false);
                assert(!button(5.5f,true) && c.hud[0].scale==100);button(5.5f,false);
                float out[4];b.project(out,false,false);assert(out[3]==6);b.project(out,true,false);assert(out[3]==1);
                b.fixed=false;
            }
            button(4.5f,false);
            assert(button(4.5f,true) && save && c.hud[i].scale==105);
            assert(button(4.5f,true) && !save && c.hud[i].scale==105);
            button(5.5f,false);
            assert(button(5.5f,true) && save && c.hud[i].scale==100);
            button(2.f,false);
            assert(button(2.f,true) && drag.dragging);
            assert(button(2.f,true,.08f,-.08f) && c.hud[i].x==80 && c.hud[i].y==-80);
            button(2.f,false);assert(save);
            c.hud[i].scale=200;
            assert(button(4.5f,true) && c.hud[i].scale==200);
            button(4.5f,false);
            c.hud[i].scale=50;
            assert(button(5.5f,true) && c.hud[i].scale==(i==3?85:50));
            button(5.5f,false);
            assert(button(.5f,true) && c.locked);
            button(.5f,false);
            assert(!button(4.5f,true));
            button(4.5f,false);
            assert(button(.5f,true) && !c.locked);
        }
        assert(c.hud[0].x==80 && c.hud[2].scale==50);
        {
            // The timer hangs from the top edge. Its strip sits below it,
            // follows it down and lets it return to the very top.
            HudRects top{};auto& b=top[4];
            b={.39f,0,.22f,.08f,16.f/9};b.fixed=b.hanging=true;b.resizeStrip(100);
            CardDrag pull;Controls k;k.locked=false;bool keep=false;
            auto at=[&](float d,float y,bool press) {
                keep=false;return pull.update(k,top,{b.edge()-d*b.unit(),y},press,true,keep);
            };
            assert(b.bottom()>b.y+b.h && b.bottom()-b.strip>=b.y+b.h-1e-5f);
            at(2,.1f,false);assert(!at(2,.02f,true));at(2,.1f,false);
            assert(at(2,.1f,true) && pull.dragging && pull.panel==4);
            assert(at(2,.4f,true) && k.hud[4].y==300 && k.hud[4].x==0);
            at(2,.4f,false);assert(keep);
            b.y=.3f;assert(b.bottom()==.3f);
            at(2,.28f,false);assert(at(2,.28f,true) && at(2,.001f,true));
            assert(k.hud[4].y>=0 && k.hud[4].y<=25);
            at(2,.001f,false);
            assert(!at(4.5f,.28f,true));
            puts("PASS  timer and minimap strips hang below the top edge, move freely and have no size buttons");
        }
        {
            // Nine numbers sit over the cards and never under the grab strip.
            for(float width:{.12f,.3f,.45f,.8f}) for(bool strip:{false,true}) for(bool locked:{true,false}) {
                CardRect cards{.5f-width*.5f,.8f,width,.15f,16.f/9};cards.resizeStrip(100);
                GroupBar bar;bar.place(cards,strip,locked);
                assert(bar.valid() && bar.x>=0 && bar.x+bar.pitch*9<=1 && bar.y>.6f && bar.y+bar.tall<=cards.bottom());
                assert(std::abs(bar.x+bar.pitch*4.5f-.5f)<width*.5f+.1f);
                for(int n=1;n<=9;n++) {
                    Pointer at{bar.x+bar.pitch*(n-.5f),bar.y+bar.tall*.5f};
                    assert(bar.hit(at)==n && (!strip || !cards.hit(at,locked)));
                }
                assert(!bar.hit({bar.x-.002f,bar.y+.01f}) && !bar.hit({bar.x+.05f,bar.y-.002f}) && !bar.hit({}));
            }
            GroupBar gone;gone.place({},true,true);assert(!gone.valid() && !gone.hit({.5f,.5f}));
            // The number must never reach the game before Ctrl, and both
            // must come up again, also when the game loses focus half-way.
            struct Keys {
                bool here=true,ctrl=false;int digitDown=0;std::string seen;
                bool focus() const {return here;}
                bool controlled() const {return ctrl;}
                bool sendControl(bool down) {ctrl=down;seen+=down?"C":"c";return true;}
                bool digit(int n,bool down) {
                    if(!down && !digitDown) return true;
                    digitDown=down?n:0;seen+=down?char('0'+n):'-';return true;
                }
            } keys;
            GroupKeys g;ULONGLONG t=1000;
            auto play=[&](int frames) {for(int i=0;i<frames;i++) g.drive(keys,t+=11);};
            assert(g.press(3,true) && !g.press(4,false));
            g.drive(keys,t);assert(keys.seen=="C");play(20);
            assert(keys.seen=="C3-c" && !g.busy() && !keys.ctrl);
            keys.seen.clear();assert(g.press(3,false));play(20);assert(keys.seen=="3-" && !g.busy());
            // X already holds Ctrl for multiple selection. Leave it down.
            keys.seen.clear();keys.ctrl=true;assert(g.press(9,true));play(20);assert(keys.seen=="9-" && keys.ctrl);
            keys.seen.clear();keys.ctrl=false;assert(g.press(5,true));play(4);assert(keys.digitDown==5);
            keys.here=false;play(1);assert(keys.seen=="C5-c" && !keys.ctrl && !g.busy());
            assert(!g.press(0,true) && !g.press(10,false));
            puts("PASS  unit group boxes clear of the strip, Ctrl before the number, keys released on focus loss");
        }
        puts("PASS  all HUD tools, independent handle capture, single step per pull, limits and shared lock");
        puts("PASS  padlock edge, normal card clicks, drag bounds, input capture and focus loss");
    }
    assert(close(yawBasis(mid.axes,-.25f).local(mid.axes.forward).x,std::sin(.25f)));
    puts("PASS  seated turn correction, micro-motion filter and unfiltered deliberate lean");
    Rig rig;
    rig.reset(mid);
    Rig reversal;reversal.scroll(12,3,.016f);assert(reversal.wheelPending<0);
    reversal.scroll(0,3,.016f,1);assert(reversal.wheelPending==0);
    reversal.scroll(9,3,.016f);reversal.scroll(-1,3,.016f);assert(reversal.wheelPending>0);
    puts("PASS  stick lift and wheel reversal cancel residual vertical movement");
    rig.scroll(1,3,.02f);
    assert(rig.offset.y<0 && rig.offset.y>-3.f);
    for(int n=0;n<80;++n) rig.scroll(0,3,.02f);
    assert(close(rig.offset.y,-3.f));
    rig.scroll(-2,3,.02f);
    for(int n=0;n<80;++n) rig.scroll(0,3,.02f);
    assert(close(rig.offset.y,3.f));
    rig.reset(mid);
    assert(!rig.wheelPending && !rig.offset.y);
    assert(Pointer::client(-1,2,640,480,0).x<0);
    auto pt=Pointer::client(1024,768,2048,1536,0);
    assert(pt.x>.5f && pt.y>.5f && pt.x<.501f && pt.y<.501f);
    puts("PASS  wheel height, smooth travel, reset and cursor coordinates");
    {
        TouchTaps taps;
        CardAction event;
        auto pull=[&](ULONGLONG start,Pointer p,ULONGLONG duration=94) {
            assert(taps.update(0,1,p,start)==TouchTaps::None);
            auto kind=taps.update(1,0,{p.x+.002f,p.y+.006f},start+duration);
            if(kind!=TouchTaps::None) event.tap(taps.anchor,kind);
            return kind;
        };
        // Recorded 187 ms pair with ~17 pixels of vertical travel at 4K.
        assert(pull(1000,{.516f,.209f})==TouchTaps::First && event.slot==-1);
        assert(pull(1187,{.517f,.201f},79)==TouchTaps::Next && event.slot==-2);
        assert(event.serial==2 && event.y==.201f);
        assert(pull(1788,{.517f,.201f})==TouchTaps::First);
        assert(pull(2388,{.517f,.201f})==TouchTaps::Next);
        assert(pull(2500,{.517f,.201f},351)==TouchTaps::None);
        assert(pull(2900,{.517f,.201f})==TouchTaps::First);
        taps.update(0,1,{.51f,.2f},3100);
        taps.update(1,1,{.55f,.2f},3150);
        assert(taps.update(1,0,{.51f,.2f},3200)==TouchTaps::None);
        assert(pull(3300,{.51f,.2f})==TouchTaps::First);
        taps.update(0,1,{.51f,.2f},3500);
        taps={};
        assert(taps.update(1,0,{.51f,.2f},3650)==TouchTaps::None);
        assert(pull(3700,{.51f,.2f})==TouchTaps::First);
        event.set();
        assert(event.slot==0 && event.x==-1);
    }
    puts("PASS  Touch tap anchors, 4K drift, timeout, hold, interrupted pulls and drags");
    DoubleClick click;
    assert(!click.press(true,true,100,20,20,500,2,2));
    assert(!click.press(false,true,120,20,20,500,2,2));
    assert(!click.press(true,true,124,20,20,500,2,2));
    click.press(false,false,150,20,20,500,2,2);
    assert(click.press(true,true,260,21,20,500,2,2));
    assert(!click.press(true,false,300,20,20,500,2,2));
    assert(!click.press(true,false,350,30,20,500,2,2));
    assert(!click.press(true,false,980,30,20,500,2,2));
    Settings lens;
    auto lensStart=calibration(lens);
    lens.changeFov(1);
    assert(lens.fov==110 && close(lensStart,calibration(lens)));
    auto framed=projection(mid.axes,views[0],4.f/3,lens);
    assert(framed.framing[3]>1 && close(framed.coverage[1]/framed.framing[3],lensStart));
    lens.changeFov(-11);assert(lens.fov==55);
    lens.changeFov(40);assert(lens.fov==125);
    auto limit=fitLimit(views,4.f/3,lens);
    assert(limit>1 && limit<1.3f);
    puts("PASS  double-click timing and travel, bounded FoV and headset fit");
    Pose p=mid;
    p.pos=vec(views[0].pose.position);
    auto left=rig.command(p,10);
    assert(close(left.pos.x,-.32f)&&close(left.axes.forward.z,1));
    p.pos=vec(views[1].pose.position)+V{0,.1f,-.2f};
    auto right=rig.command(p,10);
    assert(close(right.pos.x,.32f)&&close(right.pos.y,1)&&close(right.pos.z,2));
    rig.turn(1.57079633f,p.pos,10);
    Pose seated=rig.command(p,10);
    assert(close(seated.axes.forward.x,1)&&close(seated.axes.forward.z,0));
    assert(close(seated.pos.x,right.pos.x)&&close(seated.pos.z,right.pos.z));
    assert(close(rig.local({0,0,-1}).x,1));
    rig.turn(-3.14159265f,p.pos,10);
    assert(close(rig.command(p,10).axes.forward.x,-1));
    rig.reset(mid);
    assert(close(rig.yaw,0));
    puts("PASS  seated Q/E pivot, direction of travel and yaw reset");
    p.axes=head({0,-.70710678f,0,.70710678f});
    assert(close(rig.command(p,10).axes.forward.x,1));
    rig.reset(p);
    assert(close(rig.command(p,10).axes.forward.z,1));
    puts("PASS  64 mm stereo, room translation, yaw and recenter");
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    check(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,nullptr,0,D3D11_SDK_VERSION,
                            &device,nullptr,&context),"WARP");
    Renderer renderer;
    testPartial(device.Get(),context.Get());
    testFlatHud(device.Get(),context.Get());
    testModels(device.Get(),context.Get());
    testLens(device.Get(),context.Get());
    renderer.init(device.Get());
    D3D11_TEXTURE2D_DESC d{};
    d.Width=d.Height=64;
    d.MipLevels=d.ArraySize=d.SampleDesc.Count=1;
    d.Format=DXGI_FORMAT_R8G8B8A8_UNORM;
    d.BindFlags=D3D11_BIND_RENDER_TARGET;
    ComPtr<ID3D11Texture2D> source,output,staging;
    check(device->CreateTexture2D(&d,nullptr,&source),"source");
    d.Format=DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
    check(device->CreateTexture2D(&d,nullptr,&output),"output");
    d.Usage=D3D11_USAGE_STAGING;
    d.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    d.BindFlags=0;
    check(device->CreateTexture2D(&d,nullptr,&staging),"staging");
    ComPtr<ID3D11RenderTargetView> target;
    check(device->CreateRenderTargetView(output.Get(),nullptr,&target),"RTV");
    unsigned pixels[64][64];
    for(int i=0;i<2;++i) {
        for(int y=0;y<64;++y) for(int x=0;x<64;++x)
            pixels[y][x]=0xff000000|(i?0x0000ff00:0x000000ff)|(x<32?0:0x00ff0000);
        context->UpdateSubresource(source.Get(),0,nullptr,pixels,256,0);
        renderer.capture(i,source.Get(),mid.axes);
    }
    Settings cfg;cfg.fov=90;cfg.viewPercent=100;cfg.hudLift=cfg.sideFit=0;
    auto sample=[&](int eye,int x,int y) {
        renderer.project(renderer.frames[eye],target.Get(),64,64,views[eye],cfg,eye);
        context->CopyResource(staging.Get(),output.Get());
        D3D11_MAPPED_SUBRESOURCE mapped{};
        check(context->Map(staging.Get(),0,D3D11_MAP_READ,0,&mapped),"readback");
        unsigned pixel=reinterpret_cast<unsigned*>((char*)mapped.pData+mapped.RowPitch*y)[x];
        context->Unmap(staging.Get(),0);
        return pixel;
    };
    assert(sample(0,16,16)==0xff0000ff);
    assert(sample(1,48,16)==0xffffff00);
    cfg.viewPercent=130;
    assert((sample(0,32,63)&255)<30);
    cfg.viewPercent=100;
    puts("PASS  no stretched bottom row at wide zoom");
    {
        auto original0=renderer.frames[0],original1=renderer.frames[1];
        renderer.frames[0]={};renderer.frames[1]={};
        PairedEyes cameras;
        Rig anchor;anchor.reset(mid);
        cfg.stereo=3;cfg.scale=10;
        V base{0,0,1};
        auto a=cameras.next(anchor,mid,views,cfg,0,100,201);
        assert(close(a.pose.pos.x,0) && close(a.baseline.x,.64f));
        anchor.offset.x=5;anchor.yaw=.3f;
        auto b=cameras.next(anchor,mid,views,cfg,1,115,202);
        assert(close(b.pose.pos.x,5) && close(b.view.yaw,.3f));
        cameras.acknowledge({201,0,{9.68f,40,20}},base,1,2,202);
        cameras.acknowledge({201,1,{10.32f,40,20}},base,1,2,202);
        SceneView scene;
        auto submit=[&](int seq,float pos,unsigned colour) {
            float data[72]{};
            data[40]=1;data[43]=-pos;data[45]=1;data[47]=-40;data[54]=1;data[55]=-20;
            for(auto& row:pixels) for(auto& px:row) px=colour;
            context->UpdateSubresource(source.Get(),0,nullptr,pixels,256,0);
            scene.seq=seq;
            scene.samples[seq%SceneView::slots].sequence=seq;
            scene.drawnSeq=seq-SceneView::eyeLag;
            assert(scene.drawn.read(data,1,90));
            return cameras.update(renderer,scene,source.Get(),cfg,base,100+seq*15);
        };
        assert(!submit(1,10,0xffffffff));
        assert(!submit(2,10,0xff0000ff));
        assert(!submit(3,10,0xff00ff00)); // Unknown centre, reject.
        assert(!submit(4,9.68f,0xff000000)); // Left measured two frames late.
        assert(!renderer.frames[0].valid && !renderer.frames[1].valid);
        assert(submit(5,10.32f,0xffffffff));
        assert(cameras.pairs==1 && cameras.rejected==1 && close(cameras.spacing,.64f));
        assert(sample(0,16,16)==0xff0000ff && sample(1,16,16)==0xff00ff00);
        renderer.currentHud.boxes[0]={.15f,.15f,.2f,.2f};
        assert(!submit(6,10.f,0xff000000) && !cameras.expired(300) && cameras.expired(480));
        assert(!cfg.pairFallback);
        assert(renderer.liveFrames==6 && cfg.liveHud);
        renderer.currentHud.boxes[0]={.4f,.7f,.2f,.12f};
        renderer.currentHud.cardSurface({.18f,.65f,.64f,.20f},75);
        for(int eye:{0,1}) for(int x:{14,32,49}) assert(sample(eye,x,48)==0xff000000);
        renderer.currentHud={};
        renderer.currentHud.boxes[0]={.4f,.7f,.2f,.12f};
        renderer.currentHud.cardSurface({.39f,.69f,.22f,.14f},50);
        assert(close(renderer.currentHud.boxes[0].w,.22f));
        renderer.currentHud.boxes[0]={};
        renderer.currentHud.boxes[2]={.25f,.25f,.5f,.5f};
        renderer.currentHud.boxes[5]={.75f,.125f,.125f,.25f};
        for(int eye:{0,1}) {
            assert(sample(eye,32,32)==0xff000000 && sample(eye,52,14)==0xff000000);
            assert(sample(eye,16,16)==(eye?0xff00ff00:0xff0000ff));
        }
        puts("PASS  independent army column, half-size strip bounds and stereo terrain at rounded wheel corners");
        renderer.currentHud={};
        renderer.currentHud.boxes[0]={.15f,.15f,.2f,.2f};
        puts("PASS  both card bar wings and centre use the same live texture in both eyes");
        assert(sample(0,16,16)==0xff000000 && sample(1,16,16)==0xff000000);
        assert(sample(0,40,40)==0xff0000ff && sample(1,40,40)==0xff00ff00);
        // Faded almost out the bar belongs to the 3D scene again, except
        // where another panel overlaps it.
        renderer.barFade=.1f;
        assert(sample(0,16,16)==0xff0000ff && sample(1,16,16)==0xff00ff00);
        renderer.currentHud.boxes[6]={.15f,.15f,.2f,.2f};
        assert(sample(0,16,16)==0xff000000 && sample(1,16,16)==0xff000000);
        renderer.currentHud.boxes[6]={};renderer.barFade=1;
        assert(sample(0,16,16)==0xff000000);
        puts("PASS  a faded unit bar leaves both eyes their own battlefield");
        renderer.currentHud.boxes[0]={.4f,.4f,.2f,.2f};
        auto& held=renderer.frames[0];
        auto axes=held.axes;
        held.axes=yawBasis(axes,.34f);
        auto lock=pointAt(held,views,cfg,0,mid.pos,mid.axes.forward,&renderer);
        assert(close(lock.x,.5f) && close(lock.y,.5f));
        auto edge=pointAt(held,views,cfg,0,mid.pos,mid.axes.forward);
        assert(std::abs(edge.x-.5f)>.1f);
        assert(sample(0,32,32)==0xff000000);
        renderer.pointer={.1f,.1f};
        assert(sample(0,32,32)==0xff000000);
        renderer.pointer={};
        held.axes=axes;
        renderer.currentHud.boxes[0]={.15f,.15f,.2f,.2f};
        puts("PASS  Live panel aiming stays centred as the captured camera turns in both shader paths");
        cfg.liveHud=false;
        assert(sample(0,16,16)==0xff0000ff && sample(1,16,16)==0xff00ff00);
        cfg.liveHud=true;
        renderer.currentHud={};
        renderer.liveImage.Reset();
        puts("PASS  Both eyes update the same HUD on a rejected camera while retaining distinct battlefield pixels");
        {
            PairedEyes catchup;
            Rig still;still.reset(mid);
            catchup.next(still,mid,views,cfg,0,100,501);
            catchup.acknowledge({501,0,{9.68f,40,20}},base,1,2,502);
            catchup.acknowledge({501,1,{10.32f,40,20}},base,1,2,502);
            SceneView pending;
            pending.seq=3;pending.backlogSeq=1;pending.drawnSeq=2;
            pending.backlog={{9.68f,40,20},base};pending.drawn={{10.32f,40,20},base};
            for(int i=1;i<=2;i++) {
                auto& shot=catchup.ring[i%2];
                shot.seq=i;shot.when=100+14*i;shot.frame=renderer.frames[i-1];
            }
            assert(catchup.update(renderer,pending,source.Get(),cfg,base,142));
            assert(catchup.updates==1 && catchup.pairs==1 && close(catchup.spacing,.64f));
            puts("PASS  two deferred images yield one verified pair and one display refresh");
        }
        {
            PairedEyes late;
            Rig still;still.reset(mid);
            const auto& shoulder=late.next(still,mid,views,cfg,0,99,500,1);
            assert(close(shoulder.baseline.x,.064f) && cfg.scale==10);
            late.next(still,mid,views,cfg,0,100,501);
            SceneView pending;
            pending.seq=2;pending.drawnSeq=1;pending.drawn={{9.68f,40,20},base};
            auto& old=late.ring[1];
            old.seq=1;old.when=110;old.frame=renderer.frames[0];
            pending.samples[2].sequence=2;
            assert(!late.update(renderer,pending,source.Get(),cfg,base,125));
            assert(late.deferredSeq==1 && !late.pairs);
            late.acknowledge({501,0,{9.68f,40,20}},base,1,3,502);
            late.acknowledge({501,1,{10.32f,40,20}},base,1,3,502);
            pending.seq=3;pending.drawnSeq=2;pending.drawn={{10.32f,40,20},base};
            assert(late.update(renderer,pending,source.Get(),cfg,base,140));
            assert(late.recovered==1 && late.pairs==1 && late.measured==2 && !late.rejected);
            pending.seq=4;pending.drawnSeq=3;
            assert(!late.update(renderer,pending,source.Get(),cfg,base,155) && late.pairs==1);
            puts("PASS  one-frame late acknowledgement saves a measured pair without double counting");
        }
        {
            using Clock=PairedEyes::Delivery::Clock;
            auto origin=Clock::time_point{}+std::chrono::seconds(1);
            PairedEyes run;
            Rig moving;moving.reset(mid);
            run.delivery.record(0,true,origin);
            for(int i=1;i<=450;++i) {
                int id=1+(i-1)/2;
                const auto time=1000+i*1000/90;
                const bool right=i%2==0;
                if(!right) {
                    moving.offset.x=id*.2f;
                    run.next(moving,mid,views,cfg,i-1,time,id);
                    Link::Reply r;
                    r.number=id;r.current={id,0,{id*.2f-.32f,40,20}};
                    run.targets(r,base,1,i,true);
                }
                PairedEyes::Shot shot;
                shot.seq=i;shot.when=time;shot.frame.valid=true;
                auto x=id*.2f+(right?.32f:-.32f);
                run.resolve(shot,{{x,40,20},base},renderer,cfg,base,time+11);
                run.delivery.record(run.pairs,true,origin+std::chrono::nanoseconds(i*1000000000LL/90));
            }
            assert(run.pairs==225 && run.delivery.hz==45 && run.delivery.drawHz==90);
            assert(!run.invalidPair && run.measured==450 && run.delivery.total==225);
            auto& d=run.delivery;
            d.record(226,false,origin+std::chrono::seconds(6));
            d.record(226,true,origin+std::chrono::seconds(7));
            d.record(226,true,origin+std::chrono::seconds(10));
            assert(d.hz==0 && d.total==225);
            puts("PASS  synthetic 90 draws/s and 45 pose packets/s deliver 45 distinct pairs/s for 5 s, no credit for holds");
        }
        {
            PairedEyes run;
            Rig anchor2;anchor2.reset(mid);
            run.targets({},base,1,1,true);
            auto measured=[&](int i,float x,V dir) {
                run.next(anchor2,mid,views,cfg,i-1,1000+11*i,i);
                PairedEyes::Shot shot;shot.seq=i;shot.when=1000+11*i;shot.frame.valid=true;
                run.resolve(shot,{{x,40,20},dir},renderer,cfg,base,shot.when+11);
            };
            for(int i=1;i<=450;++i) measured(i,i%2?-.32f:.32f,base);
            assert(run.pairs==225 && run.unconfirmed==225);
            measured(450,.32f,base);
            measured(451,.32f,base);measured(452,-.32f,base);
            measured(453,-.32f,base);measured(454,.32f,{1,0,0});
            measured(455,-.32f,base);measured(456,.20f,base);
            assert(run.pairs==225);
            measured(457,-.32f,base);measured(458,.32f,base);
            assert(run.pairs==226);
            run.resync(459,6050);
            measured(459,.32f,base);measured(460,.32f,base);
            assert(run.pairs==226);
            puts("PASS  adjacent GPU eyes survive late replies and reject duplicate, reversed, skewed and short pairs");
        }
        // Replay a mailbox where only every second packet gets through.
        // A duplicate draw may refresh the matching eye but never adds pairs.
        for(int cadence:{1,2}) for(bool rolling:{false,true}) {
            PairedEyes replay;
            Rig still;still.reset(mid);
            cfg.rollingEyes=rolling;
            renderer.frames[0]={};renderer.frames[1]={};
            int id=0;
            for(int i=1;i<=144;++i) {
                auto& q=replay.next(still,mid,views,cfg,i-1,1000+i*14,i);
                int side=((i-1)/cadence)%2;
                float x=side?10.32f:9.68f;
                if((i-1)%cadence==0) {
                    if(!side) id=i;
                    replay.acknowledge({id,side,{x,40,20}},base,1,i,q.number);
                }
                PairedEyes::Shot shot;
                shot.seq=i;shot.when=1000+i*14;shot.frame.valid=true;
                replay.resolve(shot,{{x,40,20},base},renderer,cfg,base,shot.when+14);
                if(i% (2*cadence)==0) assert(replay.pairs==i/(2*cadence));
            }
            assert(replay.pairs==72/cadence && (rolling?replay.updates>=142:replay.updates==replay.pairs));
            assert(!replay.invalidPair);
            printf("PASS  synthetic 72 Hz / %d commands per second / rolling %d / %d refreshes and %d pairs in two seconds\n",72/cadence,int(rolling),replay.updates,replay.pairs);
        }
        cfg.rollingEyes=true;
        {
            // Four metres per pair, 8 degree turns, height clamping,
            // skipped native reads and then a missing eye. No mixed rigs.
            PairedEyes run;
            Rig moving;moving.reset(mid);
            auto step=[&](int i,bool drop) {
                moving.yaw=i*.14f;moving.offset={i*4.f,i*.3f,2};
                int id=700+4*i;
                ULONGLONG t=2000+56*i;
                auto& q=run.next(moving,mid,views,cfg,i*4,t,id);
                run.next(moving,mid,views,cfg,i*4+1,t+14,id+1);
                run.next(moving,mid,views,cfg,i*4+2,t+28,id+2);
                V l=q.pose.pos-q.baseline*.5f,r=q.pose.pos+q.baseline*.5f;
                run.acknowledge({id,0,l},base,1,i*4+3,id+2);
                run.acknowledge({id,1,r},base,1,i*4+3,id+2);
                PairedEyes::Shot shot;shot.seq=i*4+1;shot.when=t;shot.frame.valid=true;
                V correction{0,.22f,0};
                assert(!run.resolve(shot,{l+correction,q.expected},renderer,cfg,base,t+28));
                if(drop) return;
                shot.seq+=2;shot.when+=28;shot.frame.valid=true;
                assert(run.resolve(shot,{r+correction,q.expected},renderer,cfg,base,t+42));
                assert(close(renderer.frames[0].yaw,moving.yaw) && close(renderer.frames[1].yaw,moving.yaw));
            };
            for(int i=0;i<40;i++) step(i,false);
            step(40,true);
            assert(run.expired(4700) && run.pairs==40);
            run.resync(900,4700);
            assert(renderer.frames[0].valid && renderer.frames[1].valid && !run.staged);
            step(50,false);
            assert(run.pairs==41 && !run.expired(4870) && run.rolled==0);
            puts("PASS  rapid turns, fast travel, shared height correction and recovery without depth fallback");
        }
        assert(!projection(mid.axes,views[0],1,cfg,{},64,64,{.032f,0,0},true).disparity[2]);
        renderer.frames[0]=original0;renderer.frames[1]=original1;
        cfg.stereo=1;
        puts("PASS  paired cameras hold shared pose, verify positions, reject centre, publish distinct GPU images together and time out");
    }
    {
        // With the headset still, a scene rendered 11 degrees to the right
        // must sample further left than the old command would predict.
        float data[72]{};
        auto matrix=[&](float yaw,int row,bool transposed) {
            std::fill_n(data,72,0.f);
            float c=std::cos(yaw),s=std::sin(yaw);
            float values[16]={c,0,-s,0,0,1,0,0,s,0,c,-.1f,s,0,c,0};
            for(int i=0;i<16;i++) data[4*row+i]=values[transposed?4*(i%4)+i/4:i];
        };
        D3D11_BUFFER_DESC b{};b.BindFlags=D3D11_BIND_CONSTANT_BUFFER;b.ByteWidth=sizeof data;
        check(device->CreateBuffer(&b,nullptr,&renderer.sceneMatrix),"Test scene buffer");
        renderer.sceneRig.reset(mid);renderer.sceneBase=renderer.expected={0,0,1};
        assert(sample(0,35,31)==0xffff00ff);
        for(int layout:{10,-10,14,-14}) {
            matrix(.2f,std::abs(layout),layout<0);
            context->UpdateSubresource(renderer.sceneMatrix.Get(),0,nullptr,data,0,0);
            renderer.sceneLayout=layout;
            auto actual=SceneView::direction(data,layout,1,90);
            assert(close(actual.x,std::sin(.2f)) && close(actual.z,std::cos(.2f)));
            assert(sample(0,35,31)==0xff0000ff);
            assert(sample(0,45,31)==0xffff00ff);
            matrix(1.3f,std::abs(layout),layout<0);
            context->UpdateSubresource(renderer.sceneMatrix.Get(),0,nullptr,data,0,0);
            assert(sample(0,35,31)==0xffff00ff);
        }
        renderer.sceneMatrix.Reset();renderer.sceneLayout=0;
        puts("PASS  D3D11 pixel readback corrects stale yaw using either matrix layout and rejects a mismatched draw");
        // Simulate a UI callback every two or three renders and the engine
        // interpolating to its next target. Repeat with a zero-duration cut.
        for(bool interpolate:{false,true}) {
            SceneView tracking;
            MotionTiming count;
            float current=.2f,targetYaw=current;
            for(int i=0;i<=360;++i) {
                if(i%12==0 || i%12==2 || i%12==5 || i%12==7 || i%12==10) {
                    targetYaw=.2f+(i+2)*.003f;
                    count.reply({std::sin(current),0,std::cos(current)},1);
                }
                current=interpolate?current+(targetYaw-current)*(1.f/72/.04f):targetYaw;
                matrix(current,10,false);
                SceneView::Sample s{};s.fov=90;s.aspect=1;s.expected={std::sin(targetYaw),0,std::cos(targetYaw)};
                assert(tracking.validate(data,s));
                count.scene(tracking.measured,true);
                count.frame(s.expected,MotionTiming::Stamp{}+std::chrono::duration_cast<MotionTiming::Clock::duration>(
                                 std::chrono::nanoseconds(i*1000000000LL/72)));
            }
            auto& w=count.latest;
            assert(w.frames==360 && w.sceneSamples==360 && w.replies==150 && w.sceneTurns==(interpolate?360:150));
            printf("PASS  Simulated 72 Hz with 30 Lua callbacks/s, %s measured %d/%d rendered direction changes\n",
                   interpolate?"40 ms linear motion":"instant cuts",w.sceneTurns,w.frames);
        }
    }
    {
        auto raw=renderer.frames[0];
        renderer.frames[0]={};
        auto grey=[](int n) {return 0xff000000u+0x10101u*n;};
        for(int y=0;y<64;y++) for(int x=0;x<64;x++)
            pixels[y][x]=y<30?grey(x>y?230:30):y<45?grey(x==16?255:50):grey(x%4==0?100:x%4==2?140:120);
        context->UpdateSubresource(source.Get(),0,nullptr,pixels,256,0);
        renderer.capture(0,source.Get(),mid.axes);
        cfg.clean=true;
        auto& frame=renderer.frames[0];
        assert(frame.filteredAt==-1);
        auto dark=sample(0,16,16)&255,light=sample(0,17,16)&255;
        assert(dark>45 && dark<95 && light<218 && light>167);
        assert(frame.filteredAt==38);
        cfg.fastEyes=true;
        assert((sample(0,16,16)&255)==dark && (sample(0,17,16)&255)==light);
        assert((sample(0,16,39)&255)==255 && (sample(0,15,39)&255)==50);
        cfg.fastEyes=false;
        puts("PASS  fast filtered eye path preserves resolved diagonal edges and thin lines at native scale");
        assert((sample(0,16,39)&255)==255 && (sample(0,15,39)&255)==50);
        assert((sample(0,3,39)&255)==50 && (sample(0,60,13)&255)==230);
        assert((sample(0,17,52)&255)==120);
        auto valley=sample(0,16,52)&255,peak=sample(0,18,52)&255;
        assert(valley>=93 && valley<100 && peak>140 && peak<=147);
        cfg.sharp=0;
        assert((sample(0,16,52)&255)==100 && frame.filteredAt==0);
        cfg.sharp=38;
        printf("PASS  filtered texture range 100..140 became %u..%u, F11 restores unsharpened levels\n",valley,peak);
        cfg.clean=false;
        assert((sample(0,16,16)&255)==30);
        renderer.capture(0,source.Get(),mid.axes);
        assert(frame.filteredAt==-1);
        cfg.clean=true;cfg.overview=true;sample(0,16,16);assert(frame.filteredAt==-1);
        cfg.overview=false;cfg.clean=false;
        renderer.frames[0]=raw;
        puts("PASS  filtered diagonal steps, one-pixel line, grey levels, raw fallback and cache invalidation");
    }
    renderer.tools[0]={.25f,.75f,.5f,.15f,1};
    assert(sample(0,46,46)!=0xffff00ff && sample(1,46,46)!=0xffffff00);
    assert(sample(0,41,46)==0xffff00ff);
    cfg.controls.locked=false;
    assert(sample(0,41,46)!=0xffff00ff);
    for(int i=0;i<4;++i) {
        renderer.tools={};renderer.tools[i]={.25f,.75f,.5f,.15f,1};
        for(int eye=0;eye<2;++eye) {
            auto plain=eye?0xffffff00u:0xffff00ffu;
            assert(sample(eye,34,46)!=plain && sample(eye,31,46)!=(eye?0xff00ff00u:0xff0000ffu));
            assert(sample(eye,41,46)!=plain && sample(eye,46,46)!=plain);
        }
    }
    renderer.tools={};
    renderer.groups.x=.25f;renderer.groups.y=.62f;renderer.groups.pitch=.5f/9;renderer.groups.tall=.12f;
    {
        // The boxes appear in both eyes. A group in use turns from brown to green.
        // Find a box by its change, wherever the lens puts it.
        std::vector<UINT> bare,brown,green;
        auto grab=[&](int eye) {std::vector<UINT> v;for(int y=36;y<48;y++) for(int x=16;x<48;x++) v.push_back(sample(eye,x,y));return v;};
        for(int eye=0;eye<2;++eye) {
            auto keep=renderer.groups;renderer.groups={};bare=grab(eye);renderer.groups=keep;
            renderer.groupMask=0;brown=grab(eye);renderer.groupMask=511;green=grab(eye);
            int shown=0,turned=0;
            for(size_t i=0;i<bare.size();i++) {
                shown+=brown[i]!=bare[i];
                auto part=[](UINT c,int s) {return int((c>>s)&255);};
                turned+=brown[i]!=bare[i] && part(brown[i],0)+part(brown[i],16)>part(brown[i],8)*3/2 && part(green[i],8)>std::max(part(green[i],0),part(green[i],16));
            }
            assert(shown>60 && turned>shown/3);
        }
        renderer.groups={};renderer.groupMask=0;
        puts("PASS  unit group numbers in both eyes, brown while free and green once assigned");
    }
    puts("PASS  D3D11 pixel readback for +/- and drag and lock on each panel in both eyes");
    cfg.controls.locked=true;renderer.tools={};
    puts("PASS  lock icon in both eye textures, handle appears only when unlocked");
    for(int eye=0;eye<2;++eye) {
        auto readPixels=[&] {
            context->CopyResource(staging.Get(),output.Get());
            D3D11_MAPPED_SUBRESOURCE mapped{};
            check(context->Map(staging.Get(),0,D3D11_MAP_READ,0,&mapped),"fast pass comparison");
            std::vector<UINT> result(4096);
            for(int y=0;y<64;++y)
                memcpy(result.data()+y*64,static_cast<char*>(mapped.pData)+y*mapped.RowPitch,256);
            context->Unmap(staging.Get(),0);return result;
        };
        auto tmp=cfg;tmp.viewPercent=131;tmp.hudLift=4;tmp.sharp=53;
        auto& f=renderer.frames[eye];
        renderer.project(f,target.Get(),64,64,views[eye],tmp,eye);
        auto fast=readPixels();
        auto pr=projection(f.axes,views[eye],f.aspect,tmp,{},64,64);
        renderer.pass(pr,renderer.pixel.Get(),f.view.Get(),nullptr,target.Get(),64,64);
        assert(readPixels()==fast);
    }
    puts("PASS  shared view shader matches full shader pixel for pixel in both eyes");
    views[0].pose.orientation={0,0,.70710678f,.70710678f};
    cfg.roll=-100;
    assert(sample(0,48,16)==0xffff00ff && sample(0,16,48)==0xff0000ff);
    cfg.roll=100;
    assert(sample(0,48,16)==0xff0000ff && sample(0,16,48)==0xffff00ff);
    views[1].fov.angleLeft=-.1f;
    assert(sample(1,16,16)==0xffffff00);
    puts("PASS  D3D11 WARP readback, separated eyes, 90 degree roll and asymmetric projection");
    cfg.roll=0;
    assert(sample(0,48,16)==0xffff00ff);
    cfg.roll=100;
    assert(std::abs(rollAngle(head(views[0].pose.orientation))-1.5707963f)<.001f);
    renderer.pointer=Pointer::client(16,16,64,64,0);
    // A 90 degree roll takes source pixel (16,16) to display pixel (47,16).
    auto marker=sample(0,47,16);
    assert((marker&255)>235 && ((marker>>8)&255)>210);
    views[0].pose.orientation=views[1].pose.orientation;
    views[1].fov=views[0].fov;
    assert(sample(0,16,16)==marker);
    renderer.pointer={};
    cfg.overview=true;
    assert(sample(0,0,0)!=0xff0000ff && sample(0,20,20)==0xff0000ff);
    cfg.overview=false;
    puts("PASS  cursor hotspot follows the rolled game image, roll override and full HUD overview");
    {
        Wrist wrist;
        auto& board=wrist.panel;
        wrist.visible=true;
        board.place(mid.pos+V{0,-.15f,-.5f},mid.pos);
        for(int tab=0;tab<4;++tab) for(int y=0;y<6;++y) for(int x=0;x<2;++x) {
            board.controls=tab==1;board.laser=tab==2;board.options=tab==3;
            V point=board.origin+board.right*(x?.37f:-.105f)+board.up*(.5f-(144+y*106)/820.f);
            board.aim(mid.pos,(point-mid.pos).unit());
            assert(board.hover==Board::button(y,x,board.controls,board.laser,board.options));
        }
        board.controls=board.laser=board.options=false;
        puts("PASS  all 48 menu targets at enlarged dimensions");
        board.aim(mid.pos,{0,.45f,-1});assert(board.hover==Command::None);
        board.aim(mid.pos,{0,0,1});assert(board.hover==Command::None && board.u<0);
        board.aim(mid.pos,{-.16f,.16f,-1});
        assert(board.hover==Command::Wider);
        Overlay& ui=renderer.overlay;
        assert(ui.update(device.Get(),context.Get(),wrist,mid,Settings{},{3840,4080},true));
        assert(sample(0,32,32)!=0xffff00ff && sample(1,32,32)!=0xffffff00);
        assert(sample(0,10,10)==0xff0000ff);
        cfg.overview=true;
        assert(sample(0,32,32)!=0xffff00ff);cfg.overview=false;
        board.aim(mid.pos,{-.34f,-.364f,-1});assert(board.hover==Command::LiveLook);
        board.aim(mid.pos,{.36f,-.364f,-1});assert(board.hover==Command::Compare);
        // Page tabs, then every line of the Debug page. Lines without a safe
        // action in the headset stay inert.
        auto spot=[&](float x,float y) {
            V point=board.origin+board.right*(x/960-.5f)+board.up*(.5f-y/820);
            board.aim(mid.pos,(point-mid.pos).unit());
        };
        for(int i=0;i<Board::tabs;++i) {spot(68,98+106*i+46.f);assert(board.hover==Board::tabCommand(i));}
        board.debug=true;
        for(int i=0;i<shortcutCount;++i) {
            spot(132+i/Board::listRows*(Board::tile+14)+200.f,Board::listTop+i%Board::listRows*Board::listPitch+16.f);
            assert(shortcuts[i].run?board.hover==Command::DebugItem && board.item==i:board.hover==Command::None && board.item<0);
        }
        assert(Board::listTop+Board::listRows*Board::listPitch<=743);
        board.debug=false;
        puts("PASS  six page tabs and all lines of the debug page");
        board.aim(mid.pos,{-.412f,-.302f,-1});
        for(int tab=0;tab<7;tab++) if(getenv("BVR_PREVIEW")) {
            wrist.fighting=tab==6;
            board.guide=tab==3 || tab==6;board.options=tab==4;board.debug=tab==5;
            board.controls=tab==1;board.laser=tab==2;
            if(tab) board.aim(mid.pos,{-.16f,.16f,-1});
            Settings menuSettings;menuSettings.read(fs::absolute(L"mod\\settings.ini").wstring());
            assert(ui.update(device.Get(),context.Get(),wrist,mid,menuSettings,{3072,3264},true));
            D3D11_TEXTURE2D_DESC desc;ui.texture->GetDesc(&desc);
            desc.Usage=D3D11_USAGE_STAGING;desc.BindFlags=0;desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
            ComPtr<ID3D11Texture2D> read;
            check(device->CreateTexture2D(&desc,nullptr,&read),"Menu preview");
            context->CopyResource(read.Get(),ui.texture.Get());
            D3D11_MAPPED_SUBRESOURCE m{};
            check(context->Map(read.Get(),0,D3D11_MAP_READ,0,&m),"read menu");
            FILE* f=nullptr;
            assert(!fopen_s(&f,tab==6?"build/unit.bmp":tab==5?"build/debug.bmp":tab==4?"build/options.bmp":tab==3?"build/guide.bmp":tab==2?"build/laser.bmp":tab?"build/controls.bmp":"build/wrist.bmp","wb"));
            BITMAPINFOHEADER h{};h.biSize=sizeof(h);h.biWidth=Board::width;h.biHeight=-Board::height;
            h.biPlanes=1;h.biBitCount=32;
            BITMAPFILEHEADER hdr{};hdr.bfType=0x4d42;hdr.bfOffBits=sizeof(hdr)+sizeof(h);
            hdr.bfSize=hdr.bfOffBits+Board::width*Board::height*4;
            fwrite(&hdr,sizeof(hdr),1,f);fwrite(&h,sizeof(h),1,f);
            for(int y=0;y<Board::height;y++) fwrite(static_cast<char*>(m.pData)+y*m.RowPitch,4,Board::width,f);
            fclose(f);
            context->Unmap(read.Get(),0);
        }
        wrist.fighting=false;
        wrist.magic=true;
        assert(wrist.crop.parse(" S 2000 1500 300 300 200 1 300 300 20"));
        assert(ui.update(device.Get(),context.Get(),wrist,mid,cfg,{3840,4080},true));
        assert(sample(0,32,32)==0xff0000ff && sample(1,32,32)==0xff00ff00);
        assert(wrist.info.parse(" I 2000 1500 1350 400 220 440"));
        assert(ui.update(device.Get(),context.Get(),wrist,mid,cfg,{3840,4080},true));
        // Left of the wheel the game image is red, the mirrored panel is magenta.
        assert(sample(0,10,32)==0xffff00ff && sample(0,32,32)==0xff0000ff);
        puts("PASS  portrait retains its crop alongside the separate unit details");
        wrist.info={};
        auto above=[&] {
            assert(ui.update(device.Get(),context.Get(),wrist,mid,cfg,{3840,4080},true));
            int n=0;
            for(int y=0;y<32;y++) n+=sample(0,32,y)==0xffff00ff;
            return n;
        };
        const int bare=above();
        UnitInfo place;
        auto text=[&](const char* at) {
            assert(place.parseTip(at));
            auto& pic=renderer.tips.pictures[0];
            assert(renderer.copyTip(pic,renderer.frames[0].texture.Get(),place));
            pic.rect=place;renderer.tips.shown=0;ui.tip=renderer.tips.rect();renderer.tipAway=place;
        };
        text(" H 2000 1500 60 700 90 60");
        const int shown=above();
        // The picture behind is magenta. The tooltip itself is red.
        assert(shown<bare-5 && sample(0,32,32)==0xff0000ff);
        // A tooltip opened over the wheel. Show the icons kept from before.
        text(" H 2000 1500 200 200 200 200");
        above();assert(sample(0,32,32)==0xff0000ff);
        renderer.keepWheel(renderer.frames[1],wrist.crop);
        assert(sample(0,32,32)==0xff00ff00);
        // Where the wheel does not lie under the tooltip it stays live.
        place.x=.8f;renderer.tipAway=place;above();assert(sample(0,32,32)==0xff0000ff);
        renderer.tips.clear();renderer.tipAway={};ui.tip={};above();assert(sample(0,32,32)==0xff0000ff);
        {
            // Twice the height upwards: the same width, the same lower edge.
            auto rows=[&] {
                int n=0,low=0;
                assert(ui.update(device.Get(),context.Get(),wrist,mid,cfg,{3840,4080},true));
                for(int y=0;y<64;y++) if(sample(0,32,y)!=0xffff00ff) {++n;low=y;}
                return std::pair<int,int>{n,low};
            };
            const auto flat=rows();const auto was=wrist.panel;const auto old=wrist.crop;
            assert(wrist.crop.parse(" S 2000 1500 300 300 200 1 300 300 20 K 1 Y 100"));
            const float tall=wrist.crop.tall();assert(close(tall,1.5f));
            wrist.panel.up=was.up*tall;wrist.panel.origin=was.origin+wrist.panel.up*(.5f-.5f/tall);
            const auto high=rows();
            printf("   window rows %d to %d, lowest %d to %d\n",flat.first,high.first,flat.second,high.second);
            assert(high.first>flat.first && std::abs(high.second-flat.second)<=1);
            wrist.panel=was;wrist.crop=old;rows();
        }
        {
            // The game drops its tooltip over and over. The wrist must not blink.
            Renderer::TipKeeper k;int copies=0;
            auto copy=[&](Renderer::TipKeeper::Picture&,const UnitInfo&) {++copies;return true;};
            UnitInfo a,b,none;
            assert(a.parseTip(" H 2000 1500 60 700 90 60") && b.parseTip(" H 2000 1500 60 700 90 160"));
            ULONGLONG t=5000;int gone=0,changes=0,last=-1;
            for(;t<5150;t+=11) {k.update(7,a,t,copy);assert(k.shown<0);}
            for(;t<5250;t+=11) k.update(7,a,t,copy);
            assert(k.shown>=0 && k.shownKey==7);
            for(;t<15000;t+=11) {
                // 400 ms there, 250 ms away, as when two owners move the cursor.
                k.update(7,(t/50)%13<8?a:none,t,copy);
                gone+=k.shown<0;changes+=last!=k.shown;last=k.shown;
                assert(k.shownKey==7 && k.rect().dy==a.dy);
            }
            assert(!gone);
            // The next icon: the old text stays until the new one is steady.
            for(int i=0;i<60;i++,t+=11) {
                k.update(8,i<9?a:i<20?none:b,t,copy);assert(k.shown>=0);
                assert(i<38 || k.shownKey==8);assert(k.shownKey==7 || k.rect().dy==b.dy);
            }
            // An icon without a tooltip does not keep the text of another.
            for(int i=0;i<70;i++,t+=11) k.update(9,none,t,copy);
            assert(k.shown<0);
            // Never steady: still show something. Leaving clears it at once.
            for(int i=0;i<110;i++,t+=11) k.update(10,i%4<2?a:i%4==2?b:none,t,copy);
            assert(k.shown>=0 && k.shownKey==10);
            k.update(0,a,t,copy);assert(k.shown<0 && !k.view());
            puts("PASS  wrist tooltip stays put while the game opens and closes its own");
        }
        puts("PASS  game tooltip appears above the wheel and the icons stay visible under it");
        wrist.magic=false;wrist.mapVisible=true;
        assert(wrist.mapCrop.parse(" M 2000 1500 1360 100 200 200"));
        assert(ui.update(device.Get(),context.Get(),wrist,mid,cfg,{3840,4080},true));
        assert(sample(0,32,32)==0xffff00ff && sample(1,32,32)==0xffffff00);
        assert(sample(0,26,32)==0xffff00ff);
        wrist.reveal=.1f;
        assert(ui.update(device.Get(),context.Get(),wrist,mid,cfg,{3840,4080},true));
        assert(sample(0,26,32)==0xff0000ff);
        puts("PASS  radar scroll exposes the scene beyond the advancing edge");
        wrist.mapVisible=wrist.visible=false;
        puts("PASS  two-hand minimap samples its own radar rectangle in both eyes");
        puts("PASS  live wrist crop uses matching source pixels in both eyes");
        ui.show("View width   %d%%",125);
        assert(ui.update(device.Get(),context.Get(),wrist,mid,cfg,{3840,4080},true));
        assert(sample(0,32,41)!=0xffff00ff && sample(0,32,32)==0xffff00ff);
        ui.until=0;
        assert(ui.update(device.Get(),context.Get(),wrist,mid,cfg,{3840,4080},true));
        assert(sample(0,32,41)==0xffff00ff);
        puts("PASS  twelve wrist targets, both eye overlays, HUD, temporary setting banner and expiry");
    }
    cfg.fov=115;cfg.sharp=0;
    auto soft=sample(0,31,32);
    cfg.sharp=38;
    assert(((sample(0,31,32)>>16)&255)<((soft>>16)&255));
    assert(sample(0,16,32)==0xff0000ff);
    cfg.fov=90;
    puts("PASS  sharpened magnified edge with unchanged flat colour");
    cfg.detail=1;
    for(int preset:{1,2}) {
        cfg.setDetail(preset);
        assert(sample(0,12,30)==0xff0000ff && sample(0,50,30)==0xffff00ff);
        int last=-1;
        for(int i=25;i<=39;i++) {
            int col=(sample(0,i,32)>>16)&255;
            assert(col>=last);last=col;
        }
    }
    cfg=Settings{};cfg.fov=90;cfg.viewPercent=100;cfg.hudLift=cfg.sideFit=0;
    puts("PASS  fine and focus reconstruction preserves flat colours without false edges");
    // Turn to the right while the previous game frame is still facing forward.
    // The image should move at the centre without a black flash at the right.
    assert(sample(0,30,31)==0xff0000ff);
    views[0].pose.orientation={0,-.06f,0,.99819838f};
    assert(sample(0,30,31)==0xffff00ff);
    assert((sample(0,59,31)&255)>80);
    views[0].pose.orientation=views[1].pose.orientation;
    puts("PASS  yaw shifts the centre while protecting the outer edge from black gaps");
    // Sample through a 4:3 source using a known coordinate ramp in both axes.
    for(int y=0;y<64;++y) for(int x=0;x<64;++x) pixels[y][x]=0xff000000|(x*4)|((y*4)<<8);
    context->UpdateSubresource(source.Get(),0,nullptr,pixels,256,0);
    auto original=renderer.frames[0];
    renderer.frames[0]={};
    renderer.capture(0,source.Get(),mid.axes);
    renderer.frames[0].aspect=4.f/3;
    cfg.fov=105;
    for(int preset:{0,1,2,3}) {
        cfg.clean=preset==3;
        cfg.setDetail(preset);
        const auto hit=pointAt(renderer.frames[0],views,cfg,0,mid.pos,{.265625f,.109375f,-1});
        auto actual=sample(0,40,28);
        assert(std::abs(float(actual&255)-(hit.x*256-2))<2);
        assert(std::abs(float((actual>>8)&255)-(hit.y*256-2))<2);
    }
    cfg.clean=false;cfg.setDetail(0);cfg.initialFov=0; // restore the variable calibration used in subsequent fixtures
    puts("PASS  GPU source ramp and Touch ray match in Wide, Fine, Focus and filtered Clear");
    for(int x=8;x<=56;x+=8) {
        auto value=sample(0,x,32)&255;
        float expected=126+(x-31.5f)*4/(calibration(cfg)*4.f/3);
        assert(std::abs(float(value)-expected)<2);
    }
    puts("PASS  linear peripheral mapping across seven screen positions");
    auto initial=sample(0,59,51);
    cfg.viewPercent=110;cfg.sideFit=80;cfg.hudLift=3;
    auto wider=sample(0,59,51);
    assert((wider&255)>(initial&255)+24 && ((wider>>8)&255)>((initial>>8)&255)+6);
    assert((sample(0,4,51)&255)<45);
    assert((sample(0,32,32)&255)>125 && (sample(0,32,32)&255)<130);
    cfg.overview=true;
    auto overviewPixel=sample(0,45,41);
    cfg.viewPercent=100;cfg.hudLift=cfg.sideFit=0;
    assert(sample(0,45,41)==overviewPixel);
    cfg.overview=false;cfg.fov=90;
    renderer.frames[0]=original;
    cfg.hudLift=3;
    renderer.pointer=Pointer::client(16,32,64,64,0);
    cfg.cursorSize=40;
    auto lifted=sample(0,16,30);
    assert((lifted&255)>235 && ((lifted>>8)&255)>210);
    cfg.cursorSize=13;cfg.hudLift=0;renderer.pointer={};
    puts("PASS  live zoom, peripheral HUD fit, lift, cursor alignment and unchanged F10");
    D3D11_TEXTURE2D_DESC dd{};
    dd.Width=dd.Height=64;dd.MipLevels=dd.ArraySize=dd.SampleDesc.Count=1;
    dd.Format=DXGI_FORMAT_R32_FLOAT;dd.BindFlags=D3D11_BIND_SHADER_RESOURCE;
    ComPtr<ID3D11Texture2D> depth;
    ComPtr<ID3D11ShaderResourceView> srv;
    check(device->CreateTexture2D(&dd,nullptr,&depth),"test depth");
    check(device->CreateShaderResourceView(depth.Get(),nullptr,&srv),"depth view");
    float z[64][64]{};
    context->UpdateSubresource(depth.Get(),0,nullptr,z,256,0);
    cfg.stereo=1;cfg.depthStrength=25;
    renderer.snapshotDepth(srv.Get(),cfg);
    assert(renderer.depthValid);
    assert(renderer.requestRange());
    context->Flush();
    float low=0,high=1;
    for(int n=0;n<200 && !renderer.range(low,high);++n) Sleep(1);
    assert(!renderer.reading && close(low,high));
    puts("PASS  asynchronous flat depth map readback");
    // ReShade can overwrite its texture before the next camera reply.
    for(auto& row:z) for(auto& value:row) value=1;
    context->UpdateSubresource(depth.Get(),0,nullptr,z,256,0);
    renderer.eyeOffset[0]={-.032f,0,0};renderer.eyeOffset[1]={.032f,0,0};
    renderer.frames[1]=renderer.frames[0];
    auto turned=level(V{.1f,0,-1}.unit());
    assert(!renderer.updateSource(0,source.Get(),false,turned,mid.axes,cfg));
    assert(renderer.depthValid && close(renderer.frames[0].axes.forward.x,0));
    assert(sample(0,32,33)==0xff0000ff && sample(1,31,33)==0xffff00ff);
    cfg.reverseDepth=true;
    for(auto& row:z) for(auto& value:row) value=0;
    context->UpdateSubresource(depth.Get(),0,nullptr,z,256,0);
    renderer.snapshotDepth(srv.Get(),cfg);
    assert(sample(0,32,33)==0xffff00ff && sample(1,31,33)==0xff0000ff);
    cfg.reverseDepth=false;
    for(auto& row:z) for(int i=32;i<64;++i) row[i]=1;
    context->UpdateSubresource(depth.Get(),0,nullptr,z,256,0);
    renderer.snapshotDepth(srv.Get(),cfg);
    assert(renderer.depthValid);
    assert(((sample(0,32,33)>>16)&255)<200 && ((sample(1,31,33)>>16)&255)>120);
    assert(renderer.requestRange());
    context->Flush();
    for(int n=0;n<200 && !renderer.range(low,high);++n) Sleep(1);
    assert(!renderer.reading && high-low>.9f);
    puts("PASS  foreground and background depth range distinct");
    renderer.snapshotDepth(nullptr);
    assert(!renderer.depthValid && sample(1,31,33)==0xff0000ff);
    puts("PASS  matched depth snapshot, stereo displacement, reversed Z, depth transition and missing depth");
    // Alternating near/far depth plus narrow one-pixel structures. The source
    // coordinate ramp must stay ordered, with no breaks or duplicate outlines.
    for(int y=0;y<64;++y) for(int x=0;x<64;++x) {
        pixels[y][x]=0xff000000|(x*4)|((y*4)<<8)|((x%7==0)?0xff0000:0);
        z[y][x]=(x<23 || (x>40 && (x%7==0 || (x+y)%2)))?1.f:0.f;
    }
    context->UpdateSubresource(source.Get(),0,nullptr,pixels,256,0);
    context->UpdateSubresource(depth.Get(),0,nullptr,z,256,0);
    renderer.capture(0,source.Get(),mid.axes);renderer.frames[1]=renderer.frames[0];
    renderer.snapshotDepth(srv.Get(),cfg);
    cfg.sharp=0;
    unsigned red[2][64]{};
    for(int e=0;e<2;++e) {
        int peaks=0;
        bool line=false;
        for(int x=6;x<58;++x) {
            auto pix=sample(e,x,31);
            red[e][x]=pix&255;
            int delta=int(red[e][x])-int(red[e][x-1]);
            if(x>6) assert(delta>=1 && delta<=7);
            bool blue=((pix>>16)&255)>160;
            if(blue && !line) ++peaks;
            line=blue;
        }
        assert(peaks==8);
    }
    assert(red[1][32]>red[0][32]+8 && red[0][10]==red[1][10]);
    puts("PASS  noisy depth, eight thin structures preserved per eye, distinct near and far disparity");
    cfg.fresh=true;
    assert(renderer.updateSource(0,source.Get(),false,mid.axes,mid.axes,cfg,cfg.fov));
    assert(!renderer.depthValid);
    assert(!renderer.updateSource(0,source.Get(),false,mid.axes,turned,cfg,cfg.fov));
    renderer.viewYaw=.02f;
    assert(!renderer.updateSource(0,source.Get(),false,mid.axes,mid.axes,cfg,cfg.fov));
    renderer.viewYaw=0;cfg.fresh=false;
    assert(!renderer.updateSource(0,source.Get(),false,mid.axes,mid.axes,cfg,cfg.fov));
    puts("PASS  refresh steady game images, guard active head turns, Q/E and matched-frame fallback");
    cfg.reproject=false;
    assert(renderer.updateSource(0,source.Get(),false,mid.axes,turned,cfg));
    assert(close(renderer.frames[0].axes.forward.x,turned.forward.x));
    cfg.reproject=true;
    assert(renderer.updateSource(0,source.Get(),true,mid.axes,turned,cfg));
    assert(close(renderer.frames[0].axes.forward.x,0));
    dd.Format=DXGI_FORMAT_R24G8_TYPELESS;dd.BindFlags|=D3D11_BIND_DEPTH_STENCIL;
    check(device->CreateTexture2D(&dd,nullptr,depth.ReleaseAndGetAddressOf()),"D24 S8 source");
    D3D11_SHADER_RESOURCE_VIEW_DESC view{};
    view.Format=DXGI_FORMAT_R24_UNORM_X8_TYPELESS;
    view.ViewDimension=D3D11_SRV_DIMENSION_TEXTURE2D;
    view.Texture2D.MipLevels=1;
    check(device->CreateShaderResourceView(depth.Get(),&view,srv.ReleaseAndGetAddressOf()),"D24 depth view");
    renderer.snapshotDepth(srv.Get());
    assert(renderer.depthValid);
    puts("PASS  camera reply hold, F5 direct mode, confirmed frame and typeless D24 snapshot");
    testSession(device.Get(),renderer.frames);
    HMODULE addon=LoadLibraryW(L"build\\BattlefieldVR.addon64");
    assert(addon && GetProcAddress(addon,"AddonInit") && GetProcAddress(addon,"AddonUninit"));
    FreeLibrary(addon);
    puts("PASS  x64 add-on load and exports");
}
