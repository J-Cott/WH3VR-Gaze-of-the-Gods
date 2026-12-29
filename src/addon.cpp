#include "session.h"
#include "hand.h"
#include "desktoplook.h"
#include "scroll.h"
#include "link.h"
#include "timing.h"
#include "lens.h"
#include "paired.h"
#include "swing.h"
#include <atomic>
#include <reshade.hpp>
#include <memory>
#include <chrono>
#include <map>
#include <Xinput.h>

namespace bvr {
using Runtime=reshade::api::effect_runtime;
enum class Mode { Idle, Probe, VR, Partial };
static std::atomic<DWORD> sampleThread{0};
struct App {
    Link link;
    Settings cfg;
    Runtime* owner=nullptr;
    Mode mode=Mode::Idle;
    std::unique_ptr<Session> xr;
    Rig rig,preFollow;
    PosePipeline pipeline;
    CaptureHistory::Stamp matched{};
    int eye=0,delay=0,captured=0;
    bool connected=false,anchored=false,confirmed=false;
    ULONGLONG start=0,last=0;
    std::chrono::steady_clock::time_point lastMovement{};
    float maxError=0,minDot=1;
    DesktopChord desktop[4],partialChord[4],spaceKey;
    PartialControls flat;
    PartialMouse flatMouse;
    DesktopBanner banner;
    DesktopLook tracker;
    ScrollListener scroll;
    bool scrollMode=false,oldScroll=false,screenMode=false,oldScreen=false;
    int heartbeat=3;
    bool bigger=false,smaller=false;
    int scrollAxes=0;
    bool headEnabled=false,axisLost=false;
    ULONGLONG retrySteam=0;
    int slot=-1;
    bool oldPartial=false,oldHead=false,announced=false;
    bool replyPending=false;
    // A quick second click on a unit card. The game's own double-click moves
    // the camera to the unit. The script checks that and helps if it has not.
    TouchTaps flatTaps;
    CardAction flatAction{};
    bool flatAsk=false;
    void watchTaps(int before,Pointer at) {
        if(at.x<0 && flat.hand.held==before) return;
        if(flatTaps.update(before,flat.hand.held,at,GetTickCount64())!=TouchTaps::Next) return;
        flatAction.tap(flatTaps.anchor,TouchTaps::Next);flatAsk=true;
        link.log("Partial VR | double-click %d | %.4f %.4f",flatAction.serial,flatAction.x,flatAction.y);
    }
    ULONGLONG nextPad=0,nextPulse=0;
    void status(const char* message) {
        link.log("Partial VR | %s",message);
        banner.ui.show("%s",message);
    }
    void drawNotice(Runtime* rt,reshade::api::resource_view rtv) {
        if(!banner.ui.until) return;
        if(GetTickCount64()>=banner.ui.until) {banner={};return;}
        if(!banner.show(reinterpret_cast<ID3D11Device*>(rt->get_device()->get_native()),
                        reinterpret_cast<ID3D11RenderTargetView*>(rtv.handle))) {
            link.log("Partial VR status display unavailable");banner={};
        }
    }
    ULONGLONG pollAfter[4]{};
    bool desktopToggle(bool active,int& partialPad) {
        bool fire=false;
        const auto now=GetTickCount64();
        for(DWORD i=0;i<4;i++) {
            if(!active) {partialChord[i]=desktop[i]={};pollAfter[i]=0;continue;}
            if(now<pollAfter[i]) continue;
            XINPUT_STATE state{};
            const bool present=XInputGetState(i,&state)==ERROR_SUCCESS;
            pollAfter[i]=now+(present?15:1000);
            const WORD buttons=state.Gamepad.wButtons;
            if(partialChord[i].update(present,(buttons&XINPUT_GAMEPAD_LEFT_SHOULDER) && state.Gamepad.bLeftTrigger<32,
                                      (buttons&XINPUT_GAMEPAD_B)!=0)) partialPad=int(i);
            fire|=desktop[i].update(present,(buttons&XINPUT_GAMEPAD_LEFT_SHOULDER)!=0,
                                    (buttons&XINPUT_GAMEPAD_LEFT_THUMB)!=0);
        }
        return fire;
    }
    bool oldF5=false,oldF6=false,oldF7=false,oldF8=false,oldF9=false,oldF10=false;
    bool wider=false,closer=false,higher=false,lower=false,defaults=false;
    bool leftBracket=false,rightBracket=false,oldF11=false,oldSides=false;
    int initialSharp=0,initialSide=0;
    CardAction action{};
    bool following=false,oldInsert=false;
    ULONGLONG followAsked=0;
    // The game's K key hides its whole interface at shoulder height. The
    // script reports what is really on screen, because K only toggles.
    struct FollowHud {
        bool hid=false,user=false;int tries=0;ULONGLONG at=0;
        // True when K has to be pressed now. ui: 1 shown, 0 hidden.
        bool wants(bool following,int ui,ULONGLONG now) {
            if(!following && !hid) {*this={};return false;}
            if(ui<0 || now-at<700) return false;
            if(following) return !user && ui==1 && tries<3;
            if(ui==1) {*this={};return false;}
            return tries<6;
        }
        void pressed(bool following,ULONGLONG now) {
            if(following) hid=true;
            ++tries;at=now;
        }
    } followHud;
    int uiShown=-1;
    // One unit under control: the third-person mod plays it, the headset is
    // the camera and the controllers are its keys.
    struct UnitControl {
        bool on=false,asked=false,leaving=false,noMods=false,instead=false;
        bool runs=false,oldClick=false,oldView=false,oldX=false,flicked=false,spentTrigger=false,adopted=false;
        int flick=0,hits=0,hurts=0;
        ULONGLONG xSince=0,named=0,helped=0;
        UnitState state;
        SwordArm arm;
        float glow=0;
        char shown[48]{};
        // The packet carries the controllers from the request to the end.
        bool drives() const {return (on || asked) && !leaving;}
        bool sword() const {return on && !state.has(UnitState::Ranged) && !state.has(UnitState::Armed);}
    } unit;
    // Fill in the controllers for the script, once per frame.
    void driveUnit(const Wrist& w,const Pose& mid,bool live,XrTime time) {
        auto& d=link.drive;
        d.on=unit.drives();
        if(!d.on) return;
        d.buttons=0;d.x=d.y=d.zoom=0;d.yaw=rig.yaw;
        if(w.oriented[1]) {
            d.hand=rig.local(vec(w.aims[1].position)-mid.pos);
            d.point=rig.local(w.aimValid?w.ray:head(w.aims[1].orientation).forward);
        }
        const V reach=d.hand;
        if(std::sqrt(reach.dot(reach))>4) d.hand={};
        auto press=[&](bool down,UnitDrive::Button b) {if(down) d.buttons|=b;};
        auto rest=[&] {unit.arm.lose();unit.runs=false;unit.oldX=false;unit.spentTrigger=true;};
        if(!live || !unit.on) {rest();return;}
        const auto now=GetTickCount64();
        auto dead=[](float v) {return std::copysign(std::clamp((std::abs(v)-.18f)/.72f,0.f,1.f),v);};
        const auto l=w.stickPos[0],r=w.stickPos[1];
        // A round dead zone keeps every direction of the walk.
        const float size=std::sqrt(l.x*l.x+l.y*l.y);
        if(size>.18f) {const float k=std::min(1.f,(size-.18f)/.72f)/size;d.x=l.x*k;d.y=l.y*k;}
        if(size<=.18f) unit.runs=false;
        if(w.leftClick && !unit.oldClick && !w.rightClick) unit.runs=!unit.runs;
        unit.oldClick=w.leftClick;
        press(unit.runs && size>.18f,UnitDrive::Sprint);
        if(!w.triggerDown) unit.spentTrigger=false;
        if(w.xDown) {
            // X and the right stick choose an ability, X and the trigger use it.
            if(!unit.oldX) {unit.xSince=now;unit.flicked=false;unit.flick=0;unit.named=0;}
            const int side=r.x>.6f?1:r.x<-.6f?-1:std::abs(r.x)<.3f?0:unit.flick;
            if(side && side!=unit.flick) {d.pick+=side;unit.flicked=true;unit.named=0;}
            unit.flick=side;
            if(w.triggerDown && !unit.spentTrigger) {++d.cast;unit.spentTrigger=unit.flicked=true;}
            if(!unit.named || now-unit.named>1700 || strcmp(unit.shown,unit.state.ability)) {
                unit.named=now;strcpy_s(unit.shown,unit.state.ability);
                xr->renderer.overlay.show("%d   %s%s",unit.state.slot,unit.state.ability,
                    unit.state.has(UnitState::AbilityReady)?"":"   /   Not ready");
            }
        } else {
            // A short tap on X alone uses the ability shown last.
            if(unit.oldX && !unit.flicked && now-unit.xSince<280) ++d.cast;
            press(w.triggerDown && !unit.spentTrigger,UnitDrive::Attack);
            press(w.bDown,UnitDrive::Mode);press(w.aDown,UnitDrive::Jump);
            if(std::abs(r.y)>std::abs(r.x)*1.2f) d.zoom=dead(r.y);
            press(w.leftDown,UnitDrive::Lock);
        }
        unit.oldX=w.xDown;
        press(w.rightClick && !w.leftClick && !w.bothDown,UnitDrive::View);
        press(w.menuDown && w.leftGrip<.4f,UnitDrive::Fly);
        const bool fence=cfg.controls.swordArm && unit.sword() && w.tracked[1];
        bool guard=false;
        if(fence) {
            const auto look=Basis(mid.axes);
            const bool was=unit.arm.charged;
            const auto hit=unit.arm.update(vec(w.grips[1].position)-mid.pos,swordPose(w.grips[1],cfg.controls.swordTilt).forward,look,time);
            // Only a lord, hero or monster can guard. A man in a regiment cannot.
            guard=unit.arm.guard && unit.state.has(UnitState::Single);
            if(unit.arm.charged && !was) w.pulse(xr->session,true,.35f,.05f);
            if(hit!=SwordArm::Nothing) {
                ++d.swings;d.heavy=hit==SwordArm::Heavy;
                w.pulse(xr->session,true,d.heavy?.45f:.22f,d.heavy?.09f:.05f);
                if(d.swings<=60 || d.swings%50==0)
                    link.log("Sword | swing %d | heavy %d | %.1f m/s",d.swings,int(d.heavy),unit.arm.speed);
            }
        } else unit.arm.lose();
        press(w.leftGrip>.5f || guard,UnitDrive::Block);
    }
    // What the script says about the unit, with every reply.
    void hearUnit(const UnitState& s) {
        auto& w=xr->wrist;
        if(s.on && unit.on) {
            if(s.hits!=unit.hits) w.pulse(xr->session,true,.85f,.10f);
            if(s.hurts!=unit.hurts) {w.pulse(xr->session,false,.6f,.09f);w.pulse(xr->session,true,.35f,.06f);}
            if(s.has(UnitState::Ranged)!=unit.state.has(UnitState::Ranged)) {
                xr->renderer.overlay.show(s.has(UnitState::Ranged)?"Ranged   /   Aim with the right hand":"Melee   /   Swing the sword");
                link.log("Unit control | ranged %d",int(s.has(UnitState::Ranged)));
            }
        }
        if(s.on && unit.on && s.has(UnitState::Armed) && !unit.state.has(UnitState::Armed))
            xr->renderer.overlay.show("%s   /   Point and pull the trigger   /   B cancels",s.ability);
        unit.hits=s.hits;unit.hurts=s.hurts;
        if(s.on) unit.state=s;
    }
    void letUnitGo() {
        unit.on=unit.asked=unit.leaving=unit.adopted=false;unit.state={};unit.arm.lose();
        link.drive.on=false;
    }
    GroupKeys groupKeys;
    int groupMask=0,groupMade=0;bool groupsRead=false,unitsChosen=false,groupDown=false,groupHeld=false;
    int followRequest=0;
    DoubleClick clicks{};
    TouchTaps taps{};
    void resetClicks(){clicks={};taps={};}
    Overview hudMode{};
    MotionTiming timing;
    void reportMotion() {
        const auto& w=timing.latest;
        if(paired.issued) logPairs();
        link.log("Motion %.2fs | XR %.1f/s | head turns %.1f/s | Lua %.1f/s | observed %.1f/s | move_to %.1f/s | game turns %.1f/s | peak %.1f ms | live %d | smoothing %d | correction %d | HUD %d",
            w.seconds,w.rate(w.frames),w.rate(w.heads),w.rate(w.replies),w.rate(w.samples),
            w.rate(w.moves),w.rate(w.turns),w.peak,int(cfg.liveLook),cfg.controls.headSmooth,int(cfg.reproject),int(cfg.overview));
        link.log("Scene | matrix %d | fresh %d/%d | measured %d | rendered turns %d (%.2f/s) | blend %d ms",
                 sceneView.layout,w.sceneFrames,w.frames,w.sceneSamples,w.sceneTurns,w.rate(w.sceneTurns),cfg.activeBlend);
        auto& late=sceneView.late;
        link.log("Draw camera | enabled %d | dispatch %d | bound %d | verified %d | failed %d",
            int(cfg.lateView),late.frames,late.bound,late.verified,int(late.failed));
        if(w.ticks) link.log("Lua timer | %.1f callbacks/s | %.1f pose open failures/s | %.1f new commands/s | %.1f extra eye moves/s",
                 w.rate(w.ticks),w.rate(w.misses),w.rate(w.processed),w.rate(w.extra));
        link.log("Camera poses | stream %d | sent %.1f/s | processed %.1f/s | skipped %d | average reply lag %.2f poses",
                 int(cfg.paired() || cfg.poseStream),w.rate(w.sent),w.rate(w.processed),w.skipped,w.replies?double(w.behind)/w.replies:0.);
        link.log("Pacing | overlap %d | blocked %.2f ms | wait age %.2f ms | predicted period %.2f ms | pose lag %d | eye %d%%",
                 xr && !xr->pacing.unavailable?cfg.overlap:0,w.average(w.blocked),w.average(w.age),w.average(w.period),cfg.poseLag,cfg.eyePercent);
        link.log("Frame budget | between hooks %.2f ms | setup %.2f ms | eyes and submit %.2f ms | gaps over 25 ms %d/%d | fast eyes %d | filter %d | stereo %d",
            w.average(w.outside),w.average(w.setup),w.average(w.submit),w.longGaps,w.frames,int(cfg.fastEyes),int(cfg.clean),cfg.stereo);
        link.log("Setup detail | mailbox %.2f ms | controllers %.2f ms | eye images %.2f ms | shared files %d",
            w.average(w.mailbox),w.average(w.input),w.average(w.images),int(link.direct));
    }
    MotionFilter headset;
    CapturePose capturePose;
    CaptureHistory history;
    bool oldStream=false,oldOverlap=false,oldFast=false,oldLag=false;
    void resetSample() {
        if(timing.finish(.5)) reportMotion();
        timing={};
    }
    bool oldFilter=false,oldCompare=false,oldLive=false,oldTiming=false;
    ULONGLONG compareStamp=0,compareAfter=0;
    HudRects panels{};
    CardDrag drag;
    bool inMap=false;
    ULONGLONG mapReturn=0;
    // Campaign map. The script tells which screen owns the camera.
    bool flatScene=false,heightKnown=false,flipped=false,mapNoted=false;
    float mapBase=0,mapFloor=0;
    HudRegions mapHud;
    float renderedHud() const {return xr?xr->renderer.hudShown:1;}
    float mapHeight(const Pose& mid) const {
        return std::max(4.2f,mapBase+rig.command(mid,cfg.scale).pos.y);
    }
    void enterCampaign() {
        cfg.campaign=true;cfg.scale=cfg.campaignScale;cfg.sign=1;
        cfg.fov=cfg.initialFov=cfg.wideFov=campaignFov;
        cfg.hudScale=.74f;cfg.pairFallback=false;
        cfg.controls.useMap(true);
        matched={{},0,cfg.fov,cfg.initialFov};
        link.log("Campaign map | scale %d | fixed lens %.2f deg",cfg.scale,2*std::atan(halfTan(cfg.fov))*57.29578f);
    }
    // Find the ground under the laser in the picture that is on show now.
    Pointer pointAtMap(const Pose& head,Pointer& onFlat) {
        auto& r=xr->renderer;
        const auto& w=xr->wrist;
        const auto now=GetTickCount64();
        const float scale=float(cfg.scale);
        float answer[4]{};TraceState::Ray ray;
        if(r.laserAnswer(answer,ray)) ground.answer(answer,ray,scale,now);
        if(auto* f=r.depthFrame())
            onGround=ground.place(vec(xr->views[r.sync.drawn].pose.position),f->camera.pos.y,w.rayStart,w.ray,scale,now);
        else if(heightKnown) {
            const float above=mapBase+rig.command(head,cfg.scale).pos.y-(mapFloor-4.2f);
            onGround=ground.level(centre(xr->views).pos,std::max(.5f,above)/scale,w.rayStart,w.ray);
        }
        traceLaser(r,xr->views,cfg,rig.yaw,w.rayStart,w.ray);
        r.askPaint(r.splits(r.frames[r.sync.drawn],cfg),now);
        // The click meets the camera that was asked for last, which is newer
        // than the picture on show. They differ while the head turns.
        Frame next;
        next.valid=r.frames[0].valid;next.aspect=r.frames[0].aspect;
        next.axes=r.frames[0].axes;next.yaw=r.frames[0].yaw;
        next.cameraFov=r.frames[0].cameraFov;next.baseFov=r.frames[0].baseFov;
        const auto& q=paired.requests[paired.latest%PairedEyes::capacity];
        if(onGround && q.number && q.number==paired.latest) {next.axes=q.view.axes;next.yaw=q.view.yaw;}
        const V* place=onGround?&ground.point:nullptr;
        Pointer at=pointAt(next,xr->views,cfg,rig.yaw,w.rayStart,w.ray,&r,&onFlat,place,&aim,&scenery);
        if(hand.held) {
            // Losing the target would let go of the button, and an army would
            // march to the last place. Follow the laser below a hidden panel,
            // and wait at the edge of the picture until it comes back.
            if(aim==Aim::Hidden) at=pointAt(next,xr->views,cfg,rig.yaw,w.rayStart,w.ray,nullptr,nullptr,place);
            if(at.x<0) at=mapTarget;
        }
        if(at.x>=0) mapTarget=at;
        return at;
    }
    void logAim() {
        static constexpr const char* names[]={"nothing","panel","map","hidden panel"};
        const auto* f=xr->renderer.depthFrame();
        V at{};float away=0;
        if(onGround && f) {
            const V d=ground.point-vec(xr->views[xr->renderer.sync.drawn].pose.position);
            away=std::sqrt(d.dot(d));
            at=f->camera.pos+battlefield(battleBase,rig.local(d),cfg.sign)*float(cfg.scale);
        }
        link.log("Map pointer on %s | place %.2f %.2f height %.2f | %.2f m away | edge %d | from the eye %d | answers %d | depth %d | paint %d | trigger %d grip %d",
                 names[int(aim)],at.x,at.z,at.y,away,int(ground.edge),int(ground.straight),ground.answers,int(f!=nullptr),
                 int(xr->renderer.paint.map.known),int(xr->wrist.select),int(xr->wrist.order));
    }
    // Everything needed to see from the log why two eyes did not match.
    void logCampaign() {
        link.log("Campaign camera | buffer %u bytes | candidate %d | searched %d | measured %d | placed %d | unplaced %d | heights hidden %d | offsets learned %d (%.2f %.2f %.2f) | mirrored %d",
                 sceneView.bytes,SceneView::skipDraws,sceneView.searched,paired.measured,paired.synced,paired.unplaced,paired.hiddenHeights,paired.offsets,
                 paired.shift.x,paired.shift.y,paired.shift.z,int(flipped));
        auto& p=paired;
        link.log("Campaign camera | drawn at %.3f %.3f %.3f facing %.4f %.4f %.4f | asked %.3f %.3f %.3f facing %.4f %.4f %.4f",
                 p.lastDraw.x,p.lastDraw.y,p.lastDraw.z,p.lastForward.x,p.lastForward.y,p.lastForward.z,
                 p.lastTarget.x,p.lastTarget.y,p.lastTarget.z,p.lastAim.x,p.lastAim.y,p.lastAim.z);
        if(sceneView.dumped) for(int i=0;i<18;i+=2) {
            const float* m=sceneView.dump+4*i;
            link.log("Campaign buffer | row %d | %.5f %.5f %.5f %.5f | %.5f %.5f %.5f %.5f",i,m[0],m[1],m[2],m[3],m[4],m[5],m[6],m[7]);
        }
    }
    bool oldRoll=false,oldPlus=false,oldMinus=false,oldFresh=false,oldQuality=false,oldLayout=false;
    bool moveHud=true;
    int startQuality=100,lastWidth=0,lastSceneFov=0;
    bool verifyEye=false;
    int lateFrames=0,supplemental=0;
    Hand hand;
    OrderModifier queue;
    ULONGLONG saveAnglesAt=0;
    void saveAngles() {
        if(!saveAnglesAt) return;
        saveAnglesAt=0;
        bool ok=cfg.controls.save((link.folder/L"controllers.ini").wstring());
        if(!ok && xr) xr->renderer.overlay.show("Angles changed for this session only");
        link.log("Hand angles %d | saved %d",cfg.controls.laser.angles(),int(ok));
    }
    int liftDir=0;
    float terrainGoal=20;
    // Where the laser meets the campaign map, and what it points at.
    MapLaser ground;
    Aim aim=Aim::None;
    bool onGround=false;
    // The last short click, for the campaign script. Slot 1 is a panel.
    CardAction mapClick{};
    Pointer clickAt{};
    ULONGLONG clickSince=0;
    void noteClick(int before,int held,Pointer at,Aim on,ULONGLONG now) {
        if(held==1 && before!=1) {clickAt=at;clickAt.button=on==Aim::Panel?1.f:2.f;clickSince=now;}
        if(before!=1 || held==1 || clickAt.x<0) return;
        const Pointer from=clickAt;clickAt={};
        const bool still=at.x>=0 && std::abs(at.x-from.x)+std::abs(at.y-from.y)<.02f;
        if(!still || now-clickSince>700) return;
        mapClick.set(from.x,from.y);mapClick.slot=int(from.button);
    }
    Pointer mapTarget{},scenery{};
    StepAside stepAside{};
    int asides=0;
    bool probingGround=false;
    WindowMouse mouse;
    SpellMap spells,abilities;
    UnitInfo stats;
    Radar radar;
    CardRect barSurface,armySurface;
    int spellReply=0;
    bool oldTrigger=false,oldGrip=false;
    ULONGLONG spellTime=0;
    bool oldCursor=false;
    bool overlayError=false,checkDepth=true;
    float longest=0;
    LensProbe lens;
    SceneView sceneView;
    PairedEyes paired;
    HudCapture hudCapture;
    // Judge the clean copy by its picture and tell the log what was found.
    void watchInterface(ID3D11Texture2D* image) {
        auto& r=xr->renderer;
        const auto now=GetTickCount64();
        r.splitWanted=cfg.clean && cfg.liveHud;
        // No interface, nothing to separate. The search would only lose its place.
        const bool on=cfg.paired() && r.splitWanted && !r.split.failed && !r.filterFailed && !r.noHud;
        int found=0;
        if(on && !gameMenu) {
            Frame* newest=nullptr;
            for(auto& f:r.frames) if(f.valid && f.clean && (!newest || f.when>newest->when)) newest=&f;
            float unchanged=0,changed=0;
            if(r.readSplitCheck(unchanged,changed)) found=hudCapture.judge(unchanged,changed,now);
            if(newest) r.requestSplitCheck(*newest,hudCapture.locked?45:2);
        }
        auto stored=Renderer::stored(image);
        const int missed=hudCapture.next(&stored,on,now);
        if(!found) found=missed;
        if(found) link.log("Interface layer | %s | target %d of %d | draw %d | battlefield unchanged %.1f%% | panels painted %.1f%%",
            found==1?"separate":found==-1?"lost, searching again":"not found, using the mask",
            hudCapture.slot()+1,hudCapture.lastCount,hudCapture.skip(),
            hudCapture.same*100,hudCapture.different*100);
    }
    bool gameMenu=false;
    bool oldPaired=false,oldLiveHud=false,oldSync=false;
    ULONGLONG depthRetry=0,depthRest=2000;
    void resetPair() {
        if(xr) {
            auto& sync=xr->renderer.sync;
            sync.active=false;sync.older.measured=false;
            for(auto& f:xr->renderer.frames) f.measured=false;
        }
        const V shift=paired.shift;
        paired={};paired.shift=shift;sceneView={};history={};eye=0;confirmed=false;
        pipeline.discard(link.seq);
        if(xr) xr->renderer.frames[1].valid=false;
    }
    void logPairs() {
        link.log("Paired cameras | sent %d | measured %d | unmatched %d | pairs %d | %.1f pairs/s | spacing %.4f m | closest target %.5f m",
                 paired.issued,paired.measured,paired.rejected,paired.pairs,paired.rate,paired.spacing,paired.nearest);
        if(paired.drawPairs) link.log("Scene viewport | %u x %u | output %u x %u",sceneView.sceneWidth,sceneView.sceneHeight,sceneView.width,sceneView.height);
        if(xr && cfg.syncEyes) {
            auto& s=xr->renderer.sync;
            link.log("Both eyes | mode %d | active %d | updates %d | viewpoints %d | placed from path %d | unplaced %d | depth check %d | rebuilt error %.4f | no parallax %.4f | hidden %.2f%%",
                cfg.syncEyes,int(s.active),paired.synced,paired.viewpoints,paired.placed,paired.unplaced,s.checks,s.rebuiltError,s.flatError,s.hidden*100);
        }
        if(paired.drawPairs) link.log("Matrix stereo | missing left %d | angle gaps %d | separation gaps %d | exact without nearby reply %d | preview %d",
            paired.missingRig,paired.angleMiss,paired.invalidPair,paired.unconfirmed,paired.preview);
        link.log("Late stereo replies | retried %d | recovered views %d",paired.retried,paired.recovered);
        link.log("Stereo refresh | %.1f updates/s | rolling %d | one-frame %d | busy %d | invalid spacing %d | resyncs %d | last pair age %llu ms",
            paired.refresh,paired.rolled,paired.early,sceneView.lateReads,paired.invalidPair,paired.recoveries,
            GetTickCount64()-(paired.completed?paired.completed:paired.started));
        if(xr) link.log("Live HUD | on %d | fresh game textures %d | XR submissions %d",
                        int(cfg.liveHud),xr->renderer.liveFrames,submits);
        if(!paired.pairs || paired.recovering) link.log("Paired diagnostic | last GPU %.3f %.3f %.3f | latest Lua target %.3f %.3f %.3f",
            paired.lastDraw.x,paired.lastDraw.y,paired.lastDraw.z,paired.lastTarget.x,paired.lastTarget.y,paired.lastTarget.z);
    }
    V battleBase{};
    bool oldMatrix=false,usingMatrix=false,oldLate=false;
    XrTime lastDisplay=0;
    bool monitorScene() const {
        return cfg.renderCamera && cfg.shared() && cfg.reproject && cfg.liveLook && cfg.vertical &&
               cfg.fresh && !cfg.delay && !cfg.poseLag && !cfg.tactical && !cfg.overview;
    }
    int sampleAfter=-1,remaining=0;
    void scheduleLens() {
        sampleThread.store(0);
        lens={};sampleAfter=captured+12;remaining=2;
    }
    void checkLens(const Frame& source) {
        sampleThread.store(0);
        if((monitorScene() || cfg.paired()) && source.valid && battleBase.dot(battleBase)>.99f) {
            sceneView.arm(source.width,source.height,cfg.paired());
            sampleThread.store(GetCurrentThreadId());
        } else sceneView={};
        if(!cfg.measure || !source.valid) return;
        if(lens.requested && ++lens.age>=6) lens.read(xr->renderer.immediate.Get(),link);
        if(!remaining || captured<sampleAfter || lens.requested) return;
        lens.width=source.width;lens.height=source.height;lens.requested=cfg.fov;
        --remaining;sampleAfter=captured+60;
        sampleThread.store(GetCurrentThreadId());
    }
    int initialView=0,initialLift=0,held=0,turnDir=0;
    Pose frozen{};
    bool haveFrozen=false;
    int depthState=-1,poses=0,submits=0,rollMax=0;
    ULONGLONG warmup=0;
    static ID3D11ShaderResourceView* depthView(Runtime* rt,float aspect) {
        // Get the Generic Depth semantic through an installed effect (no preset edits).
        auto h=rt->find_texture_variable(nullptr,"DepthBufferTex");
        if(!h.handle) h=rt->find_texture_variable(nullptr,"V__ReShade__DepthBufferTex");
        if(!h.handle) h=rt->find_texture_variable(nullptr,"V__SuperDepth3DVR__DepthBufferTex");
        if(!h.handle) return nullptr;
        reshade::api::resource_view view{};
        rt->get_texture_binding(h,&view,nullptr);
        if(!view.handle) return nullptr;
        auto srv=reinterpret_cast<ID3D11ShaderResourceView*>(view.handle);
        D3D11_SHADER_RESOURCE_VIEW_DESC desc{};
        srv->GetDesc(&desc);
        if(desc.ViewDimension!=D3D11_SRV_DIMENSION_TEXTURE2D) return nullptr;
        if(desc.Format!=DXGI_FORMAT_R32_FLOAT && desc.Format!=DXGI_FORMAT_R24_UNORM_X8_TYPELESS &&
           desc.Format!=DXGI_FORMAT_R16_UNORM && desc.Format!=DXGI_FORMAT_R32_FLOAT_X8X24_TYPELESS) return nullptr;
        ComPtr<ID3D11Resource> resource;
        srv->GetResource(&resource);
        ComPtr<ID3D11Texture2D> tex;
        if(FAILED(resource.As(&tex))) return nullptr;
        D3D11_TEXTURE2D_DESC d{};
        tex->GetDesc(&d);
        if(d.Width<320||d.Height<240||std::abs(float(d.Width)/d.Height-aspect)>.05f) return nullptr;
        return srv;
    }
    static bool key(int vk) {return (GetAsyncKeyState(vk)&0x8000)!=0;}
    // A line tapped on the Debug page acts like its keyboard shortcut.
    int tapKey=0,tapFrames=0;
    bool menuStayed=false;
    // The cursor rests on a wrist icon so that the game shows its tooltip.
    // Put it back afterwards.
    UnitInfo tooltip;
    int tipSlot=0;
    ULONGLONG tipSince=0,tipLast=0;
    Pointer tipReturn{};
    bool tipMoved=false,tipWas=false;
    Pointer tipPlace{},tipIcon{};
    int tipKey=0,tipDrops=0,tipHides=0;
    ULONGLONG tipGoneAt=0;
    std::map<int,UnitInfo> tipPlaces;
    float barFade=1;
    bool edge(int vk,bool& old,int alternate=0) {
        if(tapKey && (tapKey==vk || (alternate && tapKey==alternate))) {tapKey=0;return true;}
        bool down=!(queue.held && queue.ctrl) && !(flat.mod.held && (flat.mod.ctrl || flat.mod.alt)) && key(VK_CONTROL)&&key(VK_MENU)&&(key(vk)||(alternate && key(alternate)));
        bool press=down&&!old;
        old=down;
        return press;
    }
    void showQuality() {
        auto size=xr->submitted[0];
        if(!size.width) size=xr->eyes[0].region(cfg.eyePercent).extent;
        auto& source=xr->renderer.frames[0];
        if(source.valid)
            xr->renderer.overlay.show("Game %ux%u   /   Eye %dx%d   %d%%",source.width,source.height,size.width,size.height,cfg.eyePercent);
        else xr->renderer.overlay.show("Eye %d x %d   /   %s detail   /   Ctrl + Space for VR",size.width,size.height,Settings::modes[cfg.detail]);
        link.log("Eye quality %d percent | %d x %d | submissions %d | late %d",cfg.eyePercent,
                 size.width,size.height,submits,lateFrames);
    }
    void adjustView(Command command,bool& changeDepth) {
        auto& display=xr->renderer.overlay;
        if(edge('C',oldCursor)) command=Command::Cursor;
        if(command==Command::Cursor && !xr->wrist.ready) {
            display.show("Touch unavailable    /    Mouse active");
        } else if(angleEdit(command)) {
            configure(cfg.controls,command);
            saveAnglesAt=GetTickCount64()+350;
        } else if(configure(cfg.controls,command)) {
            saveAnglesAt=0;
            hand.stop(mouse);queue.stop(mouse);resetClicks();
            bool saved=cfg.controls.save((link.folder/L"controllers.ini").wstring());
            link.log("Controller layout %d | visuals %d | laser %d | saved %d",cfg.controls.code(),cfg.controls.extras(),cfg.controls.laser.code(),int(saved));
            if(!saved) display.show("Layout changed for this session only");
            else if(command==Command::Magic && cfg.controls.magic && !cfg.controls.touch)
                display.show("Y   /   Gamepad   /   Cursor for Touch");
            else if(command==Command::HeadSelect) display.show("Head select   %s",cfg.controls.dwell?"On   /   Hold for 1s":"Off");
            else if(command==Command::Range && cfg.controls.laser.range==3)
                display.show("Terrain estimate   /   80 m limit");
            else if(command==Command::Cursor) display.show("Cursor   %s",cfg.controls.touch?"Touch":"Mouse");
            else if(command==Command::HeadSmooth || command==Command::AimSmooth)
                display.show("%s smoothing    /    %s",command==Command::HeadSmooth?"Head":"Pointer",
                    Controls::strengths[command==Command::HeadSmooth?cfg.controls.headSmooth:cfg.controls.aimSmooth]);
            else if(command==Command::ResetCards) display.show("HUD sizes and positions reset");
            else if(command==Command::FadeBar) display.show("Unit bar   /   %s",cfg.controls.fadeBar?"Fades when idle":"Solid");
            else if(command==Command::PlayUnit) {unit.noMods=false;display.show(cfg.controls.playUnit?"L grip + Menu   /   Control the unit":"L grip + Menu   /   Unit camera");}
            else if(command==Command::SwordSwing) display.show(cfg.controls.swordArm?"Swing the right hand to strike":"Right trigger strikes");
            else if(command==Command::AutoStart) display.show(cfg.controls.autoStart?"Battles start in VR":"Ctrl + Space starts VR");
            else display.show("Controller layout saved");
        }
        if(saveAnglesAt && (!xr->wrist.open || GetTickCount64()>=saveAnglesAt)) saveAngles();
        if(edge('U',oldLayout)) {
            moveHud=!moveHud;
            display.show("HUD layout   %s",moveHud?"VR":"Original");
            link.log("Native HUD repositioning %d",int(moveHud));
        }
        if(command==Command::Detail && cfg.campaign) display.show("Campaign map   /   The game sets the field of view");
        else if(command==Command::Detail) {
            cfg.setDetail((cfg.detail+1)%4);
            scheduleLens();
            auto& src=xr->renderer.frames[0];
            display.show("%s   /   Game FoV %d deg   /   %.1f px per degree",Settings::modes[cfg.detail],
                         cfg.fov,cfg.centreDensity(float(src.width),float(src.height)));
            link.log("Scene detail %d | calibration %d | requested vertical FoV %d",cfg.detail,cfg.initialFov,cfg.fov);
        }
        bool toggleStream=edge('N',oldStream);
        if(toggleStream && cfg.paired()) {
            resetSample();resetPair();
            cfg.eyeClock=!cfg.eyeClock;
            display.show("Paired   /   %s",cfg.eyeClock?"Battle clock":"Pose clock");
            link.log("Battle eye clock %d",int(cfg.eyeClock));
        } else if(toggleStream) {
            resetSample();
            cfg.poseStream=!cfg.poseStream;
            history={};pipeline.discard(link.seq);confirmed=false;
            display.show("Camera poses    /    %s",cfg.poseStream?"Stream":"One at a time");
            link.log("Pose stream %d",int(cfg.poseStream));
        }
        if(edge('W',oldOverlap)) {
            resetSample();
            cfg.overlap=(cfg.overlap+2)%3;
            const char* modes[]={"Serial","After submit","Early"};
            display.show("XR timing    /    %s",modes[xr->pacing.unavailable?0:cfg.overlap]);
            link.log("Overlap XR wait %d",int(cfg.overlap));
        }
        if(edge('B',oldFast)) {
            resetSample();
            cfg.fastEyes=!cfg.fastEyes;
            display.show("Fast eyes    /    %s",!cfg.clean?"Enable scene filter first":cfg.fastEyes?"On":"Off");
            link.log("Fast eyes %d",int(cfg.fastEyes));
        }
        if(edge('D',oldLag)) {
            resetSample();
            cfg.poseLag=(cfg.poseLag+1)%3;
            display.show("Image alignment    /    %d older camera poses",cfg.poseLag);
            link.log("Image alignment %d",cfg.poseLag);
        }
        if(edge('O',oldLate) && !cfg.paired()) {
            resetSample();cfg.lateView=!cfg.lateView;
            display.show("Draw rotation   /   %s",cfg.lateView?"On":"Off");
            link.log("Draw rotation %d",int(cfg.lateView));
        }
        if(edge('K',oldMatrix) && !cfg.paired()) {
            resetSample();sceneView={};history={};cfg.renderCamera=!cfg.renderCamera;
            display.show("Scene camera   /   %s",cfg.renderCamera?"Auto":"Lua only");
        }
        if(edge('S',oldSync) && cfg.paired()) {
            resetSample();resetPair();
            // Steady edges, then full motion, then alternating.
            cfg.syncEyes=cfg.syncEyes==1?3:cfg.syncEyes?0:1;
            auto& s=xr->renderer.sync;
            s.failed=false;s.bad=0;depthRetry=0;depthRest=2000;
            display.show("Paired   /   %s",cfg.syncEyes==1?"Both eyes, steady edges":cfg.syncEyes?"Both eyes, full motion":"Alternating eyes");
            link.log("Both eyes every frame %d",cfg.syncEyes);
        }
        if(edge('T',oldTiming)) {
            const auto& w=timing.latest;
            if(cfg.paired() && xr->renderer.sync.active) display.show("XR %.0f   Both eyes %.1f/s   5s avg %.1f",w.rate(w.frames),paired.rate,paired.delivery.hz);
            else if(cfg.paired()) display.show("XR %.0f   Pairs %.1f/s   5s avg %.1f",w.rate(w.frames),paired.rate,paired.delivery.hz);
            else if(!w.frames) display.show("Measuring turns    /    Wait five seconds");
            else if(w.sceneSamples) display.show("XR %.1f   Scene %.1f   Lua turns %.1f   %d/%d",
                w.rate(w.frames),w.rate(w.sceneTurns),w.rate(w.turns),w.sceneTurns,w.frames);
            else if(!w.samples) display.show("XR %.0f/s    Lua %.0f/s    No camera data",w.rate(w.frames),w.rate(w.replies));
            else display.show("XR %.1f   Lua %.1f   Turns %.1f   No matrix",w.rate(w.frames),w.rate(w.replies),w.rate(w.turns));
        }
        if(edge('L',oldLive) || command==Command::LiveLook) {
            if(timing.finish(.5)) reportMotion();
            timing={};
            cfg.liveLook=!cfg.liveLook;
            capturePose.valid=false;
            headset={};
            display.show("Live turns    /    %s",cfg.liveLook?"On":"Off");
            link.log("Live turns %d | smoothing %d | submissions %d",int(cfg.liveLook),cfg.controls.headSmooth,submits);
        }
        if(edge('G',oldCompare) || command==Command::Compare) {
            auto& pair=xr->renderer.comparison;
            if(!xr->eyes[0].canCopy) display.show("Eye capture unavailable");
            else if(!pair.pending && !pair.requested) {
                compareAfter=GetTickCount64()+2500;
                display.show(xr->wrist.open?"Press Y to close and save":"Saving comparison in 2.5 seconds");
            }
        }
        if(edge('I',oldFilter) || command==Command::Filter) {
            cfg.clean=!cfg.clean;
            display.show("Scene filter    /    %s",cfg.clean?"On":"Off");
            link.log("Scene filter %d | submissions %d",int(cfg.clean),submits);
        }
        if(edge('P',oldQuality) || command==Command::Quality) {
            resetSample();
            cfg.cycleEye(startQuality);
            verifyEye=true;
        }
        auto bracket=[](int vk,bool& wasDown) {
            bool down=key(vk) && !key(VK_CONTROL) && !key(VK_MENU);
            bool pressed=down && !wasDown;
            wasDown=down;
            return int(pressed);
        };
        int steps=bracket(VK_OEM_4,leftBracket)-bracket(VK_OEM_6,rightBracket);
        bool motion=edge(VK_F5,oldF5);
        if(edge('R',oldRoll) || command==Command::Roll) {
            cycleRoll(cfg);
            display.show("Head roll   %s",rollName(cfg.roll));
            link.log("Head roll %d percent",cfg.roll);
        }
        if(edge('J',oldFresh) || command==Command::Fresh) {
            if(cfg.paired()) {
                cfg.rollingEyes=!cfg.rollingEyes;
                display.show("Paired   /   %s",cfg.rollingEyes?"Rolling refresh":"Complete pairs");
                link.log("Rolling refresh %d",int(cfg.rollingEyes));
            } else {
                cfg.fresh=!cfg.fresh;
                display.show("Steady refresh   %s    /    %d extra frames",cfg.fresh?"On":"Off",supplemental);
                link.log("Steady view refresh %d",int(cfg.fresh));
            }
        }
        int strength=int(edge(VK_OEM_PERIOD,oldPlus) || command==Command::Stronger)
                    -int(edge(VK_OEM_COMMA,oldMinus) || command==Command::Weaker);
        if(strength) {
            cfg.changeDepth(strength);
            changeDepth=cfg.stereo!=1;
            checkDepth=true;
            display.show("Depth   %d / 18   %s",cfg.depthStrength,cfg.overview?"Leave HUD to see":"");
            link.log("DepthStrength=%d",cfg.depthStrength);
        }
        if(edge(VK_F11,oldF11)) {
            cfg.sharp=cfg.sharp?0:(initialSharp?initialSharp:38);
            display.show("Sharpening   %d%%",cfg.sharp);
            link.log("Headset sharpness %d | submissions %d",cfg.sharp,submits);
        }
        int zoom=int(edge(VK_OEM_MINUS,wider,VK_SUBTRACT) || command==Command::Wider)
                -int(edge(VK_OEM_PLUS,closer,VK_ADD) || command==Command::Closer);
        int lift=int(edge(VK_PRIOR,higher))-int(edge(VK_NEXT,lower));
        bool reset=edge('0',defaults,VK_NUMPAD0);
        if(edge('H',oldSides) || reset) {
            cfg.sideFit=reset?initialSide:(cfg.sideFit?0:(initialSide?initialSide:80));
            display.show("Peripheral squeeze   %s",cfg.sideFit?"On":"Off");
            link.log("SideFit=%d | submissions %d",cfg.sideFit,submits);
        }
        if(cfg.campaign) steps=0;
        if(reset || steps) {
            if(reset) cfg.fov=cfg.initialFov;
            else cfg.changeFov(steps);
            display.show("Game field of view   %d degrees",cfg.fov);
            scheduleLens();
            link.log("WH3 camera FoV requested %d deg | submissions %d",cfg.fov,submits);
        }
        if(motion && cfg.shared() && !cfg.overview) {
            history={};cfg.reproject=!cfg.reproject;
            display.show("Motion correction   %s",cfg.reproject?"On":"Off");
            link.log("Motion correction %s | submissions %d",cfg.reproject?"on":"off",submits);
        }
        if(reset||zoom||lift) {
            if(reset) cfg.viewPercent=initialView;
            else cfg.zoom(zoom);
            cfg.hudLift=reset?initialLift:std::clamp(cfg.hudLift+lift,-12,12);
            display.show("View width   %d%%    /    Lift   %d%%",cfg.viewPercent,cfg.hudLift);
            link.log("ViewPercent=%d HudLift=%d | submissions %d",cfg.viewPercent,cfg.hudLift,submits);
        }
    }
    void stop(const char* reason) {
        if(mode==Mode::Partial) {
            if(scrollMode) {
                scroll.stop();
                link.log("Desktop scroll | detected axes %d | wheel messages %u | raw reports %u",
                         scrollAxes,scroll.input.legacy.load(),scroll.input.raw.load());
                scrollMode=false;
            }
            flat.release(flatMouse);tracker.close();link.stop();
            if(screenMode) {
                link.log("Flat screen | %d submissions | detected axes %d",submits,scrollAxes);
                xr.reset();screenMode=false;
            }
            status(reason);
            owner=nullptr;mode=Mode::Idle;slot=-1;
            return;
        }
        groupKeys.stop(mouse);
        hand.stop(mouse);queue.stop(mouse);mouse.cinema(false);mouse.mapKey(false);mouse.menuKey(false);mouse.space(false);
        if(drag.dragging) cfg.controls.save((link.folder/L"controllers.ini").wstring());
        saveAngles();
        if(xr) link.log("Touch moves sent %u | redundant moves skipped %u",mouse.moved,mouse.skipped);
        sampleThread.store(0);
        if(xr) sceneView.late.restore(xr->renderer.immediate.Get());
        link.stop();
        if(xr && timing.finish(.5)) reportMotion();
        lens={};sceneView={};paired={};
        if(xr) link.log("VR frames %d | reused %d | peak head roll %d deg | mode %d | correction %d",
                        submits,held,rollMax,cfg.stereo,int(cfg.reproject));
        if(xr) link.log("Stable source poses %d",capturePose.kept);
        if(xr) link.log("Position holds %d | invalid views %d",xr->positionHolds,xr->invalidViews);
        if(xr) link.log("Steady refreshes %d | intervals over 1.5 XR periods %d | longest %.1f ms",
                        supplemental,lateFrames,longest);
        link.log("%s | captures %d | max previous camera error %.4f m | min direction dot %.5f",
                 reason,captured,maxError,minDot);
        hudCapture.release();
        // Never leave the desktop without its interface. The key goes up
        // again on the next game frame.
        if(followHud.hid && uiShown==0) mouse.cinema(true);
        followHud={};uiShown=-1;
        xr.reset();
        owner=nullptr;mode=Mode::Idle;
    }
    void launch(Runtime* rt, Mode requested,bool useScroll=false) {
        owner=rt;
        banner={};
        history={};oldStream=oldOverlap=oldFast=oldLag=false;
        timing={};capturePose={};oldLive=oldTiming=oldFilter=oldCompare=false;compareAfter=0;
        mouse.moved=mouse.skipped=0;
        mode=requested;
        captured=eye=0;maxError=0;minDot=1;
        haveFrozen=false;depthState=-1;poses=submits=rollMax=0;warmup=0;
        connected=anchored=confirmed=false;pipeline={};
        cfg.read((link.folder/L"settings.ini").wstring());
        cfg.controls.load((link.folder/L"controllers.ini").wstring());
        spells={};abilities={};stats={};radar={};spellTime=0;oldCursor=oldTrigger=oldGrip=false;spellReply=liftDir=0;cfg.terrain=terrainGoal=20;probingGround=false;ground={};aim=Aim::None;onGround=false;stepAside={};asides=0;
        initialView=cfg.viewPercent;initialLift=cfg.hudLift;held=turnDir=0;
        initialSharp=cfg.sharp;initialSide=cfg.sideFit;oldF11=oldSides=false;
        matched={{},0,cfg.fov,cfg.initialFov};
        following=oldInsert=false;followRequest=0;followAsked=0;followHud={};uiShown=-1;unit={};link.drive={};
        groupKeys={};groupMask=groupMade=0;groupsRead=unitsChosen=groupDown=groupHeld=false;
        resetClicks();action={};leftBracket=rightBracket=false;
        tapKey=0;tooltip={};gameMenu=false;tipSlot=0;tipMoved=tipWas=false;tipDrops=tipHides=0;tipPlaces.clear();barFade=1;
        hudMode={};headset={};panels={};barSurface={};armySurface={};drag={};inMap=cfg.tactical=false;mapReturn=0;link.drawn={};flatScene=heightKnown=flipped=mapNoted=false;mapHud={};mapBase=mapFloor=0;cfg.correction={};lateFrames=supplemental=0;longest=0;
        oldRoll=oldPlus=oldMinus=oldFresh=false;
        overlayError=false;checkDepth=true;
        verifyEye=false;startQuality=cfg.eyePercent;oldQuality=false;lastWidth=lastSceneFov=0;
        oldLayout=false;moveHud=true;
        sceneView={};paired={};oldPaired=oldLiveHud=oldSync=false;depthRetry=0;depthRest=2000;battleBase={};usingMatrix=oldMatrix=oldLate=false;lastDisplay=0;
        if(requested==Mode::Partial) {
            bigger=smaller=false;
            scrollMode=useScroll;heartbeat=useScroll?4:3;scrollAxes=0;headEnabled=axisLost=false;retrySteam=0;
            flat={};flatMouse={};flatMouse.hwnd=static_cast<HWND>(rt->get_hwnd());
            flat.config.read((link.folder/L"settings.ini").wstring());
            if(flat.config.slot) slot=flat.config.slot-1;
            nextPad=nextPulse=0;replyPending=flatAsk=false;flatTaps={};flatAction={};
            oldHead=announced=false;
            lastMovement={};
            link.connect();
            status("Partial VR    /    Checking single-player game");
            return;
        }
        scheduleLens();
        lastMovement={};
        link.log("ViewPercent=%d HudLift=%d SideFit=%d TurnSpeed=%d Reproject=%d",
                 initialView,initialLift,cfg.sideFit,cfg.turnSpeed,int(cfg.reproject));
        link.connect();
        pipeline.discard(link.seq);
        link.log("Starting %s | scale %d | FoV %d | delay %d | stereo mode %d",
                 requested==Mode::Probe?"camera test":"OpenXR",cfg.scale,cfg.fov,cfg.delay,cfg.stereo);
    }
    void ask(Pose pose,Basis source,V baseline={},int epoch=0) {
        MotionTiming::Lap lap{timing.current.mailbox};
        // A rebuilt partner needs no shared head position between two draws.
        cfg.freeEyes=xr && cfg.syncEyes && xr->renderer.sync.active;
        // The campaign script has no use for battle cards. It gets the clicks.
        if(xr) link.send(2,pose,cfg,cfg.campaign?mapClick:action,cfg.campaign?stepAside.tell(xr->renderer.pointer):xr->renderer.pointer,
                         probingGround?xr->renderer.frames[0].aspect:0.f,baseline,epoch);
        else link.send(2,pose,cfg,action);
        pipeline.publish(link.seq,{{source,rig.yaw,cfg.fov,cfg.initialFov},link.sent,action.serial});
        if(xr) timing.publish();
        confirmed=false;delay=cfg.paired()?0:cfg.delay;
    }
    bool ready() {
        if(!confirmed) {
            if(!pipeline.waiting()) return false;
            auto r=[&] {
                MotionTiming::Lap lap{timing.current.mailbox};
                return link.receive(pipeline.accepted+1);
            }();
            const auto now=GetTickCount64();
            if(r.status<0) throw std::runtime_error("Camera facing straight down. Tilt toward horizon first");
            if(r.status!=2) {
                if(pipeline.stalled(now)>1200) throw std::runtime_error("Camera stopped responding");
                return false;
            }
            int skipped=r.number-pipeline.accepted-1;
            auto ticket=pipeline.acknowledge(r.number,now);
            if(!ticket) return false;
            matched=ticket->view;
            if(cfg.campaign) {
                flatScene=r.flat;
                if(r.hasHeight) {mapBase=r.height;mapFloor=r.floor;heightKnown=true;}
                if(r.hasHud) mapHud=r.hud;
                if(flipped) {
                    r.base.z=-r.base.z;r.destination.z=-r.destination.z;r.observed.z=-r.observed.z;
                    for(auto* e:{&r.current,&r.prior,&r.older,&r.oldest}) e->pos.z=-e->pos.z;
                }
            }
            if(r.base.dot(r.base)>.99f) battleBase=r.base;
            if(cfg.paired() && xr) {
                paired.targets(r,battleBase,cfg.sign,sceneView.seq+1,cfg.eyeClock);
                eye=r.current.side;
            }
            if(xr) timing.reply(r.observed,r.moved,skipped,link.seq-r.number,r.processed,r.ticks,r.misses,r.extra);
            if(r.terrain>0 && probingGround) terrainGoal=r.terrain;
            panels=r.panels;
            for(int i=0;i<panelCount;++i) {
                panels[i].resizeStrip(cfg.controls.hud[i].scale);
                panels[i].fixed=fixedPanel(i);panels[i].hanging=i>=4;
            }
            tooltip=r.tip;barFade=r.barFade;
            if(gameMenu!=r.menu) link.log("Game menu %s",r.menu?"open":"closed");
            gameMenu=r.menu;
            uiShown=r.ui;
            if(r.groups>=0) {
                groupsRead=r.groupsRead;unitsChosen=r.chosen;
                const int mask=groupsRead?r.groups:groupMade;
                if(mask!=groupMask) link.log("Unit groups | %d | from the game %d",mask,int(groupsRead));
                groupMask=mask;
            }
            barSurface=r.bar;armySurface=r.army;
            spells=r.spells;abilities=r.abilities;stats=r.info;radar=r.radar;spellTime=GetTickCount64();
            if(xr) {
                hearUnit(r.unit);
                // Taken with the mod's own key: follow, as if asked from here.
                if(r.unit.on && !followRequest && !following && !unit.on && !cfg.campaign && action.serial==pipeline.actionDone) {
                    preFollow=rig;action.adopt();followRequest=action.serial;unit.asked=unit.adopted=true;++link.drive.place;
                    link.log("Unit control | taken over from the keyboard");
                }
            }
            if(xr && r.followId && r.followId==followRequest && (action.slot<=-4 || unit.on)) {
                const bool on=r.followState==2;
                if(on!=unit.on || r.followState<0 || (!on && unit.asked)) {
                    link.log("Unit control | action %d | status %d",r.followId,r.followState);
                    const bool instead=r.followState==-3 || r.followState==-4;
                    xr->renderer.overlay.show(on?"Unit control   /   Left stick walks   /   L grip + Menu to leave":
                        r.followState==-3?"Unit control needs Derpy's Third-Person Battles   /   Unit camera":
                        r.followState==-4?"Unit control needs memreader Plus   /   Unit camera":
                        r.followState==-5?"Third-person mod is switched off in this battle":
                        r.followState==-1?"Select a living unit first":"Camera restored");
                    if(on) {
                        unit.on=true;unit.asked=false;unit.helped=GetTickCount64();unit.hits=r.unit.hits;unit.hurts=r.unit.hurts;
                    } else {
                        rig=preFollow;letUnitGo();followRequest=0;
                        // Without the mods the button still gives the unit camera.
                        if(instead) {unit.noMods=unit.instead=true;followAsked=GetTickCount64()+400;}
                    }
                }
                following=on;
            } else if(xr && r.followId && r.followId==followRequest && (action.slot==-3 || following)) {
                bool on=r.followState==1;
                if(on!=following || r.followState<0) {
                    xr->renderer.overlay.show(on?"Unit camera   /   R stick height   /   L grip + Menu to return":
                        r.followState==-1?"Select a living unit first":r.followState==-2?"Unit lost   /   Camera restored":"Camera restored");
                    link.log("Shoulder view | action %d | status %d",r.followId,r.followState);
                }
                if(following && !on && r.followState!=0) rig=preFollow;
                following=on;
                if(!on) followRequest=0;
            }
            if(xr && r.click>spellReply) {
                spellReply=r.click;
                xr->renderer.overlay.show(r.result==1?"Wrist button pressed":r.result==-2?"Action unavailable":
                    r.result==-1?"Selection changed":"Wrist click failed");
                link.log("Wrist acknowledgement %d | result %d",r.click,r.result);
            }
            if(r.error>=0) {maxError=std::max(r.error,maxError);minDot=std::min(r.dot,minDot);}
            if(captured<6 || captured%180==0)
                link.log("seq %d eye %d ack %llu ms | previous position error %.4f m | dot %.5f",
                         r.number,eye,now-ticket->sent,r.error,r.dot);
            confirmed=true;
        }
        if(delay-->0) return false;
        ++captured;confirmed=false;
        return true;
    }
    // Let the game's own hover find the icon. Move only a free cursor, and only
    // after the laser or the gaze has settled on one icon.
    void hoverTip(const Wrist& wrist,bool keyboard,HWND hwnd) {
        if(wrist.tip.x<0 || !wrist.magic) return;
        const auto now=GetTickCount64();
        const int slot=int(wrist.tip.button)+(wrist.abilities?SpellMap::most:0);
        // An icon keeps its place when it becomes unusable, but not its number.
        if(!tipSlot || std::abs(wrist.tip.x-tipIcon.x)+std::abs(wrist.tip.y-tipIcon.y)>.002f) {
            tipIcon=wrist.tip;tipSlot=slot;tipSince=now;
        }
        tipLast=now;
        if(now-tipSince<110 || !keyboard || hand.held || hand.pending() || mouse.busy() || !mouse.focus()) return;
        if(!tipMoved) {
            POINT pt{};RECT area{};
            tipReturn={};
            if(GetClientRect(hwnd,&area) && GetCursorPos(&pt) && ScreenToClient(hwnd,&pt))
                tipReturn=Pointer::client(pt.x,pt.y,area.right,area.bottom,0);
        }
        // Leave a cursor that is already there completely at rest.
        const bool there=tipMoved && std::abs(wrist.tip.x-tipPlace.x)+std::abs(wrist.tip.y-tipPlace.y)<.0008f && cursorNear(hwnd,wrist.tip);
        if(there) return;
        const bool sent=mouse.move(wrist.tip);
        if(sent) {
            tipPlace=wrist.tip;
            tipKey=1+int(wrist.tip.x*4096)+4097*int(wrist.tip.y*4096);
        }
        if(sent && !tipMoved) {
            tipMoved=true;
            link.log("Wrist tooltip | slot %d | cursor %.3f %.3f",slot,wrist.tip.x,wrist.tip.y);
        }
    }
    static bool cursorNear(HWND hwnd,Pointer at) {
        POINT pt{};RECT area{};
        return GetClientRect(hwnd,&area) && GetCursorPos(&pt) && ScreenToClient(hwnd,&pt) &&
               std::abs(pt.x-at.x*area.right)<3 && std::abs(pt.y-at.y*area.bottom)<3;
    }
    // Show the tooltip above the wheel, and take the game's own one out of
    // the view for as long as it can be on screen.
    void showTip(ID3D11Texture2D* image,bool wheel) {
        auto& r=xr->renderer;
        const auto now=GetTickCount64();
        const bool hovering=wheel && tipMoved;
        const auto shownBefore=r.tips.shown>=0;
        r.tips.update(hovering?tipKey:0,tooltip,now,[&](Renderer::TipKeeper::Picture& to,const UnitInfo& at) {return r.copyTip(to,image,at);});
        r.overlay.tip=r.tips.rect();
        if(hovering) {
            tipGoneAt=now;
            auto place=tipPlaces.find(tipKey);
            if(tooltip.valid()) {
                if(tipPlaces.size()>200) tipPlaces.clear();
                r.tipAway=tipPlaces[tipKey]=tooltip;
            } else if(place!=tipPlaces.end()) r.tipAway=place->second;
        } else if(now-tipGoneAt>350) r.tipAway={};
        // Evidence for the log: how often the game itself drops the tooltip.
        if(hovering && tipWas!=tooltip.valid()) {
            tipWas=tooltip.valid();
            if(!tipWas) ++tipDrops;
        }
        if(shownBefore && r.tips.shown<0) ++tipHides;
        if(!hovering && tipDrops && now-tipGoneAt>350) {
            link.log("Wrist tooltip | dropped by the game %d times | gone from the wrist %d times",tipDrops,tipHides);
            tipDrops=tipHides=0;tipWas=false;
        }
    }
    void leaveTip(bool open,bool pointing) {
        // Crossing from one icon to the next should not blink.
        if(tipSlot && open && GetTickCount64()-tipLast<160) return;
        tipSlot=0;
        if(!tipMoved) return;
        tipMoved=false;tooltip={};
        // In Touch mode the laser places the cursor itself again.
        if(!pointing && tipReturn.x>=0 && !hand.held && !mouse.busy() && mouse.focus()) mouse.move(tipReturn);
    }
    void probe() {
        if((pipeline.waiting() || confirmed) && !ready()) return;
        float t=(GetTickCount64()-start)*.001f;
        if(t>=6) {stop("Camera test complete");return;}
        float x=std::sin(t*3.14159265f/3);
        Pose p{{x,0,0},{}};
        p.axes.forward=V{x*.12f,-.4f,1}.unit();
        ask(p,{});
    }
    void frame(ID3D11Texture2D* image,bool recenter,bool overview,bool changeDepth) {
        auto entered=MotionTiming::Clock::now();
        if(!xr->poll()) {
            hand.stop(mouse);queue.stop(mouse);mouse.space(false);resetClicks();
            if(GetTickCount64()-start>15000) throw std::runtime_error("OpenXR session did not become ready");
            return;
        }
        if(!anchored) last=start;
        bool valid=xr->begin(cfg.overlap);
        if(!valid) {
            hand.stop(mouse);queue.stop(mouse);mouse.space(false);resetClicks();
            history={};headset={};capturePose.valid=false;
            if(drag.dragging) cfg.controls.save((link.folder/L"controllers.ini").wstring());
            drag={};
            if(cfg.paired()) resetPair();
            xr->wrist.suspend();
            xr->end(false,cfg);
            if(GetTickCount64()-last>(anchored?900:15000)) throw std::runtime_error("No valid headset pose");
            return;
        }
        const Pose raw=centre(xr->views);
        Pose mid=raw;
        xr->wrist.fighting=unit.on && !gameMenu;
        auto& renderer=xr->renderer;
        if(!anchored) {
            // VDXR can report a placeholder origin for its first few views.
            if(!warmup) warmup=GetTickCount64();
            if(++poses<4 || GetTickCount64()-warmup<180) {
                xr->end(false,cfg);return;
            }
        }
        auto& wrist=xr->wrist;
        if(tapKey && ++tapFrames>3) tapKey=0;
        bool wasOpen=wrist.open,wasMagic=wrist.magic;
        if(GetTickCount64()-spellTime>220) {spells={};abilities={};stats={};radar={};panels={};barSurface={};armySurface={};}
        bool wasMap=wrist.mapVisible;
        int oldSlot=wrist.dwell.slot,oldToken=wrist.dwell.token;
        float previousProgress=wrist.dwell.progress;
        auto command=[&] {
            MotionTiming::Lap lap{timing.current.input};
            return wrist.poll(xr->session,xr->space,xr->state.predictedDisplayTime,mid.pos,
                                xr->focused && !overlayError,cfg.controls,mid.axes.forward,
                                cfg.overview||gameMenu||unit.on?SpellMap{}:spells,cfg.overview||gameMenu||unit.on?Radar{}:radar,
                                cfg.overview||gameMenu||unit.on?SpellMap{}:abilities,stats);
        }();
        // The Space bar must not stay down: it is a key of the mod.
        if(unit.on || unit.asked) wrist.menuHeld=wrist.menuStays=false;
        // No rings over a menu, the full HUD or the unit camera.
        if(cfg.campaign || cfg.overview || gameMenu || followRequest) for(auto& p:wrist.portals) p.fade=0;
        if(command==Command::ToggleVR) {
            xr->end(false,cfg);
            stop("VR off via left grip + stick");
            return;
        }
        if(oldSlot!=wrist.dwell.slot || oldToken!=wrist.dwell.token || previousProgress>wrist.dwell.progress ||
           (previousProgress<.5f && wrist.dwell.progress>=.5f))
            link.log("Head select slot %d | token %d | %.0f%% | previous %d %.0f%%",wrist.dwell.slot,
                     wrist.dwell.token,wrist.dwell.progress*100,oldSlot,previousProgress*100);
        if(wasMap!=wrist.mapVisible) link.log("Two-hand map %d",int(wrist.mapVisible));
        if(wasMagic!=wrist.magic) link.log("Wrist %s %s | slots %d | head select %d",wrist.abilities?"abilities":"magic",wrist.magic?"visible":"hidden",wrist.crop.count,int(cfg.controls.dwell));
        if(wasOpen!=wrist.open || (command!=Command::None && !angleEdit(command)))
            link.log("Wrist menu %s | visible %d | command %d | result %d",wrist.open?"open":"closed",
                int(wrist.visible),int(command),int(wrist.result));
        if(command==Command::DebugItem && wrist.item>=0) {
            tapKey=shortcuts[wrist.item].key;tapFrames=0;
            link.log("Debug page | %s | %s",shortcuts[wrist.item].label,shortcuts[wrist.item].text);
            // The selected unit has to be on screen again before following it.
            if(tapKey==VK_INSERT) wrist.open=wrist.visible=false;
        }
        if(command==Command::BothEyes) {tapKey='S';tapFrames=0;}
        if(command==Command::LivePanels) {tapKey='Y';tapFrames=0;}
        recenter|=command==Command::Centre;
        overview|=command==Command::Overview;
        const int previousFov=cfg.fov;
        renderer.liveImage.Reset();
        if(edge('Y',oldLiveHud)) {
            cfg.liveHud=!cfg.liveHud;
            renderer.overlay.show(cfg.liveHud?"Paired HUD   /   Live 2D":"Paired HUD   /   With battlefield");
        }
        const bool switchPair=edge('Z',oldPaired);
        const bool cycle=command==Command::Stereo;
        adjustView(command,changeDepth);
        changeDepth|=cycle || switchPair;
        if(!anchored||recenter) {
            capturePose.valid=false;
            rig.reset(mid);
            headset={};
            anchored=true;
            if(recenter && (unit.on || unit.asked)) {
                // Keep the unit. Its camera and the way back both start from here.
                ++link.drive.place;
                preFollow.origin=rig.origin;preFollow.basis=rig.basis;
                cfg.overview=false;haveFrozen=false;resetClicks();hudMode={};
                renderer.overlay.show("View centred");
            } else if(recenter) {
                following=false;followRequest=0;
                cfg.overview=false;haveFrozen=false;action.set();resetClicks();hudMode={};
                renderer.overlay.show("View centred");
            } else {
                showQuality();
                if(cfg.controls.touch && xr->wrist.ready) {
                    auto size=xr->eyes[0].region(cfg.eyePercent).extent;
                    renderer.overlay.show("%d x %d    /    Touch   /   Hold L stick for 2.5x",size.width,size.height);
                }
            }
            if(!cfg.shared()) renderer.frames[0].valid=renderer.frames[1].valid=false;
            if(cfg.paired()) resetPair();
            history={};eye=0;pipeline.discard(link.seq);confirmed=false;
            link.log("Tracking centred, headset eye spacing %.1f mm",
                1000*std::sqrt((vec(xr->views[0].pose.position)-vec(xr->views[1].pose.position)).dot(
                              vec(xr->views[0].pose.position)-vec(xr->views[1].pose.position))));
        }
        bool control=key(VK_CONTROL),alt=key(VK_MENU);
        bool pointerKeys=allowPointer(control,alt,key(VK_RMENU),key(VK_LWIN)||key(VK_RWIN));
        bool keyboard=pointerKeys && !control && !alt && !wrist.xDown;
        mouse.hwnd=static_cast<HWND>(owner->get_hwnd());
        bool insert=key(VK_INSERT) || tapKey==VK_INSERT;
        // Left grip + Menu. Keep trying briefly while the HUD or a click finishes.
        if(wrist.followTap) {followAsked=GetTickCount64();link.log("Left grip + Menu | unit camera");}
        const bool asked=followAsked && followAsked<=GetTickCount64() && GetTickCount64()-followAsked<500;
        if(tapKey==VK_INSERT) tapKey=0;
        if(cfg.campaign && ((insert && !oldInsert) || asked)) {
            renderer.overlay.show("Unit camera   /   In battles only");followAsked=0;
        } else if(((insert && !oldInsert) || asked) && xr->focused && keyboard && !cfg.overview && !cfg.tactical &&
           !wrist.open && !recenter && !mouse.busy() && !hand.held && !hand.pending() &&
           (!followRequest || following) && action.serial==pipeline.actionDone) {
            const bool wants=!insert && cfg.controls.playUnit && !following && !unit.instead && !unit.noMods;
            if(following) rig=preFollow;
            else preFollow=rig;
            if(unit.on || wants) {
                action.control();
                unit.leaving=unit.on;unit.asked=!unit.on;
                ++link.drive.place;
            } else action.shoulder();
            unit.instead=false;
            followRequest=action.serial;followAsked=0;
            rig.wheelPending=0;resetClicks();
        }
        oldInsert=insert;
        // Use life-size head translation and eye spacing close to a unit.
        // The exit packet must already be back at the player's map scale.
        auto cameraScale=[&] {return unit.on || unit.asked?(unit.leaving?cfg.scale:1):followRequest && (!following || pipeline.actionDone==followRequest)?1:cfg.scale;};
        // The game's exit menu. The Menu button closes it again.
        if(command==Command::GameMenu) wrist.open=wrist.visible=false;
        const bool leaveMenu=wrist.menuTap && gameMenu;
        if((leaveMenu || command==Command::GameMenu) && xr->focused && pointerKeys && !control && !alt && !hand.held && !hand.pending())
            link.log("Game menu | Esc sent %d",int(mouse.menuKey(true)));
        // The Menu button is WH3's Space bar for as long as it is held.
        if(leaveMenu) wrist.menuHeld=false;
        const bool space=wrist.menuHeld && xr->focused && !gameMenu && !cfg.overview && (keyboard || mouse.spaceDown);
        if(space!=mouse.spaceDown && mouse.space(space)) link.log("Menu button | Space %d",int(space));
        if(!cfg.campaign && wrist.menuStays && !menuStayed && mouse.spaceDown) renderer.overlay.show("Ranges shown   /   Menu button to hide");
        menuStayed=wrist.menuStays && wrist.menuHeld;
        if(mouse.focus() && !mouse.kDown && !gameMenu && followHud.wants(following && !unit.on,uiShown,GetTickCount64()) && keyboard) {
            const bool sent=mouse.cinema(true);
            if(sent) followHud.pressed(following,GetTickCount64());
            link.log("Unit camera %s | K sent %d | try %d",following?"hides the HUD":"restores the HUD",int(sent),followHud.tries);
        }
        if((!followRequest || (following && !unit.on && wrist.cinemaTap)) && (wrist.mapTap || wrist.cinemaTap) && xr->focused && keyboard && !wrist.open && !overlayError &&
           !wrist.select && !wrist.order && !hand.held && !hand.pending() && !mouse.busy() &&
           !key(VK_SHIFT) && wrist.leftPull<.15f && wrist.tracked[1]) {
            if(wrist.mapTap) {
                // On the campaign map the script notices the game's own map.
                if(cfg.campaign) {
                    link.log("Left grip + right stick | Tab map %d",int(mouse.mapKey(true)));
                    resetClicks();wrist.resetSticks();
                } else if(mouse.mapKey(true)) {
                    inMap=!inMap;
                    mapReturn=inMap?0:GetTickCount64()+350;
                    renderer.overlay.show(inMap?"Tactical map    /    L grip + R stick to return":"Returning to battle");
                    link.log("Left grip + right stick | Tab map %d",int(inMap));
                    resetClicks();wrist.resetSticks();
                }
            } else {
                followHud.user=following;
                link.log("Left grip + Y | K sent %d",int(mouse.cinema(true)));
            }
        }
        bool wasTactical=cfg.tactical;
        cfg.tactical=inMap || flatScene || GetTickCount64()<mapReturn;
        if(wasTactical!=cfg.tactical) {
            rig.wheelPending=0;
            wrist.resetSticks();wrist.travel=wrist.rotateStick={};
            pipeline.discard(link.seq);confirmed=false;panels={};barSurface={};armySurface={};resetClicks();
        }
        const bool show=hudMode.update(overview,key(VK_XBUTTON1),key(VK_XBUTTON2),cfg.overviewButton,
                                       xr->focused,wrist.hudHold && !wrist.open) || cfg.tactical;
        if(show!=cfg.overview) {
            resetClicks();
            cfg.overview=show;
            if(cfg.overview && !haveFrozen) frozen=mid;
            haveFrozen=cfg.overview;
            history={};eye=0;pipeline.discard(link.seq);confirmed=false;
            if(cfg.stereo==3) resetPair();
            renderer.frames[1].valid=false;
            link.log("Full game overview %s | %s",cfg.overview?"on":"off",
                     command==Command::Overview?"wrist":overview?"F10":cfg.tactical?"Tab":wrist.hudHold?"R stick":"hold");
        }
        bool timeout=cfg.paired() && cfg.pairFallback && !changeDepth && paired.expired(GetTickCount64());
        if(cfg.campaign && cfg.paired()) {
            sceneView.searching=true;
            if(paired.mirrored>=12) {
                flipped=!flipped;cfg.sign=flipped?-1:1;battleBase.z=-battleBase.z;
                link.log("Campaign map | mirrored axis %d",int(flipped));
                resetPair();
            } else if(!paired.pairs && paired.started && GetTickCount64()-paired.started>6000 && !changeDepth) {
                // One camera with depth needs no matching at all.
                logCampaign();timeout=true;
            } else if(paired.pairs>=90 && !mapNoted) {mapNoted=true;logCampaign();}
        }
        if(changeDepth || timeout) {
            if(paired.issued) logPairs();
            cfg.stereo=timeout?1:switchPair?(cfg.stereo==3?1:3):
                       cycle?(cfg.stereo==1?3:cfg.stereo==3?0:1):cfg.stereo==1?0:1;
            resetPair();depthState=-1;renderer.depthValid=false;
            checkDepth=cfg.stereo==1;
            if(timeout) renderer.overlay.show("Unmatched eye views   /   Returned to depth");
            else if(checkDepth) renderer.overlay.show("Depth stereo   On    /    %d",cfg.depthStrength);
            else if(cfg.stereo==3) renderer.overlay.show("Paired cameras   /   Experimental");
            else renderer.overlay.show("Stereo   Off");
            link.log("Live stereo mode %d | paired timeout %d",cfg.stereo,int(timeout));
        }
        if(cfg.paired() && previousFov!=cfg.fov) resetPair();
        auto now=std::chrono::steady_clock::now();
        if(submits && lastMovement.time_since_epoch().count()) {
            float interval=std::chrono::duration<float>(now-lastMovement).count();
            longest=std::max(longest,interval*1000);
            if(xr->state.predictedDisplayPeriod>0 && interval>1.5e-9*xr->state.predictedDisplayPeriod) ++lateFrames;
        }
        float dt=lastMovement.time_since_epoch().count()==0 ? 0.f :
                 std::min(.05f,std::chrono::duration<float>(now-lastMovement).count());
        // Integrate stick turns on the display timeline. CPU submit jitter
        // must not advance Q/E by alternating short and long increments.
        XrTime displayTime=xr->state.predictedDisplayTime;
        float turnDt=lastDisplay && displayTime>lastDisplay?
            std::min(.05f,float(displayTime-lastDisplay)*1.e-9f):dt;
        lastDisplay=displayTime;
        float step=dt*cfg.speed;
        lastMovement=now;
        last=GetTickCount64();
        mid=headMotion(headset,cfg,xr->views,xr->state.predictedDisplayTime,xr->focused);
        if(cfg.campaign && !cfg.overview) {
            mid.axes=campaignLook(mid.axes,heightKnown?mapHeight(mid):12.f);
            // The camera flies faster from higher up, like the game's own.
            if(heightKnown) step=dt*std::clamp(mapHeight(mid)*1.1f,5.f,95.f);
        }
        int16_t wheel=0;
        uint32_t mx=0,my=0;
        owner->get_mouse_cursor_position(&mx,&my,&wheel);
        POINT pt{};RECT area{};
        auto hwnd=static_cast<HWND>(owner->get_hwnd());
        probingGround=false;
        // Smooth inverse depth (screen parallax) and hold during drags.
        if(!hand.held && !wrist.select && !wrist.order) {
            float alpha=1-std::exp(-dt*13.f);
            cfg.terrain=1/((1-alpha)/cfg.terrain+alpha/terrainGoal);
        }
        renderer.noHud=!cfg.campaign && !gameMenu && (unit.on || uiShown==0);
        auto syncHud=[&] {
            if(renderer.noHud) {renderer.currentHud={};return;}
            if(cfg.campaign) {
                renderer.currentHud=mapHud;renderer.barFade=1;panels={};
                if(moveHud) panels=renderer.currentHud.arrange(cfg.controls.hud);
                for(int i=0;i<panelCount;++i) {
                    // The whole interface is smaller here. Keep strips easy to hit.
                    panels[i].resizeStrip(125);panels[i].hanging=i>=4;panels[i].fixed=false;
                }
                return;
            }
            if(gameMenu) {
                // Lay the whole menu flat and leave out the moved panels.
                renderer.currentHud={};renderer.currentHud.boxes[7]={0,0,1,1};
                return;
            }
            renderer.currentHud.set(panels);
            if((cfg.paired() && cfg.liveHud) || cfg.stereo==1)
                renderer.currentHud.cardSurface(barSurface,cfg.controls.hud[0].scale);
            // The whole minimap group with its frame and buttons moves together.
            renderer.currentHud.boxes[4]=panels[5].valid()?panels[5]:CardRect{radar.x,radar.y,radar.dx,radar.dy};
            renderer.barFade=barFade;
            renderer.currentHud.boxes[5]=armySurface;
        };
        syncHud();
        Hand::Mode pointerMode=Hand::Inactive;
        Pointer target,onFlat;
        if((!followRequest || (unit.on && gameMenu)) && xr->focused && !wrist.open && cfg.controls.touch && pointerKeys && command==Command::None &&
           !overlayError && !recenter && !overview && !changeDepth && pipeline.stalled(GetTickCount64())<250) {
            if(wrist.magic && !cfg.overview) {
                if(keyboard && wrist.cast && wrist.crop.token && wrist.cast<=wrist.crop.count && !mouse.busy() && mouse.focus()) {
                    action.spell(wrist.cast+(wrist.abilities?SpellMap::most:0),wrist.crop.token);
                    link.log("Wrist request %d | slot %d | %s",action.serial,action.slot,wrist.select||wrist.leftDown?"press":"dwell");
                    // Overcast and the page arrows leave the wheel up for a spell.
                    if(!wrist.crop.changesWheel(wrist.cast)) {
                        wrist.magic=wrist.visible=false;wrist.awayRequired=true;wrist.glance=0;wrist.dwell={};
                    }
                    resetClicks();
                }
                hoverTip(wrist,keyboard,hwnd);
            } else if(wrist.aimValid && !wrist.mapVisible && !wasMap && !wasMagic && !wasOpen && mouse.focus()) {
                pointerMode=Hand::Battle;
            }
        }
        if(!wrist.magic || wrist.tip.x<0) leaveTip(wrist.magic,pointerMode==Hand::Battle);
        const bool touch=cfg.controls.touch && xr->wrist.ready;
        const bool edit=(!cfg.campaign || renderer.hudMoved) && !followRequest && moveHud && !cfg.tactical && !gameMenu && !wrist.visible && !wrist.open && xr->focused &&
                        !recenter && pipeline.stalled(GetTickCount64())<250;
        renderer.tools=edit?panels:HudRects{};
        // Leave one compact lock when editing is closed. If the cards are
        // hidden, show it on the first other visible panel.
        if(cfg.controls.locked) {
            // On a bare campaign map there is nothing to move, so no lock either.
            bool lockShown=cfg.campaign && !mapHud.somethingOpen();
            for(auto& panel:renderer.tools) {
                if(lockShown) panel={};
                else if(panel.valid()) lockShown=true;
            }
        }
        // Resolve newly visible editor handles in the same plane as the HUD.
        onGround=false;aim=Aim::None;scenery={};
        if(pointerMode==Hand::Battle) {
            if(cfg.campaign && !cfg.overview) target=pointAtMap(mid,onFlat);
            else target=pointAt(renderer.frames[0],xr->views,cfg,rig.yaw,wrist.rayStart,wrist.ray,&renderer,&onFlat);
        }
        if(cfg.campaign) {
            const bool was=stepAside.on;
            stepAside.update(aim,scenery,onFlat,renderer.currentHud,renderer.paint.map,hand.held!=0,GetTickCount64());
            if(was!=stepAside.on && stepAside.on && ++asides<=20)
                link.log("Panel in the way | place %.3f %.3f",stepAside.at.x,stepAside.at.y);
        }
        // The game scrolls the map while the cursor rests on the very edge.
        if(cfg.campaign && target.x>=0) {
            target.x=std::clamp(target.x,.003f,.997f);target.y=std::clamp(target.y,.005f,.995f);
        }
        Pointer editPoint=cfg.campaign && pointerMode==Hand::Battle?onFlat:target;
        bool press=wrist.select,saveBar=false;
        bool allowed=edit && keyboard && !key(VK_SHIFT) && !hand.held && !hand.pending() &&
                     !wrist.order && wrist.leftPull<.15f && !queue.requested;
        if(touch) allowed=allowed && pointerMode==Hand::Battle && !mouse.busy();
        else {
            press=key(VK_LBUTTON) || owner->is_mouse_button_pressed(0);
            editPoint={};
            if(GetClientRect(hwnd,&area) && GetCursorPos(&pt) && ScreenToClient(hwnd,&pt))
                editPoint=Pointer::client(pt.x,pt.y,area.right,area.bottom,0);
            allowed=allowed && !key(VK_RBUTTON);
            // Only capture mouse input over the editor or through its own drag.
            // Do not interrupt an ordinary selection crossing the strip.
            if(allowed && (drag.consumed || ((!press || !drag.down) &&
               CardDrag::pick(renderer.tools,editPoint,cfg.controls.locked)>=0)))
                owner->block_input_next_frame();
        }
        bool capturedBar=drag.update(cfg.controls,renderer.tools,editPoint,press,allowed,saveBar);
        renderer.movingPanel=drag.dragging?drag.panel:-1;
        // Unit group numbers above the cards. Click to select a group, or
        // hold X and click to make one from the selected units.
        renderer.groups={};
        if(!cfg.campaign && !followRequest && !cfg.tactical && !gameMenu && !wrist.visible && !wrist.open && xr->focused && !recenter &&
           panels[0].valid() && pipeline.stalled(GetTickCount64())<250)
            renderer.groups.place(panels[0],renderer.tools[0].valid(),cfg.controls.locked);
        {
            const bool make=wrist.xDown || control;
            const bool free=allowPointer(control,alt,key(VK_RMENU),key(VK_LWIN)||key(VK_RWIN)) && !alt && mouse.focus() &&
                            !hand.held && !hand.pending() && !drag.consumed && !wrist.order && (!touch || pointerMode==Hand::Battle);
            const int aimed=free || groupHeld?renderer.groups.hit(editPoint):0;
            if(aimed && !touch) owner->block_input_next_frame();
            if(press && !groupDown && aimed && free) {
                groupHeld=true;
                if(groupKeys.press(aimed,make)) {
                    // Until the game shows its own group numbers, remember.
                    if(make && unitsChosen) groupMade|=1<<(aimed-1);
                    renderer.overlay.show(!make?"Unit group %d":unitsChosen?"Unit group %d   /   Assigned":"Select units first   /   Then X + %d",aimed);
                    link.log("Unit group %d | %s | units selected %d",aimed,make?"assign":"select",int(unitsChosen));
                }
            }
            groupDown=press;
            if(!press) groupHeld=false;
            groupKeys.drive(mouse,GetTickCount64());
            renderer.groupHot=aimed;renderer.groupAssign=wrist.xDown;renderer.groupMask=groupMask;
            capturedBar|=groupHeld;
        }
        if(saveBar) {
            bool saved=cfg.controls.save((link.folder/L"controllers.ini").wstring());
            const auto& pos=cfg.controls.hud[drag.panel];
            const char* name=cfg.campaign?mapPanelNames[drag.panel]:panelNames[drag.panel];
            if(!saved) renderer.overlay.show("HUD changes for this session only");
            else if(drag.tool==2 && (cfg.campaign || fixedPanel(drag.panel))) renderer.overlay.show("%s    /    Moved    /    Saved",name);
            else if(drag.tool==1) renderer.overlay.show(cfg.controls.locked?"HUD locked":"HUD unlocked    /    Drag or resize");
            else renderer.overlay.show("%s    /    %d%%    /    Saved",name,pos.scale);
            link.log("HUD edit %s | offset %d %d | size %d | locked %d | saved %d",name,
                     pos.x,pos.y,pos.scale,int(cfg.controls.locked),int(saved));
        }
        probingGround=pointerMode==Hand::Battle && target.x>=0 && !cfg.overview && cfg.controls.laser.range==3 && !cfg.campaign;
        if(!probingGround) terrainGoal=20;
        bool wasFailed=hand.failed;
        int before=hand.held;
        int previousRing=queue.indicator();
        bool canQueue=!followRequest && !wasMagic && !wrist.cast && xr->focused && pointerKeys && !overlayError && !wrist.visible && !wrist.open &&
                      wrist.tracked[0] && (!cfg.controls.touch || (wrist.tracked[1] && wrist.aimValid)) &&
                      !recenter && command==Command::None && pipeline.stalled(GetTickCount64())<250;
        // A physical Alt key must never disable Touch or inject Shift.
        if(alt && !queue.alt && (wrist.leftGrip<=.55f || wrist.xDown)) canQueue=false;
        if(control && !queue.ctrl && !wrist.xDown && !groupKeys.ownCtrl) canQueue=false;
        if(!canQueue && queue.requested) hand.stop(mouse);
        queue.drive(mouse,canQueue,wrist.leftPull,hand.held!=0 || hand.pending(),wrist.leftGrip,wrist.xDown);
        hand.drive(mouse,pointerMode,target,wrist.select && !capturedBar,wrist.order && !capturedBar,&queue,wrist.xDown?1.f:wrist.leftPull);
        if(queue.indicator()!=previousRing) link.log("Order modifier | Shift %d | Alt %d | Ctrl %d | pull %.2f grip %.2f",
            int(queue.indicator()==1),int(queue.indicator()==2),int(queue.indicator()==3),wrist.leftPull,wrist.leftGrip);
        if((wrist.select&&!oldTrigger) || (wrist.order&&!oldGrip))
            link.log("Touch press trigger %.2f grip %.2f A %d B %d | left trigger %.2f ring %d | focus %d | mode %d | aim %d | target %.3f %.3f | armed %d | button %d | %s",
                     wrist.rightPull,wrist.rightHold,int(wrist.aDown),int(wrist.bDown),wrist.leftPull,queue.indicator(),int(mouse.focus()),int(pointerMode),int(wrist.aimValid),
                     target.x,target.y,int(hand.armed),hand.held,mouse.issue);
        if(cfg.campaign && ((wrist.select&&!oldTrigger) || (wrist.order&&!oldGrip))) logAim();
        if(cfg.campaign) noteClick(before,hand.held,target,aim,GetTickCount64());
        oldTrigger=wrist.select;oldGrip=wrist.order;
        if(hand.failed && !wasFailed) {
            link.log("Controller mouse event unavailable | %s",mouse.issue);
            renderer.overlay.show("Mouse unavailable   /   Y > Gamepad > Cursor");
        }
        if(before!=hand.held) link.log("Touch button %d | pointer mode %d | Shift %d | Alt %d | Ctrl %d",hand.held,int(pointerMode),int(queue.indicator()==1),int(queue.indicator()==2),int(mouse.controlled()));
        bool directTouch=pointerMode==Hand::Battle && hand.moved && !hand.failed && target.x>=0;
        if(directTouch) area=mouse.area;
        if(hwnd && (directTouch || GetClientRect(hwnd,&area))) {
            if(directTouch) {
                renderer.pointer=target;renderer.pointer.button=float(hand.held);
                mx=uint32_t(target.x*area.right);my=uint32_t(target.y*area.bottom);
            } else if(pointerMode==Hand::Battle && target.x<0 && !mouse.busy()) renderer.pointer={};
            else {
                if(GetCursorPos(&pt)&&ScreenToClient(hwnd,&pt)) {mx=pt.x;my=pt.y;}
                renderer.pointer=Pointer::client(int(mx),int(my),area.right,area.bottom,
                    key(VK_RBUTTON)?2:(key(VK_LBUTTON)?1:0));
            }
            if(followRequest && !(unit.on && gameMenu)) renderer.pointer={};
            if(cfg.campaign || followRequest || !xr->focused || !keyboard || key(VK_SHIFT) || renderer.pointer.x<0 || recenter ||
               wrist.visible || wrist.open || wasMagic || wasMap || capturedBar || cfg.tactical ||
               queue.requested || wrist.order || hand.failed || hand.pending() || before==2 || hand.held==2 ||
               (directTouch && (wrist.rightPull<0 || wrist.leftPull>.34f || wrist.cinemaTap || wrist.mapTap))) {
                resetClicks();
            } else if(directTouch) {
                // Never feed the synthetic mouse press back into the Windows recognizer.
                if(before || hand.held) clicks={};
                auto tap=taps.update(before,hand.held,target,GetTickCount64());
                if(tap!=TouchTaps::None) {
                    action.tap(taps.anchor,tap);
                    link.log("Touch tap %d | action %d | %.4f %.4f",int(tap),action.serial,action.x,action.y);
                }
            } else {
                taps={};
                if(before || hand.held || wrist.select) clicks={};
                else if(clicks.press(owner->is_mouse_button_pressed(0),key(VK_LBUTTON),GetTickCount64(),
                                     int(mx),int(my),int(GetDoubleClickTime()),
                                     GetSystemMetrics(SM_CXDOUBLECLK)/2,GetSystemMetrics(SM_CYDOUBLECLK)/2)) {
                    action.set(renderer.pointer.x,renderer.pointer.y);
                    link.log("Checking double-click against battle cards | action %d",action.serial);
                }
            }
        } else {renderer.pointer={};resetClicks();}
        auto roll=int(std::abs(rollAngle(head(xr->views[0].pose.orientation)))*57.29578f+.5f);
        rollMax=std::max(rollMax,roll);
        driveUnit(wrist,mid,xr->focused && !wrist.open && !gameMenu && !overlayError && !cfg.overview,xr->state.predictedDisplayTime);
        if(unit.on) {
            // Up and down on the right stick is the distance to the man, and
            // with X held it chooses an ability. The rest of it turns.
            wrist.travel={};wrist.rotateStick.y=0;
            if(wrist.xDown || std::abs(wrist.stickPos[1].y)>std::abs(wrist.stickPos[1].x)*1.2f) wrist.rotateStick.x=0;
        }
        if(!cfg.tactical && xr->focused && !key(VK_MENU) && !key(VK_CONTROL)) {
            const auto& pivot=cfg.overview?frozen:mid;
            float rotation=std::clamp(float(key('E')-key('Q'))+wrist.rotateStick.x,-1.f,1.f);
            int turn=int(rotation>0)-int(rotation<0);
            if(turn) rig.turn(rotation*cfg.turnSpeed*turnDt*.01745329252f,pivot.pos,cameraScale());
            if(turn!=turnDir) {
                turnDir=turn;
                link.log("Seated turn %d | heading %.1f deg",turn,rig.yaw*57.29578f);
            }
            V f=rig.local(pivot.axes.forward);f.y=0;f=f.unit();
            V r={f.z,0,-f.x};
            auto axis=[](int keys,float stick){return std::clamp(keys+stick,-1.f,1.f);};
            float lift=axis(key(VK_PRIOR)-key(VK_NEXT),wrist.rotateStick.y);
            int direction=(lift>0)-(lift<0);
            if(liftDir!=direction) {
                liftDir=direction;
                link.log("Camera lift %d | modifier %d | armed %d %d | offset %.2f",liftDir,
                         int(wrist.modifier),int(wrist.stickReady[0]),int(wrist.stickReady[1]),rig.offset.y);
            }
            V planar=r*axis(key('D')-key('A'),wrist.travel.x)+f*axis(key('W')-key('S'),wrist.travel.y);
            if(followRequest && !unit.on && !unit.asked && lift) {
                // Raise or lower the shoulder camera while it stays locked
                // to the unit. The script keeps it above the ground.
                float height=rig.offset.y-preFollow.offset.y+lift*std::abs(lift)*dt*3.2f;
                rig.offset.y=preFollow.offset.y+std::clamp(height,-1.f,30.f);
            }
            if(!followRequest) {
                rig.offset=rig.offset+(planar*wrist.travelSpeed()+V{0,lift,0})*step;
                rig.scroll(wheel,cfg.campaign?(cfg.wheel<0?-1:1):cfg.wheel,dt,lift);
            }
            if(cfg.campaign && heightKnown) {
                // Never sink below the lowest height that the game allows
                // here, nor climb into the parchment map.
                const float h=mapBase+rig.command(mid,cfg.scale).pos.y,low=mapFloor+.1f,high=120;
                if(h<low) {rig.offset.y+=low-h;rig.wheelPending=0;}
                else if(h>high) {rig.offset.y-=h-high;rig.wheelPending=0;}
            }
            if(wheel) link.log("Wheel %d | target height offset %.2f m",wheel,rig.offset.y+rig.wheelPending);
        }
        if(cfg.paired() && sceneView.width) {
            D3D11_TEXTURE2D_DESC size{};image->GetDesc(&size);
            if(size.Width!=sceneView.width || size.Height!=sceneView.height) {
                resetPair();renderer.frames[0].valid=false;
            }
        }
        bool ack=ready();
        if(ack) autoTries=0;
        // The reply can carry new rectangles for the frame being captured.
        if(cfg.paired()) syncHud();
        auto& source=renderer.frames[0];
        renderer.viewYaw=rig.yaw;
        if(recenter) source.yaw=rig.yaw;
        if(checkDepth || cfg.overview || cfg.stereo!=1) renderer.reading=false;
        float low,high;
        if(renderer.range(low,high)) {
            link.log("Depth proximity %.5f to %.5f | strength %d | gain %d",low,high,cfg.depthStrength,cfg.depthGain);
            if(high-low<.01f && submits>3)
                renderer.overlay.show("Depth %d    /    Almost flat map",cfg.depthStrength);
        }
        const bool align=cfg.shared() && cfg.reproject && !cfg.overview && !cfg.tactical;
        if(!align) history={};
        // Without a reply, use the outstanding heading to decide whether
        // steady-frame refresh is safe. Never tag a turn with an unsampled pose.
        auto stamp=(!ack && !confirmed && pipeline.waiting()) ?
            pipeline.tickets[pipeline.latest%PosePipeline::capacity].view : matched;
        if(align && ack) stamp=history.match(stamp,cfg.poseLag);
        // Don't replace a matched image mid-turn with a frame of unknown direction.
        Settings capture=cfg;
        if(align && (cfg.poseLag || (!ack && pipeline.latest-pipeline.accepted>1))) capture.fresh=false;
        bool matrix=false;
        if(monitorScene() && sceneView.active && source.valid && matched.fov==cfg.fov && !recenter) {
            // Acknowledge and image delivery are independent. Compare the
            // matrix to the last known command in absolute battlefield axes.
            auto axes=yawBasis(matched.axes,matched.yaw-rig.yaw);
            V expected=battlefield(battleBase,rig.local(axes.forward),cfg.sign);
            matrix=sceneView.finish(renderer.immediate.Get(),renderer.device.Get(),expected,cfg.fov);
            if(sceneView.seq%360==60) {
                auto& v=sceneView;
                auto a=v.candidates[0],b=v.candidates[1],c=v.candidates[2],d=v.candidates[3],r=v.reference;
                link.log("Scene probe | bytes %u tries %d mapped %d | expected %.3f %.3f %.3f | 10 %.3f %.3f %.3f | -10 %.3f %.3f %.3f | 14 %.3f %.3f %.3f | -14 %.3f %.3f %.3f",
                    v.bytes,v.tries,v.mapped,r.x,r.y,r.z,a.x,a.y,a.z,b.x,b.y,b.z,c.x,c.y,c.z,d.x,d.y,d.z);
            }
            if(matrix) {
                stamp=matched;
                renderer.expected=expected;renderer.sceneBase=battleBase;renderer.sceneRig=rig;
                renderer.sceneMatrix=sceneView.snapshot;
            }
        } else sceneView.measured={};
        renderer.sceneLayout=matrix?sceneView.layout:0;
        cfg.activeBlend=matrix && cfg.poseStream && action.serial==pipeline.actionDone?cfg.turnBlendMs:0;
        if(matrix!=usingMatrix) {
            usingMatrix=matrix;
            link.log("Scene matrix %d | layout %d | blend %d ms",int(matrix),sceneView.layout,cfg.activeBlend);
        }
        if(cfg.paired()) {
            renderer.depthValid=false;
            // Hold one common preview while the first pair is in flight.
            if(!source.valid) {
                renderer.capture(0,image,mid.axes);
                source.yaw=rig.yaw;
            }
            if(sceneView.active) {
                sceneView.finish(renderer.immediate.Get(),renderer.device.Get(),battleBase,cfg.fov,true);
                const int beforePairs=paired.pairs;
                {
                    MotionTiming::Lap lap{timing.current.images};
                    auto* depth=cfg.syncEyes && !renderer.sync.failed?depthView(owner,source.aspect):nullptr;
                    if(!paired.update(renderer,sceneView,image,cfg,battleBase,last,depth)) ++held;
                    if(cfg.campaign && paired.spot.rig) link.drawn=paired.spot;
                }
                // Poor results in a row mean that this depth buffer does not
                // match the scene. A close camera or a menu can cause the same
                // for a moment, so rest briefly and try again by itself.
                const bool judged=renderer.readCheck();
                if(judged && !renderer.sync.bad) depthRest=2000;
                if(judged && renderer.sync.bad>=4) {
                    renderer.sync.failed=true;renderer.sync.active=false;renderer.sync.bad=0;
                    depthRetry=last+depthRest;
                    if(depthRest>=8000) renderer.overlay.show("Paired   /   Depth mismatch, alternating eyes");
                    link.log("Both eyes resting %llu ms | rebuilt error %.4f | no parallax %.4f",depthRest,
                             renderer.sync.rebuiltError,renderer.sync.flatError);
                    depthRest=std::min<ULONGLONG>(16000,depthRest*2);
                } else if(renderer.sync.failed && depthRetry && last>=depthRetry) {
                    renderer.sync.failed=false;depthRetry=0;
                    link.log("Both eyes resumed");
                }
                if(paired.pairs>beforePairs && (paired.pairs==1 || paired.recovering)) {
                    if(renderer.sync.active) renderer.overlay.show("Paired cameras   /   Both eyes every frame");
                    else renderer.overlay.show(paired.recovering?"Paired cameras   /   Sync restored":"Paired cameras   /   %.3f m apart",paired.spacing);
                    paired.recovering=false;
                    logPairs();
                }
            }
            // Show a live shared view on sync loss while the pair ring
            // keeps collecting. No preview contributes to stereo delivery.
            if(paired.started && last-(paired.completed?paired.completed:paired.started)>180) {
                if(paired.rolling) {paired.staged=0;paired.rolling=false;}
                renderer.capture(0,image,mid.axes);
                source.yaw=rig.yaw;
                renderer.frames[1].valid=false;
                renderer.sync.active=false;
                ++paired.preview;
            }
            if(!paired.recovering && paired.expired(last)) {
                paired.resync(link.seq+1,last);
                renderer.overlay.show("Paired   /   Resyncing    Ctrl + Alt + Z for depth");
                logPairs();
            } else if(paired.recovering && last-paired.retry>650) {
                paired.resync(link.seq+1,last);
            }
        } else if(renderer.updateSource(eye,image,ack||matrix,stamp.axes,mid.axes,capture,stamp.fov,stamp.yaw,stamp.base)) {
            if(!ack && cfg.reproject && !cfg.overview) ++supplemental;
            if(cfg.stereo==1 && !cfg.overview) {
                renderer.snapshotDepth(depthView(owner,source.aspect),cfg);
                if(checkDepth) {
                    checkDepth=false;
                    if(renderer.depthValid) renderer.requestRange();
                    else if(submits>3) renderer.overlay.show("Depth %d    /    No depth map",cfg.depthStrength);
                }
            }
            if(!cfg.shared()) eye=1-eye;
        } else if(source.valid) ++held;
        if(source.valid) {
            cfg.hudInset=moveHud?sideInset(xr->views,source.aspect,cfg):-.001f;
        }
        // A reset discards both the old pose and any deferred write of it.
        if(!confirmed && (!pipeline.waiting() || !link.pending) && pipeline.canSend(cfg)) {
            if(cfg.paired()) {
                auto& q=paired.next(rig,mid,xr->views,cfg,sceneView.seq,last,link.seq+1,cameraScale());
                ask(q.pose,q.view.axes,q.baseline,paired.epoch);
            } else {
                Pose src=capturePose.select(cfg.overview?frozen:mid,
                    cfg.clean && cfg.shared() && cfg.reproject && !cfg.overview && !recenter && !monitorScene(),cfg.liveLook);
                if(!cfg.shared()) src.pos=src.pos+(vec(xr->views[eye].pose.position)-raw.pos);
                ask(rig.command(src,cameraScale()),src.axes);
            }
        }
        if(source.valid) {
            if(submits==0) {
                D3D11_TEXTURE2D_DESC input{};image->GetDesc(&input);
                link.log("Input DXGI %u | %u x %u | scene filter %d | requested eye %d%%",
                         unsigned(input.Format),input.Width,input.Height,int(cfg.clean),cfg.eyePercent);
            }
            if(submits==0)
                link.log("Headset coverage %.1f percent at level | camera calibration %d | edge squeeze %d",
                         100*fitLimit(xr->views,source.aspect,cfg),cfg.initialFov,cfg.sideFit);
            bool depth=cfg.stereo==1 && !cfg.overview && renderer.depthValid;
            int state=depth?1:0;
            if(state!=depthState || submits%600==0) {
                link.log("Source %u x %u | %s | cursor %s | roll %d deg | submissions %d",source.width,source.height,
                    cfg.overview?"overview":cfg.paired()?(paired.pairs?"paired cameras":"paired warmup"):cfg.stereo==2?"alternating":depth?"depth stereo":"shared centre",
                    renderer.pointer.x>=0 && cfg.cursorSize?"visible":"hidden",roll,submits);
                depthState=state;
                link.log("Stereo baseline roll %.1f | orientation roll %.1f | roll gain %d | depth %d | reused %d | fresh %d | late %d | eye %d%%",
                    stereoRoll(xr->views)*57.29578f,rollAngle(head(xr->views[0].pose.orientation))*57.29578f,
                    cfg.roll,cfg.depthStrength,held,supplemental,lateFrames,cfg.eyePercent);
                if(wrist.ready) link.log("Laser %d | reach %.2f m | model %d | aim poses %d %d | head select %d",
                    cfg.controls.laser.code(),cfg.reach(),cfg.controls.model,int(wrist.oriented[0]),int(wrist.oriented[1]),int(cfg.controls.dwell));
            }
            wrist.orderRing=pointerKeys && mouse.controlled()?3:pointerKeys && mouse.altDown()?2:queue.indicator();
            auto& fighter=renderer.scene.fighter;
            fighter={};
            Controls hands=cfg.controls;
            V aimed{};bool aims=false;
            if(unit.on && !gameMenu && !wrist.open) {
                const auto& u=unit.state;
                fighter.on=true;fighter.sword=unit.sword() && cfg.controls.swordArm;
                fighter.block=u.has(UnitState::Blocking);
                fighter.heavy=unit.arm.charged;
                fighter.health=u.health*.01f;fighter.stamina=u.stamina*.01f;fighter.ammo=u.ammo*.01f;
                // A hand holds a sword better than a controller does.
                if(hands.model==Controls::Quest) hands.model=Controls::Bones;
                aims=!unit.sword() && wrist.aimValid;
                fighter.beam=aims;
                if(aims && u.reach>0) aimed=wrist.rayStart+wrist.ray*u.reach;
            }
            renderer.scene.build(wrist,hands,{xr->lastCentre,raw.axes},(aims && unit.state.reach>0) || ((!followRequest || (unit.on && gameMenu)) &&
                                 pointerMode==Hand::Battle && target.x>=0 && aim!=Aim::Hidden && !hand.failed),cfg.reach(),dt,
                                 aims && unit.state.reach>0?&aimed:onGround && (aim==Aim::Scene || aim==Aim::Hidden)?&ground.point:nullptr,
                                 !aims && aim==Aim::Hidden);
            auto& icon=renderer.mapCursor;
            unsigned oldChanges=icon.changes;
            icon.update(renderer.device.Get(),hwnd,cfg.campaign && xr->focused &&
                        !wrist.open && !wrist.visible && !wrist.mapVisible && !capturedBar &&
                        renderer.pointer.x>=0 && aim!=Aim::Hidden);
            if(icon.active && renderer.scene.beam)
                renderer.scene.placeIcon({xr->lastCentre,raw.axes},icon.hotX,icon.hotY);
            if(cfg.campaign && (submits%600==0 || (oldChanges!=icon.changes && icon.changes<=40)))
                link.log("Campaign cursor | shown %d | %s | picture %u, %d px | on the laser %d | aim %d",int(icon.active),icon.state,
                         icon.changes,icon.size,int(renderer.scene.iconMarker),int(aim));
            // Refresh the wheel's own picture until a tooltip can cover it.
            if(wrist.magic && wrist.crop.valid() && !tipMoved && !tooltip.valid() && GetTickCount64()-tipLast>450) renderer.keepWheel(source,wrist.crop);
            showTip(image,wrist.magic && wrist.visible);
            if(!renderer.modelsEnabled && submits%600==0) link.log("Hand geometry unavailable");
            if(!overlayError && !renderer.overlay.update(renderer.device.Get(),renderer.immediate.Get(),wrist,
                    {xr->lastCentre,tilt(raw.axes,stereoRoll(xr->views))},cfg,xr->eyes[0].region(cfg.eyePercent).extent,depth)) {
                overlayError=true;
                link.log("Unable to create headset UI. Continuing with keyboard and mouse.");
            }
            ++submits;
        }
        if(compareAfter && GetTickCount64()>=compareAfter && xr->focused && !wrist.open &&
           !wrist.visible && !renderer.overlay.height && source.valid && (cfg.shared() || renderer.frames[1].valid)) {
            compareStamp=GetTickCount64();
            compareAfter=0;
            renderer.comparison.requested=true;
        }
        auto rendering=MotionTiming::Clock::now();
        auto displayCfg=cfg;
        if(cfg.paired() && !renderer.frames[1].valid && !renderer.sync.active) displayCfg.stereo=0;
        xr->end(true,displayCfg);
        if(cfg.paired() && paired.delivery.record(paired.pairs,displayCfg.paired() &&
                xr->submitted[0].width && xr->submitted[1].width)) {
            auto& d=paired.delivery;
            link.log("Stereo delivery | %.3f s | %.2f pairs/s | %.2f draws/s | total %d | clock %d | eye %d%% | goal %d | second eye %s",
                     d.seconds,d.hz,d.drawHz,d.total,int(cfg.eyeClock),cfg.eyePercent,int(d.hz>=40.),
                     renderer.sync.active?"rebuilt":"alternating");
        }
        if(xr->submitted[0].width) timing.scene(sceneView.measured,matrix || (cfg.paired() && sceneView.drawnSeq>0));
        if(xr->submitted[0].width && timing.frame(raw.axes.forward,MotionTiming::Clock::now(),
            xr->pacing.blockedMs,xr->pacing.ageMs,double(xr->state.predictedDisplayPeriod)*1.e-6,entered,rendering)) reportMotion();
        if(verifyEye && source.valid && xr->submitted[0].width && xr->submitted[1].width) {
            verifyEye=false;
            showQuality();
        }
        if(renderer.comparison.pending) {
            if(!renderer.comparison.age)
                link.log("Comparison %llu | game %u x %u | FoV %d | eye %d x %d | filter %d | overview %d",
                    compareStamp,source.width,source.height,source.cameraFov,xr->submitted[0].width,
                    xr->submitted[0].height,int(cfg.clean && !cfg.overview && !renderer.filterFailed),int(cfg.overview));
            int result=renderer.comparison.save(renderer.immediate.Get(),link.folder,compareStamp);
            if(result) {
                link.log("Comparison %llu | saved %d",compareStamp,result);
                renderer.overlay.show(result>0?"Saved game and eye crops":"Could not save comparison");
            }
        }
        if(renderer.filterFailed && cfg.clean) {
            cfg.clean=false;
            renderer.overlay.show("Scene filter unavailable    /    Original image");
            link.log("Scene filter unavailable, original image retained");
        }
        if(source.valid && xr->submitted[0].width && (lastWidth!=xr->submitted[0].width ||
           lastSceneFov!=source.cameraFov || submits%600==0)) {
            lastWidth=xr->submitted[0].width;
            lastSceneFov=source.cameraFov;
            Settings lensSettings=cfg;source.lens(lensSettings);
            link.log("Submitted XR L %d x %d R %d x %d | game %u x %u | game FoV %d | centre %.1f source px/deg",
                xr->submitted[0].width,xr->submitted[0].height,xr->submitted[1].width,xr->submitted[1].height,
                source.width,source.height,lensSettings.fov,lensSettings.centreDensity(float(source.width),float(source.height)));
        }
        checkLens(source);
        auto& late=sceneView.late;
        late.slope=0;
        if(cfg.lateView && matrix && sceneView.active && xr->focused && !recenter &&
           action.serial==pipeline.actionDone && !cfg.overview && !cfg.tactical) {
            late.aim=battlefield(battleBase,rig.local(mid.axes.forward),cfg.sign).unit();
            late.slope=halfTan(cfg.fov);
        }
    }
    StickAxes desktopAxes(ULONGLONG now) {
        const int path=flat.config.desktopAxes;
        if(path>=2 && (slot>=0 || now>=nextPad)) {
            nextPad=now+800;
            for(int i=0;i<4;i++) {
                if((slot>=0 && slot!=i) || (flat.config.slot && flat.config.slot!=i+1)) continue;
                XINPUT_STATE s{};
                if(XInputGetState(i,&s)==ERROR_SUCCESS) {slot=i;return StickAxes::pad(s.Gamepad);}
            }
            slot=-1;
        }
        StickAxes axes{};
        if(path==1 || path==3) {
            if(!tracker.system && now>=retrySteam) {
                retrySteam=now+30000;
                if(!tracker.start(now)) {
                    link.log("Desktop axes | SteamVR unavailable %d",tracker.error);
                }
            }
            tracker.readSticks(axes,now);
        }
        return axes;
    }
    void screenFrame(reshade::api::resource_view rtv,bool reset,bool canDrive) {
        ComPtr<ID3D11Resource> resource;
        reinterpret_cast<ID3D11RenderTargetView*>(rtv.handle)->GetResource(&resource);
        ComPtr<ID3D11Texture2D> image;
        check(resource.As(&image),"Read flat game image");
        if(!xr) {
            D3D11_TEXTURE2D_DESC d{};image->GetDesc(&d);
            xr=std::make_unique<Session>();
            xr->init(reinterpret_cast<ID3D11Device*>(owner->get_device()->get_native()),100,true,d.Width,d.Height);
            start=GetTickCount64();
            // Bringing up the runtime can take longer than the desktop heartbeat.
            heartbeat=5;link.send(heartbeat,{},{},flatAction);replyPending=true;nextPulse=start+180;
            link.log("Flat screen | OpenXR Touch | one %ux%u surface",d.Width,d.Height);
        }
        if(!xr->poll()) {
            flat.release(flatMouse);
            if(GetTickCount64()-start>15000) throw std::runtime_error("Flat screen session unavailable");
            return;
        }
        bool valid=xr->begin();
        auto& w=xr->wrist;
        if(!valid) {
            flat.release(flatMouse);w.suspend();xr->end(false,cfg);
            if(GetTickCount64()-start>15000) throw std::runtime_error("No flat screen headset pose");
            return;
        }
        start=GetTickCount64();
        auto mid=centre(xr->views);
        auto& board=xr->screen;
        auto& surface=xr->eyes[0];
        // VDXR can supply a provisional origin before tracking has settled.
        if(!warmup && xr->focused) warmup=GetTickCount64();
        if(!anchored && warmup && GetTickCount64()-warmup>=220 && xr->focused) {
            board.centreOn(mid,float(surface.w)/surface.h);
            anchored=true;
        }
        auto cmd=w.poll(xr->session,xr->space,xr->state.predictedDisplayTime,mid.pos,
                        xr->focused && canDrive && anchored,cfg.controls,mid.axes.forward,{},{},{},{},true);
        if(cmd==Command::ToggleVR) {xr->end(false,cfg);stop("Partial VR off");return;}
        if(!board.size.width || reset || (w.leftGrip<.5f && w.yDown && !(flat.previous&XINPUT_GAMEPAD_Y)
                                      && w.oriented[0] && flat.armed && !flat.hand.held))
            board.centreOn(mid,float(surface.w)/surface.h);
        bool up=key(VK_OEM_PLUS)||key(VK_ADD),down=key(VK_OEM_MINUS)||key(VK_SUBTRACT);
        int step=int(up&&!bigger)-int(down&&!smaller);
        bigger=up;smaller=down;
        if(step && xr->focused && canDrive && !flat.hand.held && !key(VK_CONTROL) && !key(VK_MENU)) {
            board.resize(float(surface.w)/surface.h,step);
            link.log("Flat screen | size %d%%",board.percent);
        }
        auto stamp=std::chrono::steady_clock::now();
        float elapsed=std::chrono::duration<float>(stamp-lastMovement).count();
        lastMovement=stamp;
        Pointer hit=w.aimValid?board.hit(w.rayStart,w.ray):Pointer{};
        const int tapBefore=flat.hand.held;
        if(!xr->focused || !canDrive || elapsed>.25f || (!w.sticksReady && !w.aimValid)) {
            flat.release(flatMouse);
            if(elapsed>.25f) w.resetSticks();
        }
        else {
            auto pad=screenPad(w);
            int prev=flat.held;
            const bool wasFast=flat.fast;
            flat.tick(flatMouse,pad,Controls{},std::min(elapsed,.05f),0,&hit);
            if(wasFast!=flat.fast) link.log("Flat speed-up %d",int(flat.fast));
            if((prev^flat.held)&192) link.log("Flat height | X %d Z %d",!!(flat.held&128),!!(flat.held&64));
            int axes=(flat.side.dir?1:0)|(flat.forward.dir?2:0)|(flat.turn.dir?4:0)|(flat.lift.dir?8:0);
            if(axes&~scrollAxes) {
                scrollAxes|=axes;
                link.log("Flat sticks | axes %d | left %.2f %.2f right %.2f %.2f",scrollAxes,
                    w.stickPos[0].x,w.stickPos[0].y,w.stickPos[1].x,w.stickPos[1].y);
            }
        }
        Pointer cursor=hit.x>=0?hit:flatMouse.cursor();
        watchTaps(tapBefore,cursor);
        cursor.button=float(flat.hand.held+10*flat.mod.indicator());
        xr->endScreen(image.Get(),cursor);++submits;
    }
    void partialFrame(bool reset,reshade::api::resource_view rtv) {
        auto now=GetTickCount64();
        if(!flatMouse.focus()) {stop("Partial VR off    /    Game lost focus");return;}
        if(replyPending) {
            if(link.receive().status==heartbeat) {
                replyPending=false;
                if(scrollMode && !scroll.hook) {
                    if(!scroll.start(flatMouse.hwnd)) {
                        link.log("Desktop scroll unavailable, Windows error %lu",GetLastError());
                        stop("Scroll input unavailable");return;
                    }
                    status("Scroll WASD on    /    Aim with desktop pointer");
                }
            }
            else if(now-link.sent>850) {stop("Partial VR off    /    Battle ended");return;}
            else if(now-link.sent>230) {
                flat.release(flatMouse);scroll.input.clear();tracker.zone={};
                if(screenMode && xr) screenFrame(rtv,reset,false);
                return;
            }
        }
        if(!replyPending && (now>=nextPulse || flatAsk) && (!screenMode || xr)) {
            heartbeat=screenMode?5:scrollMode && !scroll.input.source?4:3;
            flatAsk=false;
            link.send(heartbeat,{},{},flatAction);replyPending=true;nextPulse=now+180;
        }
        if(screenMode) {screenFrame(rtv,reset,true);return;}
        XINPUT_STATE input{};
        if(scrollMode && !scroll.hook) return;
        if(!scrollMode && slot<0 && now>=nextPad) {
            nextPad=now+500;
            for(int i=0;i<4;i++) {
                if(flat.config.slot && i!=flat.config.slot-1) continue;
                if(XInputGetState(i,&input)==ERROR_SUCCESS) {slot=i;break;}
            }
            if(slot<0 && now-start<550) status("Partial VR    /    Waiting for Xbox gamepad");
        }
        if(!scrollMode && slot<0) return;
        if(!scrollMode && XInputGetState(slot,&input)!=ERROR_SUCCESS) {
            flat.release(flatMouse);tracker.close();
            status("Partial VR    /    Gamepad disconnected");
            announced=false;flat.config.slot=slot+1;slot=-1;nextPad=now+500;return;
        }
        auto& p=input.Gamepad;
        bool grip=p.wButtons&XINPUT_GAMEPAD_LEFT_SHOULDER;
        if(flat.armed && grip && p.bLeftTrigger<32 && (p.wButtons&XINPUT_GAMEPAD_B) &&
           !(flat.previous&XINPUT_GAMEPAD_B) && !flat.hand.held && !flat.mod.requested) {
            stop("Partial VR off");return;
        }
        auto stamp=std::chrono::steady_clock::now();
        float elapsed=std::chrono::duration<float>(stamp-lastMovement).count();
        lastMovement=stamp;
        if(elapsed>.25f) {flat.release(flatMouse);tracker.zone={};scroll.input.armed=false;}
        bool wasReady=flat.armed,wasStick=flat.stickCursor,wasLook=flat.point;
        bool wasTracked=tracker.zone.centred;
        bool headToggle=edge('H',oldHead) || (wasReady && !grip && (p.wButtons&XINPUT_GAMEPAD_Y) &&
                          !(flat.previous&XINPUT_GAMEPAD_Y) && !flat.hand.held && !flat.mod.requested);
        if(headToggle) {
            if(headEnabled) {
                headEnabled=false;tracker.zone={};if(!scrollMode) tracker.close();
                status("Head turn off");
            }
            else {
                flat.release(flatMouse);
                if(!tracker.system && !tracker.start(now)) {
                    link.log("Partial VR OpenVR init result %d",tracker.error);
                    status(scrollMode?"No SteamVR pose    /    Scroll WASD on":"No SteamVR pose    /    Hold R stick to point");
                } else {headEnabled=true;tracker.zone={};tracker.since=now;status("Head turn    /    Face forward to centre");}
            }
        }
        int head=tracker.poll(flat.config,now,reset);
        if(!tracker.system) headEnabled=false;
        if(!headEnabled) {head=0;tracker.zone={};wasTracked=false;}
        if(tracker.zone.centred && (!wasTracked || reset)) status(scrollMode?"Head turn centred    /    Ctrl + Alt + H to stop":"Head turn centred    /    Y turns it off");
        else if(!tracker.zone.centred && wasTracked && !headToggle) status("Head tracking paused");
        else if(headEnabled && tracker.system && !tracker.zone.centred && now-tracker.since>3000) {
            headEnabled=false;if(!scrollMode) tracker.close();status(scrollMode?"No live head pose    /    Scroll WASD on":"No live head pose    /    Hold R stick to point");
        }
        if(scrollMode) {
            auto sticks=desktopAxes(now);
            if(sticks.source!=scroll.input.source) {
                scrollAxes=0;
                axisLost=!sticks.source;
                status(sticks.source==1?"SteamVR sticks   /   L WASD   R turn + lift":
                       sticks.source==2?"Xbox sticks   /   L WASD   R turn + lift":"Sticks lost   /   Movement paused");
            }
            if(axisLost) {flat.release(flatMouse);scroll.input.reset();return;}
            auto axes=scroll.input.tick(flat,flatMouse,GetTickCount64(),head,sticks,elapsed);
            if(axes&~scrollAxes) {
                scrollAxes|=axes;
                if(sticks.source) link.log("Desktop sticks | source %d | axes %d",sticks.source,scrollAxes);
                else status(scrollAxes==3?"Scroll detected    /    Both axes    WASD":
                       scrollAxes==1?"Scroll detected    /    Horizontal    A D":"Wheel only   /   Ctrl + Alt + F for sticks");
            }
            return;
        }
        const int tapBefore=flat.hand.held;
        flat.tick(flatMouse,p,cfg.controls,std::clamp(elapsed,0.f,.05f),head);
        watchTaps(tapBefore,flatMouse.cursor());
        if(flat.armed && !announced) {
            announced=true;
            link.log("Partial VR active | XInput slot %d | layout %d",slot+1,cfg.controls.code());
            if(!tracker.system) status(flat.stickCursor?"Partial VR on    /    R stick cursor":"Partial VR on    /    L move     R turn + height");
        } else if(wasStick!=flat.stickCursor)
            status(flat.stickCursor?"R stick    /    Cursor":"R stick    /    Turn + height");
        else if(!wasLook && flat.point) status("Point left or right    /    Release to stop");
    }
    // The script writes a new stamp once a battle accepts camera commands.
    // Only start when the player asked for it, and try again twice while the
    // headset wakes up.
    std::string battleStamp;
    bool stampKnown=false;
    int autoTries=0;
    ULONGLONG autoAt=0,autoCheck=0;
    bool battleReady() {
        const auto now=GetTickCount64();
        if(now<autoCheck) return false;
        autoCheck=now+500;
        char text[64]{};
        if(FILE* f=_wfsopen((link.folder/L"battle.txt").c_str(),L"r",_SH_DENYNO)) {
            if(!fgets(text,sizeof text,f)) text[0]=0;
            fclose(f);
        }
        if(!stampKnown) {stampKnown=true;battleStamp=text;return false;}
        if(battleStamp!=text) {
            battleStamp=text;
            Controls saved;saved.load((link.folder/L"controllers.ini").wstring());
            autoTries=saved.autoStart && *text?3:0;autoAt=now+1500;
        }
        if(!autoTries || now<autoAt) return false;
        --autoTries;autoAt=now+9000;
        link.log("Starting VR with the battle | attempts left %d",autoTries);
        return true;
    }
    void update(Runtime* rt,reshade::api::resource_view rtv) {
        if(mouse.tabDown && (!owner || rt==owner)) mouse.mapKey(false);
        if(mouse.kDown && (!owner || rt==owner)) mouse.cinema(false);
        if(mouse.escDown && (!owner || rt==owner)) mouse.menuKey(false);
        if(mode==Mode::Idle && (hand.held || queue.held)) {hand.stop(mouse);queue.stop(mouse);}
        if(mode==Mode::Idle && (flat.held || flat.fast || flat.hand.held || flat.mod.held || flatMouse.tabDown || flatMouse.kDown))
            flat.release(flatMouse);
        if(owner && rt!=owner) return;
        if(rt->get_device()->get_api()!=reshade::api::device_api::d3d11) return;
        DWORD pid=0;
        GetWindowThreadProcessId(GetForegroundWindow(),&pid);
        bool active=pid==GetCurrentProcessId();
        bool test=edge(VK_F7,oldF7),toggle=edge(VK_F8,oldF8),reset=edge(VK_F9,oldF9);
        bool shortKey=spaceKey.update(active,!mouse.spaceDown && !(flat.mod.held && flat.mod.ctrl) && !(queue.held && queue.ctrl) && key(VK_CONTROL) && !key(VK_MENU) && !key(VK_LWIN) && !key(VK_RWIN),key(VK_SPACE));
        int partialPad=-1;
        bool pad=desktopToggle(active && mode==Mode::Idle,partialPad);
        bool screenKey=edge('F',oldScreen),partialKey=edge('V',oldPartial),scrollKey=edge('M',oldScroll);
        toggle|=shortKey || pad;
        if(shortKey || pad) link.log("VR toggle via %s",pad?"desktop gamepad":"Ctrl + Space");
        bool overview=edge(VK_F10,oldF10),changeDepth=edge(VK_F6,oldF6);
        if(mode==Mode::Idle) {
            if(active && (screenKey || scrollKey || partialKey || partialPad>=0)) {
                slot=partialPad;
                screenMode=screenKey;
                launch(rt,Mode::Partial,scrollKey && !screenKey);
                drawNotice(rt,rtv);return;
            }
            if(active && banner.ui.until) drawNotice(rt,rtv);
            if(active && reset) link.log("Recenter requires an active VR session. Press Ctrl+Space in a battle or campaign first.");
            if(active && (test||toggle)) {autoTries=0;launch(rt,test?Mode::Probe:Mode::VR);}
            else if(active && battleReady()) launch(rt,Mode::VR);
            return;
        }
        if(mode==Mode::Partial) {
            if(screenKey && !screenMode && active && !key(VK_ESCAPE)) {
                stop("Switching to flat screen");
                screenMode=true;
                launch(rt,Mode::Partial);
                return;
            }
            if(toggle || test || screenKey || scrollKey || partialKey || !active || key(VK_ESCAPE)) stop("Partial VR off");
            else if(!connected) {
                if(link.receive().status==1) {
                    connected=true;
                    start=GetTickCount64();
                    status(scrollMode?"Scroll WASD    /    Preparing desktop input":"Partial VR    /    Release buttons and sticks");
                } else if(GetTickCount64()-link.sent>3500) stop("Partial VR off    /    Start in a battle or campaign");
            } else partialFrame(reset,rtv);
            if(active) drawNotice(rt,rtv);
            return;
        }
        if(toggle||test||!active) {stop(active?"Stopped":"Game lost focus");return;}
        if(!connected) {
            const auto answer=link.receive();
            const bool campaign=answer.campaign;
            if(answer.status!=1) {
                if(GetTickCount64()-link.sent>3500)
                    throw std::runtime_error("No reply from the game script. Check lua_mod_log.txt for WH3VR and start a single-player battle or campaign after restarting the game");
                return;
            }
            connected=true;
            link.log("%s script connected in %llu ms",campaign?"Campaign":"Battle",GetTickCount64()-link.sent);
            if(campaign) enterCampaign();
            start=last=GetTickCount64();
            if(mode==Mode::VR) {
                xr=std::make_unique<Session>();
                xr->init(reinterpret_cast<ID3D11Device*>(rt->get_device()->get_native()),cfg.eyeLimit,cfg.controllers);
                if(xr->eyes[0].capacity<cfg.eyeLimit)
                    link.log("Eye capacity reduced from %d%% to %d%% by runtime or allocation",cfg.eyeLimit,xr->eyes[0].capacity);
                cfg.eyeLimit=xr->eyes[0].capacity;
                cfg.eyePercent=startQuality=std::min(cfg.eyePercent,cfg.eyeLimit);
                link.log("Touch action bindings %s | result %d",xr->wrist.ready?"attached":"inactive",int(xr->wrist.result));
                start=last=GetTickCount64();
                auto size=xr->eyes[0].region(cfg.eyePercent).extent;
                link.log("OpenXR session created, left eye %d x %d | capacity %d x %d",size.width,size.height,
                         xr->eyes[0].w,xr->eyes[0].h);
            }
        }
        if(mode==Mode::Probe) {probe();return;}
        ComPtr<ID3D11Resource> resource;
        reinterpret_cast<ID3D11RenderTargetView*>(rtv.handle)->GetResource(&resource);
        ComPtr<ID3D11Texture2D> tex;
        check(resource.As(&tex),"Read game image");
        xr->renderer.hudCapture=&hudCapture;
        frame(tex.Get(),reset,overview,changeDepth);
        if(xr && mode==Mode::VR) watchInterface(tex.Get());
    }
};
static App app;
static ID3D11DeviceContext* native(reshade::api::command_list* cmd) {
    return reinterpret_cast<ID3D11DeviceContext*>(cmd->get_native());
}
static void bindTargets(reshade::api::command_list* cmd,uint32_t count,const reshade::api::resource_view* views,reshade::api::resource_view) {
    if(!HudCapture::watching.load(std::memory_order_relaxed)) return;
    app.hudCapture.bind(cmd,count && views?reinterpret_cast<ID3D11RenderTargetView*>(views[0].handle):nullptr);
}
static bool inspectPlainDraw(reshade::api::command_list* cmd,uint32_t vertices,uint32_t instances,uint32_t,uint32_t) {
    if(HudCapture::watching.load(std::memory_order_relaxed) && HudCapture::bound().wanted)
        app.hudCapture.draw(cmd,native(cmd),uint64_t(vertices)*instances);
    return false;
}
static bool inspectDraw(reshade::api::command_list* cmd,uint32_t count,uint32_t instances,uint32_t,int32_t,uint32_t) {
    inspectPlainDraw(cmd,count,instances,0,0);
    DWORD thread=sampleThread.load(std::memory_order_relaxed);
    if(thread && thread==GetCurrentThreadId() && uint64_t(count)*instances>=240 && app.xr) {
        auto& renderer=app.xr->renderer;
        if(cmd->get_native()==reinterpret_cast<uint64_t>(renderer.immediate.Get())) {
            app.sceneView.sample(renderer.immediate.Get(),renderer.device.Get());
            if(app.cfg.measure && app.lens.requested && !app.lens.age)
                app.lens.sample(renderer.immediate.Get(),renderer.device.Get());
            if(app.sceneView.copied && !app.cfg.measure) sampleThread.store(0);
        }
    }
    return false;
}
static void capture(Runtime* rt,reshade::api::command_list*,reshade::api::resource_view rtv,reshade::api::resource_view) {
    if(app.owner==rt) {
        sampleThread.store(0);
        if(app.xr) app.sceneView.late.restore(app.xr->renderer.immediate.Get());
    }
    try { if(rtv.handle) app.update(rt,rtv); }
    catch(const std::exception& e) {
        reshade::log::message(reshade::log::level::error,e.what());
        app.stop(e.what());
    }
}
static void destroy(Runtime* rt) {
    if(app.owner==rt) app.stop("Graphics runtime reset");
    if(!app.owner) app.banner={};
}
}
extern "C" __declspec(dllexport) const char* NAME="WH3VR - Gaze of the Gods";
extern "C" __declspec(dllexport) const char* DESCRIPTION="Experimental Warhammer III battle and campaign camera with stereo OpenXR output";
extern "C" __declspec(dllexport) bool AddonInit(HMODULE mod, HMODULE host) {
    wchar_t exe[32768]{};
    if(!GetModuleFileNameW(nullptr,exe,32768)) return false;
    std::filesystem::path game(exe);
    if(_wcsicmp(game.filename().c_str(),L"Warhammer3.exe")) return false;
    if(!reshade::register_addon(mod,host)) return false;
    bvr::app.link.folder=game.parent_path()/L"BattlefieldVR";
    bvr::app.link.log("WH3VR - Gaze of the Gods 0.47.1-alpha loaded. Ctrl+Alt+F flat Touch. Ctrl+Alt+M scroll WASD. Ctrl+Alt+V Partial VR. Ctrl+Space or left grip + stick for VR. Ctrl+Alt+ F5 motion, F6 depth, F7 test, F8 VR, F9 centre, F10 overview");
    reshade::register_event<reshade::addon_event::reshade_begin_effects>(bvr::capture);
    reshade::register_event<reshade::addon_event::draw_indexed>(bvr::inspectDraw);
    reshade::register_event<reshade::addon_event::draw>(bvr::inspectPlainDraw);
    reshade::register_event<reshade::addon_event::bind_render_targets_and_depth_stencil>(bvr::bindTargets);
    reshade::register_event<reshade::addon_event::destroy_effect_runtime>(bvr::destroy);
    return true;
}
extern "C" __declspec(dllexport) void AddonUninit(HMODULE mod, HMODULE host) {
    if(bvr::app.owner) bvr::app.stop("Unloaded");
    reshade::unregister_addon(mod,host);
}
