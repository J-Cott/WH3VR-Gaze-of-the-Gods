#pragma once
#include "sceneview.h"
#include "link.h"

namespace bvr {
// Send complete rigs without waiting for Lua. The script chooses which
// eye to render and echoes the original rig ID, even on a skipped packet.
struct PairedEyes {
    using Stamp=CaptureHistory::Stamp;
    static constexpr int capacity=24;
    struct Request {
        Pose pose{};
        Stamp view{};
        V expected{},baseline{},dest[2]{};
        V at[2]{};bool drawn[2]{}; // Where its pictures were really taken
        int sent=0,ack[2]{},number=0;
    } requests[capacity]{};
    struct Shot {
        Frame frame;
        int seq=0;
        ULONGLONG when=0;
    } ring[SceneView::eyeLag];
    Frame left;
    V leftPos{},leftForward{},rightPos{};
    int leftDraw=0;
    ULONGLONG leftTime=0,rightTime=0,started=0,completed=0;
    int epoch=0,issued=0,latest=0,staged=0,delivered=0,pairs=0,rejected=0,measured=0;
    int updates=0,rolled=0,invalidPair=0,early=0,recoveries=0;
    bool rolling=false,recovering=false,drawPairs=false;
    int lastSample=0,missingRig=0,angleMiss=0,unconfirmed=0,preview=0;
    float spacing=0,nearest=-1,rate=0,refresh=0;
    V lastDraw{},lastTarget{};
    ULONGLONG rateStart=0,retry=0;
    // Recover in place without clearing the displayed eye textures, dropping
    // card actions or losing the watchdog on a genuinely dead Lua connection.
    void resync(int nextSequence,ULONGLONG now) {
        epoch=nextSequence;retry=now;recovering=true;++recoveries;
        deferredSeq=0;staged=0;rolling=false;rightTime=0;
        for(auto& shot:ring) shot.seq=0;
    }
    int counted=0,seen=0;
    // Separate camera pairs from presentation and from partial refreshes.
    // Only count a complete pair after both eye images were submitted.
    struct Delivery {
        using Clock=std::chrono::steady_clock;
        Clock::time_point start{};
        int last=0,total=0,frames=0,count=0,windows=0;
        double seconds=0,hz=0,drawHz=0;
        bool record(int complete,bool submitted,Clock::time_point now=Clock::now()) {
            if(start==Clock::time_point{}) {start=now;last=complete;return false;}
            ++frames;
            if(submitted && complete>last) {++total;++count;}
            last=complete;
            double duration=std::chrono::duration<double>(now-start).count();
            if(duration<5) return false;
            seconds=duration;hz=count/duration;drawHz=frames/duration;
            start=now;count=frames=0;++windows;
            return true;
        }
    } delivery;
    SceneView::Camera deferred{};
    int deferredSeq=0,retried=0,recovered=0;
    bool expired(ULONGLONG now) const {
        return completed ? now-completed>300 : started && now-started>700;
    }
    Request& next(const Rig& rig,Pose mid,const XrView* views,const Settings& cfg,int frame,ULONGLONG now,int seq,int cameraScale=0) {
        if(!started) {rateStart=started=now;epoch=seq;}
        ++issued;latest=seq;
        auto& q=requests[seq%capacity];
        q={};
        q.view={mid.axes,rig.yaw,cfg.fov,cfg.initialFov};
        if(!cameraScale) cameraScale=cfg.scale;
        q.pose=rig.command(mid,cameraScale);
        q.baseline=rig.local(vec(views[1].pose.position)-vec(views[0].pose.position))*float(cameraScale);
        q.number=seq;q.sent=frame;
        return q;
    }
    void acknowledge(Link::EyeRecord e,V base,int sign,int frame,int reply) {
        if(!epoch || e.rig<epoch || e.rig>reply || e.rig>latest || e.side<0 || e.side>1 ||
           !(e.pos.dot(e.pos)<1.e10f)) return;
        auto& q=requests[e.rig%capacity];
        if(q.number!=e.rig || q.ack[e.side]) return;
        q.expected=battlefield(base,q.pose.axes.forward,sign);
        if(!(q.expected.dot(q.expected)>.99f && q.baseline.dot(q.baseline)>.0004f)) return;
        q.ack[e.side]=frame;
        lastTarget=q.dest[e.side]=e.pos+shift;
    }
    // With a clocked left-eye command Lua has already fixed the mate's
    // coordinates. Predict only the target, never a frame. Require a new GPU
    // matrix at that position with the same direction and measured baseline.
    void targets(const Link::Reply& r,V base,int sign,int frame,bool clock) {
        drawPairs=clock;
        for(auto e:{r.oldest,r.older,r.prior,r.current}) {
            if(!e.rig) continue;
            acknowledge(e,base,sign,frame,r.number);
            if(clock && e.rig>=epoch && e.rig<=latest && e.rig<=r.number) {
                auto& q=requests[e.rig%capacity];
                const int mate=1-e.side;
                if(q.number==e.rig && q.ack[e.side] && !q.ack[mate])
                    acknowledge({e.rig,mate,q.dest[e.side]-shift+battlefield(base,q.baseline,sign)*(mate?1.f:-1.f)},base,sign,frame,r.number);
            }
        }
    }
    // Match the two actual draw matrices as a unit. A delayed Lua reply
    // must not assign a new near-identical rig to just one of the eyes.
    bool matchDraws(Shot& shot,const SceneView::Camera& camera,Renderer& renderer,
                    const Settings& cfg,V base,ULONGLONG now) {
        auto& f=shot.frame;
        if(shot.seq<=lastSample || !f.valid || now-shot.when>160) {++rejected;return false;}
        lastSample=shot.seq;
        auto& first=rolling?renderer.frames[0]:left;
        const bool adjacent=staged && first.valid && shot.seq==leftDraw+1 &&
            shot.when-leftTime<=55 && now-leftTime<=180 && f.width==first.width && f.height==first.height;
        const bool aligned=adjacent && leftForward.dot(camera.forward)>.999999f;
        V delta=camera.pos-leftPos;
        const Request *pair=nullptr,*start=nullptr;
        float best=1.e10f,nearLeft=1.e10f;
        for(int n=latest;n>=std::max({epoch,latest-capacity+1,1});--n) {
            const auto& q=requests[n%capacity];
            if(q.number!=n || shot.seq<=q.sent || shot.seq-q.sent>10 || q.view.fov!=cfg.fov) continue;
            V expected=battlefield(base,q.pose.axes.forward,cfg.sign);
            float aim=camera.forward.dot(expected);
            if(!(aim>.99999f)) continue;
            V axis=battlefield(base,q.baseline,cfg.sign);
            float b2=axis.dot(axis);
            if(!(b2>.0004f && b2<=144.f)) continue;
            if(q.ack[0]) {
                V d=camera.pos-q.dest[0];
                if(cfg.campaign) d.y=0;
                float distance=d.dot(d);
                if(nearest<0 || distance<nearest*nearest) nearest=std::sqrt(distance);
                if(distance<nearLeft && distance<.0225f*b2) {nearLeft=distance;start=&q;}
            }
            if(!aligned || q.sent>=leftDraw) continue;
            V error=delta-axis;
            V origin=leftPos-q.dest[0];
            if(cfg.campaign) error.y=origin.y=0;
            float residual=error.dot(error)/b2;
            // A common floor correction at shoulder scale can be larger
            // than IPD. Only admit such pairs with a precise separation.
            bool confirmed=q.ack[0] && origin.dot(origin)<.09f*b2;
            if(!(residual<(confirmed?.0225f:.0004f))) continue;
            if(!confirmed && (aim<.999999f || (!cfg.campaign && q.ack[0] && origin.dot(origin)>.25f))) continue;
            float score=residual+std::abs(1-aim)*100.f+(confirmed?0.f:1.f);
            if(score<best) {best=score;pair=&q;}
        }
        auto stamp=[](Frame& image,const Request& q) {
            image.axes=q.view.axes;image.yaw=q.view.yaw;
            image.cameraFov=q.view.fov;image.baseFov=q.view.base;
        };
        if(pair) {
            if(best>=1) ++unconfirmed;
            stamp(first,*pair);stamp(f,*pair);
            if(!rolling) std::swap(renderer.frames[0],left);
            std::swap(renderer.frames[1],f);
            rightPos=camera.pos;rightTime=shot.when;
            spacing=std::sqrt(delta.dot(delta));completed=now;delivered=pair->number;
            staged=0;rolling=false;++pairs;++updates;
            return true;
        }
        if(adjacent) {
            if(!aligned) ++angleMiss;
            else ++invalidPair;
        }
        // Slide by one draw after a gap. A successful pair consumes both
        // draws. Never count a rolled refresh or reuse a completed eye.
        leftPos=camera.pos;leftForward=camera.forward;leftTime=shot.when;leftDraw=shot.seq;
        staged=start?start->number:-1;
        rolling=false;
        if(start) {
            stamp(f,*start);
            V axis=battlefield(base,start->baseline,cfg.sign),error=rightPos-leftPos-axis;
            auto& right=renderer.frames[1];
            if(cfg.rollingEyes && cfg.reproject && right.valid && rightTime && shot.when-rightTime<=55 &&
                f.width==right.width && f.height==right.height && f.cameraFov==right.cameraFov &&
                yawBasis(f.axes,f.yaw-right.yaw).forward.dot(right.axes.forward)>.996f &&
                error.dot(error)<.0064f*axis.dot(axis)) {
                std::swap(f,renderer.frames[0]);
                rolling=true;++rolled;++updates;return true;
            }
        } else ++missingRig;
        std::swap(f,left);
        return false;
    }
    // Every measured image is a complete update. Work out which eye it shows
    // from its own matrix, put it on screen, and rebuild the other eye from it.
    // Nothing waits for a partner, so a skipped or repeated camera command can
    // no longer leave the two eyes at different moments of the battle.
    int synced=0,viewpoints=0,placed=0,unplaced=0,syncSide=-1,missedPlaces=0;
    bool centreKnown=false;
    // The campaign's own origin and axes are not documented. Learn a constant
    // offset, or a mirrored axis, from a run of images.
    static constexpr int lessons=12;
    V lesson[lessons]{},shift{};
    int learned=0,mirrored=0,offsets=0;
    V lastForward{},lastAim{};
    // Camera of the last recognised image, for the script. Its height is off
    // for a moment when the view hops from one mountain to the next.
    Link::EyeRecord spot{};
    int settledSpots=0,wrongHeight=0,hiddenHeights=0;
    void learn(const SceneView::Camera& camera,const Request& q,V base,int sign,int seq) {
        // Heights are learned by the script, from the ground itself.
        lesson[learned++%lessons]=camera.pos-battlefield(base,q.pose.pos,sign);
        if(learned<lessons) return;
        V mean{};
        for(auto& v:lesson) mean=mean+v*(1.f/lessons);
        // Alternating eyes lie half a baseline to either side of the centre.
        const float b2=q.baseline.dot(q.baseline);
        for(auto& v:lesson) {V d=v-mean;d.y=0;if(d.dot(d)>b2*.42f) return;}
        centreOffset=mean;centreSpeed={};centreSeq=seq;centreKnown=true;missedPlaces=0;learned=0;++offsets;
    }
    // The script may count from another origin than the pictures. Compare where
    // recognised pictures were taken with the replies for the same requests,
    // which can arrive later, so that replies then name the right place by
    // themselves. Without that, a jump to another place loses its pictures.
    void compareReplies(float b) {
        for(int n=latest;n>=std::max({epoch,latest-6,1});--n) {
            auto& q=requests[n%capacity];
            if(q.number!=n) continue;
            for(int i=0;i<2;++i) {
                if(!q.drawn[i] || !q.ack[i]) continue;
                q.drawn[i]=false;
                V d=q.at[i]-q.dest[i];d.y=0;
                const V change=d-apart;
                agreed=agreed && change.dot(change)<.01f*b*b?agreed+1:1;
                apart=d;
                if(agreed<8) continue;
                agreed=0;
                if(d.dot(d)<.0225f*b*b) continue;
                shift=shift+d;++shifts;
                for(auto& other:requests) for(auto& to:other.dest) to=to+d;
            }
        }
    }
    V apart{};
    int agreed=0,shifts=0;
    V centreOffset{};
    V centreSpeed{};
    int centreSeq=0;
    bool syncDraw(Shot& shot,const SceneView::Camera& camera,Renderer& renderer,
                  const Settings& cfg,V base,ULONGLONG now,bool* waitForReply) {
        auto& f=shot.frame;
        if(shot.seq<=lastSample || !f.valid || now-shot.when>160) {++rejected;return false;}
        const Request* best=nullptr;
        int side=0;
        bool replied=false;
        float score=1.e10f;
        for(int n=latest;n>=std::max({epoch,latest-capacity+1,1});--n) {
            const auto& q=requests[n%capacity];
            if(q.number!=n || shot.seq<=q.sent || shot.seq-q.sent>12 || q.view.fov!=cfg.fov) continue;
            float aim=camera.forward.dot(battlefield(base,q.pose.axes.forward,cfg.sign));
            if(!(aim>.9999f)) continue;
            V axis=battlefield(base,q.baseline,cfg.sign);
            float b2=axis.dot(axis);
            if(!(b2>.0004f && b2<=144.f)) continue;
            V centre=centreOffset+centreSpeed*float(std::clamp(shot.seq-centreSeq,0,4))+battlefield(base,q.pose.pos,cfg.sign);
            // At life size the eyes are 6 cm apart, but the engine settles
            // one or two centimetres away from each request. Judge the side
            // along the eye line and allow a little more across it.
            const float b=std::sqrt(b2);
            const float reach=std::max(.15f*b,std::min(.35f*b,.025f)),slack=std::max(.15f*b,.06f);
            auto fits=[&](V d,float wide,float& r) {
                // On the campaign map only the place on the map is certain.
                V line=axis;
                if(cfg.campaign) d.y=line.y=0;
                float along=d.dot(line)/b;
                V rest=d-line*(along/b);
                float across=rest.x*rest.x+rest.z*rest.z+.0625f*rest.y*rest.y;
                r=(along*along+.1f*across)/b2;
                return std::abs(along)<reach*wide && across<slack*slack*wide*wide;
            };
            for(int i=0;i<2;++i) {
                float turn=(1-aim)*1.e4f;
                if(q.ack[i]) {
                    V d=camera.pos-q.dest[i];
                    if(cfg.campaign) d.y=0;
                    float d2=d.dot(d);
                    if(nearest<0 || d2<nearest*nearest) nearest=std::sqrt(d2);
                    // The engine may raise both eyes together at its floor.
                    float r;
                    if(fits(d,1,r) && r+turn<score) {score=r+turn;best=&q;side=i;replied=true;}
                }
                // Before its reply arrives, compare with the path of the last
                // known centre. The alternation must stay unambiguous.
                if(centreKnown) {
                    V d=camera.pos-(centre+axis*(i?.5f:-.5f));
                    float r;
                    if(fits(d,b<.2f?.8f:1.3f,r) && r+turn+.01f<score) {score=r+turn+.01f;best=&q;side=i;replied=false;}
                }
            }
        }
        // The reply for this command can arrive one frame after its image.
        if(!best && waitForReply) {*waitForReply=true;return false;}
        lastSample=shot.seq;
        if(!best) {
            ++unplaced;
            if(++missedPlaces>3) centreKnown=false;
            if(cfg.campaign && !centreKnown) for(int n=latest;n>=std::max({epoch,latest-capacity+1,1});--n) {
                const auto& q=requests[n%capacity];
                if(q.number!=n || shot.seq<=q.sent+1 || q.view.fov!=cfg.fov) continue;
                if(camera.forward.dot(battlefield(base,q.pose.axes.forward,cfg.sign))>.9999f) learn(camera,q,base,cfg.sign,shot.seq);
                break;
            }
            return false;
        }
        missedPlaces=0;
        if(!replied) ++placed;
        if(cfg.campaign) {
            auto& own=requests[best->number%capacity];
            own.at[side]=camera.pos;own.drawn[side]=true;
            compareReplies(std::sqrt(own.baseline.dot(own.baseline)));
        }
        const auto& q=*best;
        if(cfg.campaign) {
            spot={q.number,side,camera.pos};
            // Leave the last good picture up instead of jumping for a moment.
            const bool wrong=q.ack[side] && std::abs(camera.pos.y-q.dest[side].y)>.35f;
            settledSpots=wrong?settledSpots:std::min(60,settledSpots+1);
            wrongHeight=wrong?wrongHeight+1:0;
            if(wrong && settledSpots>=30 && wrongHeight<=5) {++hiddenHeights;return false;}
            if(wrongHeight>5) settledSpots=0;
        }
        V axis=battlefield(base,q.baseline,cfg.sign);
        V offset=camera.pos-axis*(side?.5f:-.5f)-battlefield(base,q.pose.pos,cfg.sign);
        // Following a unit moves this offset steadily. Learn a gentle speed.
        const int steps=shot.seq-centreSeq;
        if(centreKnown && steps>0 && steps<5) {
            V speed=(offset-centreOffset)*(1.f/steps);
            centreSpeed=speed.dot(speed)<.25f?centreSpeed*.7f+speed*.3f:V{};
        } else centreSpeed={};
        centreOffset=offset;centreSeq=shot.seq;
        centreKnown=true;
        f.axes=q.view.axes;f.yaw=q.view.yaw;f.cameraFov=q.view.fov;f.baseFov=q.view.base;
        f.camera=camera.view();f.measured=true;f.when=shot.when;
        if(syncSide==1-side && renderer.frames[1-side].measured) {
            V d=camera.pos-renderer.frames[1-side].camera.pos;
            if(delivered==q.number) spacing=std::sqrt(d.dot(d));
        }
        // Keep the drawn eye's previous image to tell motion from parallax.
        std::swap(renderer.sync.older,renderer.frames[side]);
        std::swap(renderer.frames[side],f);
        if(!renderer.beginSync(side,axis,shot.when,cfg.syncEyes==1?2:cfg.syncEyes==3?1:0)) return false;
        if(delivered!=q.number) ++viewpoints;
        syncSide=side;delivered=q.number;staged=0;rolling=false;rightTime=0;
        completed=now;++pairs;++updates;++synced;
        return true;
    }
    static bool canSync(const Renderer& renderer,const Shot& shot,const SceneView::Camera& camera,const Settings& cfg) {
        return cfg.syncEyes && !renderer.sync.failed && shot.frame.depthReady && camera.view().metric();
    }
    bool resolve(Shot& shot,const SceneView::Camera& camera,Renderer& renderer,const Settings& cfg,V base,ULONGLONG now,
                 bool* waitForReply=nullptr,bool secondTry=false) {
        if(!secondTry) ++measured;
        lastDraw=camera.pos;
        if(cfg.campaign && !secondTry && latest) {
            const auto& q=requests[latest%capacity];
            lastForward=camera.forward;lastAim=battlefield(base,q.pose.axes.forward,cfg.sign);
            V other{lastAim.x,lastAim.y,-lastAim.z};
            mirrored=lastForward.dot(other)>.9995f && lastForward.dot(lastAim)<.99f?mirrored+1:0;
        }
        if(canSync(renderer,shot,camera,cfg)) return syncDraw(shot,camera,renderer,cfg,base,now,waitForReply);
        if(renderer.sync.active) {
            // The displayed eyes may be one draw apart. Restart the matcher.
            renderer.sync.active=false;centreKnown=false;staged=0;rolling=false;rightTime=0;
        }
        if(drawPairs) return matchDraws(shot,camera,renderer,cfg,base,now);
        const Request* best=nullptr;
        int side=0;
        float score=1.e10f;
        // Only match observed destinations. A newer identical request may
        // refresh animation, but a repeat cannot complete a second pair.
        for(int n=std::max({epoch,delivered,staged,latest-capacity+1});n<=latest;++n) {
            auto& q=requests[n%capacity];
            if(!n || q.number!=n || shot.seq<=q.sent || camera.forward.dot(q.expected)<.99999f) continue;
            for(int i=0;i<2;++i) {
                if(!q.ack[i] || shot.seq>q.ack[i]+5) continue;
                if(i==0 && n<=delivered) continue;
                if(i==1 && n!=staged && n!=delivered) continue;
                V d=camera.pos-q.dest[i];
                float d2=d.dot(d);
                if(nearest<0 || d2<nearest*nearest) nearest=std::sqrt(d2);
                // WH3 can shift both eyes vertically at the camera floor.
                // Permit common height error, but still require a precise
                // measured 3D baseline before accepting the right view.
                float residual=d.x*d.x+d.z*d.z+.0625f*d.y*d.y;
                if(residual<=.0225f*q.baseline.dot(q.baseline) && d2<=score) {score=d2;best=&q;side=i;}
            }
        }
        // A one-frame GPU read can beat the Lua mailbox. Keep the texture in
        // its existing ring slot until the next update, without blocking XR.
        if(!best && waitForReply && now-shot.when<=160) {*waitForReply=true;return false;}
        if(!best || now-shot.when>160) {++rejected;return false;}
        auto& q=*best;
        auto& f=shot.frame;
        f.axes=q.view.axes;f.yaw=q.view.yaw;f.cameraFov=q.view.fov;f.baseFov=q.view.base;
        V baseline=battlefield(base,q.baseline,cfg.sign);
        if(!side) {
            staged=q.number;leftDraw=shot.seq;leftPos=camera.pos;leftForward=camera.forward;leftTime=shot.when;
            // Rolling refresh is safe only for small changes in position.
            // The eye shader compensates orientation from each image's pose.
            V error=rightPos-leftPos-baseline;
            auto& right=renderer.frames[1];
            rolling=cfg.rollingEyes && cfg.reproject && right.valid && rightTime && shot.when-rightTime<=55 &&
                f.width==right.width && f.height==right.height && f.cameraFov==right.cameraFov &&
                yawBasis(f.axes,f.yaw-right.yaw).forward.dot(right.axes.forward)>.996f &&
                error.dot(error)<.0064f*baseline.dot(baseline);
            if(rolling) {
                std::swap(f,renderer.frames[0]);
                ++rolled;++updates;return true;
            }
            std::swap(f,left);
            return false;
        }
        V delta=camera.pos-leftPos;
        V error=delta-baseline;
        const bool repeat=q.number==delivered;
        if(repeat && (!cfg.rollingEyes || staged || !renderer.frames[1].valid || shot.when-leftTime>55)) return false;
        auto& first=rolling || repeat?renderer.frames[0]:left;
        if(!first.valid || shot.seq<=leftDraw || shot.when-leftTime>90 || now-leftTime>180 || f.width!=first.width || f.height!=first.height ||
           leftForward.dot(camera.forward)<.999999f || error.dot(error)>.0225f*baseline.dot(baseline)) {
            ++invalidPair;return false;
        }
        if(!repeat && !rolling) std::swap(renderer.frames[0],left);
        std::swap(renderer.frames[1],f);
        rightPos=camera.pos;rightTime=shot.when;
        ++updates;spacing=std::sqrt(delta.dot(delta));
        if(!repeat) {
            delivered=q.number;staged=0;completed=now;++pairs;
            rolling=false;
        }
        return true;
    }
    bool update(Renderer& renderer,SceneView& view,ID3D11Texture2D* image,const Settings& cfg,V base,ULONGLONG now,
                ID3D11ShaderResourceView* depth=nullptr) {
        bool published=false;
        auto consume=[&](int seq,const SceneView::Camera& camera,bool secondTry=false) {
            if(seq<=0) return;
            auto& shot=ring[seq%SceneView::eyeLag];
            if(shot.seq!=seq) return;
            if(seq==view.seq-1) ++early;
            bool wait=false;
            int before=staged;
            bool changed=resolve(shot,camera,renderer,cfg,base,now,
                !secondTry && seq==view.seq-1?&wait:nullptr,secondTry);
            if(wait) {deferredSeq=seq;deferred=camera;return;}
            if(secondTry) {++retried;if(changed || staged!=before) ++recovered;}
            published|=changed;
            shot.seq=0;
        };
        int previous=updates;
        if(deferredSeq) {
            consume(deferredSeq,deferred,true);
            deferredSeq=0;
        }
        consume(view.backlogSeq,view.backlog);
        consume(view.drawnSeq,view.drawn);
        // Two captures may complete together but still count as one refresh.
        if(published) updates=previous+1;
        // Split the two full-resolution filter passes across frames when
        // moving quickly. prepare() caches this until that exact texture changes.
        if(!published && staged && !rolling && cfg.clean && left.valid && left.filteredAt!=cfg.sharp)
            renderer.prepare(left,cfg.sharp);
        auto& slot=ring[view.seq%SceneView::eyeLag];
        slot.seq=0;
        bool measuredFrame=view.seq && view.samples[view.seq%SceneView::slots].sequence==view.seq;
        // The current ring entry is free after consume(). Even an unmatched
        // camera has a usable HUD. Do not admit it to the stereo matcher.
        if(measuredFrame || cfg.liveHud) renderer.copyFrame(slot.frame,image,{});
        if(measuredFrame) {
            slot.seq=view.seq;slot.when=now;
            if(cfg.syncEyes && depth) renderer.storeDepth(slot.frame,depth,cfg.flipDepth);
        }
        if(cfg.liveHud) {
            renderer.liveImage=slot.frame.view;
            ++renderer.liveFrames;
        }
        if(rateStart && now-rateStart>=1000) {
            rate=(pairs-counted)*1000.f/(now-rateStart);
            refresh=(updates-seen)*1000.f/(now-rateStart);
            rateStart=now;counted=pairs;seen=updates;
        }
        return published;
    }
};
}
