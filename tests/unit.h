    // Part of tests/app.cpp: one unit under control, in the real frame loop.
    {
        // Sword swings from hand poses at 90 Hz. The head stays at the origin.
        SwordArm arm;XrTime t=1000000000;const Basis look=level({0,0,-1});
        int light=0,heavy=0;bool everGuard=false,everCharged=false;
        auto pose=[&](V fist,V blade) {
            t+=11111111;
            auto e=arm.update(fist,blade.unit(),look,t);
            light+=e==SwordArm::Light;heavy+=e==SwordArm::Heavy;
            everGuard|=arm.guard;everCharged|=arm.charged;
        };
        // From one place to another in the given time, easing in and out.
        V fist{.25f,-.45f,-.25f},blade{0,.7f,-.7f};
        auto go=[&](V f,V b,float seconds) {
            const V f0=fist,b0=blade;b=b.unit();
            const int n=std::max(1,int(seconds*90));
            for(int i=1;i<=n;i++) {
                float k=float(i)/n;k=k*k*(3-2*k);
                fist=f0+(f-f0)*k;blade=(b0+(b-b0)*k).unit();pose(fist,blade);
            }
        };
        auto wait=[&](float s) {for(int i=0;i<int(s*90);i++) pose(fist+V{.002f*std::sin(i*.7f),.002f*std::cos(i*.9f),0},blade);};
        wait(.5f);assert(!light && !heavy && !everGuard);
        // Walking pace: arms that hang and sway, slow gestures, aiming.
        for(int i=0;i<6;i++) {go({.30f,-.62f,-.05f},{0,-.3f,-1},.45f);go({.28f,-.55f,-.35f},{0,.1f,-1},.45f);}
        go({.05f,-.30f,-.45f},{-.6f,.5f,-.6f},.8f);go({.25f,-.45f,-.25f},{0,.7f,-.7f},.8f);
        assert(!light && !heavy);
        // Diagonal cuts, there and back, count once each.
        for(int i=0;i<4;i++) {
            const int before=light;
            go({-.25f,-.55f,-.40f},{-.8f,-.45f,-.4f},.20f);wait(.30f);assert(light==before+1);
            go({.30f,-.20f,-.30f},{.6f,.7f,-.3f},.55f);wait(.2f);assert(light<=before+2);
        }
        light=0;
        // Quick blows left and right without a rest in between.
        go({.35f,-.35f,-.35f},{.9f,.1f,-.4f},.5f);wait(.3f);light=0;
        for(int i=0;i<3;i++) {go({-.30f,-.35f,-.40f},{-.9f,.05f,-.4f},.22f);go({.35f,-.35f,-.40f},{.9f,.05f,-.4f},.22f);}
        assert(light>=5 && light<=6 && !heavy);
        // Raised and held: the next blow is a heavy one, and only that one.
        go({.25f,.12f,.02f},{.1f,.5f,.85f},.45f);wait(.2f);light=heavy=0;assert(!arm.charged);
        wait(.35f);assert(arm.charged && !light);
        go({.0f,-.60f,-.50f},{-.1f,-.6f,-.8f},.24f);wait(.4f);assert(heavy==1 && !light && !arm.charged);
        go({.25f,-.35f,-.35f},{.7f,.5f,-.5f},.5f);wait(.2f);light=heavy=0;
        go({-.25f,-.50f,-.40f},{-.8f,-.3f,-.5f},.2f);wait(.2f);assert(light==1 && !heavy);
        // Across the face it guards, and lets go again.
        everGuard=false;go({.28f,-.12f,-.40f},{-1,.05f,-.05f},.5f);wait(.2f);assert(arm.guard);
        go({.25f,-.5f,-.25f},{0,.7f,-.7f},.4f);wait(.1f);assert(!arm.guard);
        // A jump of the tracking is no blow.
        light=heavy=0;pose({-.6f,.3f,-.7f},{-1,0,0});pose(fist,blade);wait(.3f);assert(!light && !heavy);
        const int n=arm.strikes;arm.lose();assert(arm.strikes==n);
        puts("PASS  sword swings: cuts, combinations, heavy blows, guard, and no blow from slow or lost hands");
    }
    {
        // The packet stays inside the script's limit, even at its worst.
        Link worst;worst.folder=app.link.folder;worst.id=16777215;worst.seq=999998;
        auto& d=worst.drive;d.on=true;d.buttons=255;d.x=d.y=d.zoom=-1;d.yaw=-3.1416f;
        d.hand={-3.999f,-3.999f,-3.999f};d.point={-.577f,-.577f,-.577f};d.swings=d.pick=d.cast=d.place=9999;
        Settings s;s.stereo=3;s.fov=110;s.eyeClock=s.freeEyes=true;
        CardAction a;a.serial=99999;a.x=a.y=-1;a.slot=-4;
        Pose p;p.pos={-4999.123456f,-4999.123456f,-4999.123456f};p.axes.forward=V{-.577f,-.577f,-.577f};
        worst.send(2,p,s,a,{},0,{-.032f,-.032f,-.032f},999990);
        assert(strstr(worst.line," U 255 -1.00 -1.00 -1.00 ") && strlen(worst.line)<=511);
        int seq=0;assert(sscanf(strrchr(worst.line,' '),"%d",&seq)==1 && seq==worst.seq);
        worst.id=0;
        UnitState u;
        assert(u.parse(" UNIT 273 80 70 -1 3 1 2 0.00 Wind_of_Death TICKS") && u.on && u.has(UnitState::First) && !strcmp(u.ability,"Wind of Death"));
        assert(!UnitState().parse(" UNIT 1 200 70 -1 3 1 2 0.00 x") && !UnitState().parse(" UNIT 1 20 70"));
        puts("PASS  unit control packet and reply");
    }
    {
        // Buttons and sticks of the unit, without a runtime.
        app.xr=std::make_unique<Session>();app.unit={};app.link.drive={};app.unit.on=true;
        Wrist w;Pose mid;w.oriented[0]=w.oriented[1]=w.tracked[0]=w.tracked[1]=true;w.aimValid=true;w.menuDown=false;
        w.aims[1].orientation.w=w.grips[1].orientation.w=1;w.aims[1].position={.2f,-.3f,-.4f};w.ray={0,0,-1};
        w.grips[1].position={.2f,-.5f,-.3f};
        XrTime at=5000000000;auto& d=app.link.drive;
        auto step=[&] {at+=11111111;app.driveUnit(w,mid,true,at);};
        step();assert(d.on && !d.buttons && !d.x && !d.y);
        w.stickPos[0]={.1f,.1f};step();assert(!d.x && !d.y);
        w.stickPos[0]={0,1};step();assert(d.y==1 && !d.buttons);
        w.leftClick=true;step();w.leftClick=false;step();assert(d.buttons==UnitDrive::Sprint);
        w.stickPos[0]={};step();w.stickPos[0]={.7f,.7f};step();assert(!d.buttons && d.x>.6f && std::abs(d.x-d.y)<.001f);
        w.stickPos[0]={};w.triggerDown=true;step();assert(d.buttons==UnitDrive::Attack);w.triggerDown=false;
        w.leftGrip=.9f;step();assert(d.buttons==UnitDrive::Block);
        w.menuDown=true;step();assert(d.buttons==UnitDrive::Block);w.leftGrip=0;step();assert(d.buttons==UnitDrive::Fly);w.menuDown=false;
        w.aDown=w.bDown=w.leftDown=true;step();assert(d.buttons==(UnitDrive::Jump|UnitDrive::Mode|UnitDrive::Lock));w.aDown=w.bDown=w.leftDown=false;
        w.rightClick=true;step();assert(d.buttons==UnitDrive::View);w.rightClick=false;
        w.stickPos[1]={.1f,.95f};step();assert(d.zoom>.9f);w.stickPos[1]={.95f,.2f};step();assert(!d.zoom);w.stickPos[1]={};
        // X with the right stick picks, X with the trigger casts, a tap on X repeats.
        const int pick=d.pick,cast=d.cast;
        w.xDown=true;step();w.stickPos[1]={.9f,0};step();step();assert(d.pick==pick+1);w.stickPos[1]={};step();
        w.stickPos[1]={-.9f,0};step();w.stickPos[1]={};step();assert(d.pick==pick && !d.buttons);
        w.triggerDown=true;step();step();assert(d.cast==cast+1 && !d.buttons);
        w.xDown=false;step();assert(!d.buttons && d.cast==cast+1);w.triggerDown=false;step();
        w.triggerDown=true;step();assert(d.buttons==UnitDrive::Attack);w.triggerDown=false;
        w.xDown=true;step();testTime+=100;w.xDown=false;step();assert(d.cast==cast+2);
        w.xDown=true;step();testTime+=900;step();w.xDown=false;step();assert(d.cast==cast+2);
        // A cut with the right hand is one swing. Not while the unit shoots.
        auto cut=[&] {
            const int n=d.swings;
            for(int i=0;i<20;i++) step();
            for(int i=0;i<18;i++) {
                const float k=i/17.f,a=1.5f*k-.7f;
                w.grips[1].position={.3f-.5f*k,-.3f-.2f*k,-.35f};
                w.grips[1].orientation={0,std::sin(a*.5f),0,std::cos(a*.5f)};step();
            }
            for(int i=0;i<30;i++) step();
            return d.swings-n;
        };
        assert(cut()==1);
        app.unit.state.flags=UnitState::Ranged;assert(cut()==0);
        app.unit.state.flags=0;app.cfg.controls.swordArm=false;assert(cut()==0);app.cfg.controls.swordArm=true;
        // Nothing is left pressed when the menu opens or tracking stops.
        w.stickPos[0]={0,1};w.leftGrip=1;app.driveUnit(w,mid,false,at);assert(d.on && !d.buttons && !d.y);
        app.unit.leaving=true;step();assert(!d.on);
        app.xr.reset();app.unit={};app.link.drive={};
        puts("PASS  unit buttons, sticks, abilities and swings");
    }
    {
        Script battle(L"battle.lua unit");script=&battle;
        made=events=0;
        for(int i=0;i<4;i++) script->tick(time,p,f);
        app.launch(&rt,Mode::VR);
        while(!app.xr || app.submits<6) {frame();if(app.mode==Mode::Idle) throw std::runtime_error("Unit battle did not start");}
        play(40,"before-the-unit");
        const V home=p;
        auto take=[&] {
            app.followAsked=testTime;
            for(int i=0;i<60 && !app.unit.on;i++) {frame();if(app.mode==Mode::Idle) throw std::runtime_error("Unit control stopped VR");}
        };
        take();
        assert(app.unit.on && app.following && app.followRequest && app.unit.state.health==100 && app.unit.state.stamina==70);
        for(int i=0;i<20;i++) frame();
        // Behind the man, a life-size pair of eyes, while he walks on.
        int both=play(200,"third-person");
        auto man=[&] {return V{p.x,0,p.z};};
        printf("   unit camera at %.2f %.2f %.2f | both eyes new %d of 200 | resyncs %d\n",p.x,p.y,p.z,both,app.paired.recoveries);
        // The bare screen: no panel box may cut into the picture or lie over it.
        assert(app.xr->renderer.noHud && app.unit.on);
        for(auto& b:app.xr->renderer.currentHud.boxes) assert(!b.valid());
        assert(both>=185 && app.xr->renderer.sync.active && p.y>1.9f && p.y<3.6f);
        assert(man().dot(man())<45.f*45.f);
        const int before=shakes;
        script->say("hit\n");for(int i=0;i<6;i++) frame();
        assert(app.unit.hits==1);(void)before;
        // The same button gives the player's own camera back.
        take();for(int i=0;i<40 && app.unit.on;i++) frame();
        for(int i=0;i<12;i++) frame();
        assert(!app.unit.on && !app.following && !app.followRequest && !app.link.drive.on);
        V gone=p-home;printf("   back to %.2f %.2f %.2f, %.2f from the start\n",p.x,p.y,p.z,std::sqrt(gone.dot(gone)));
        assert(gone.dot(gone)<9);
        // The man falls: the camera comes back by itself.
        take();assert(app.unit.on);for(int i=0;i<20;i++) frame();
        script->say("lose\n");for(int i=0;i<30;i++) frame();
        gone=p-home;assert(!app.unit.on && !app.followRequest && gone.dot(gone)<9);
        // Taken with the mod's own key instead.
        script->say("key\n");for(int i=0;i<40;i++) frame();
        assert(app.unit.on && app.following && p.y<3.6f);
        assert(play(60,"keyboard-start")>=50);
        app.stop("Unit part complete");for(int i=0;i<3;i++) script->tick(time+=.02,p,f);
        script=nullptr;
        puts("PASS  one unit under control in stereo: enter, walk, leave, loss and keyboard start");
    }
    {
        // Without the third-person mod the button gives the unit camera's answer.
        Script plain;script=&plain;made=events=0;
        for(int i=0;i<4;i++) script->tick(time,p,f);
        app.launch(&rt,Mode::VR);
        while(!app.xr || app.submits<6) frame();
        app.followAsked=testTime;for(int i=0;i<60;i++) frame();
        assert(!app.unit.on && app.unit.noMods && !app.followRequest && app.mode!=Mode::Idle);
        app.stop("No third-person mod");script=nullptr;
        puts("PASS  missing third-person mod is reported and VR goes on");
    }
