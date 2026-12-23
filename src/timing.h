#pragma once
#include "camera.h"
#include <chrono>

namespace bvr {
// Compare completed XR submissions, camera replies and direction changes.
// Sample at the bridge boundaries, with no per-frame file logging.
struct MotionTiming {
    using Clock=std::chrono::steady_clock;
    using Stamp=Clock::time_point;
    Stamp start{},last{};
    struct Window {
        int sceneSamples=0,sceneTurns=0,sceneFrames=0;
        int frames=0,replies=0,samples=0,moves=0,turns=0,heads=0;
        double peak=0,seconds=0,blocked=0,age=0,period=0;
        double outside=0,setup=0,submit=0,mailbox=0,input=0,images=0;
        int longGaps=0,sent=0,skipped=0,behind=0,processed=0,ticks=0,misses=0,extra=0;
        double average(double total) const {return frames?total/frames:0;}
        double rate(int count) const {return seconds>0 ? count/seconds : 0;}
    } current,latest;
    V previousHead{},previousGame{},previousRender{};
    bool started=false;
    int lastProcessed=0,lastTicks=0,lastMisses=0,lastExtra=0;
    // Add the elapsed time of one part of the setup to its total.
    struct Lap {
        double& total;
        Stamp from=Clock::now();
        ~Lap() {total+=std::chrono::duration<double,std::milli>(Clock::now()-from).count();}
    };
    static bool changed(V& previous,V next) {
        V delta=next-previous;
        // Chord length for 0.005 degrees of yaw/pitch, above text rounding.
        bool turn=previous.dot(previous)>.9f && delta.dot(delta)>7.61544e-9f;
        previous=next;
        return turn;
    }
    void scene(V direction,bool used) {
        bool valid=direction.dot(direction)>.99f;
        if(started && used) ++current.sceneFrames;
        if(valid) {
            bool turn=changed(previousRender,direction);
            if(started) {
                ++current.sceneSamples;
                if(turn) ++current.sceneTurns;
            }
        } else previousRender={};
    }
    void publish() {if(started) ++current.sent;}
    void reply(V observed,int moved,int skipped=0,int behind=0,int processed=0,int ticks=0,int misses=0,int extra=0) {
        if(ticks) {
            if(started && lastTicks && ticks>=lastTicks && misses>=lastMisses) {
                current.ticks+=ticks-lastTicks;
                current.misses+=misses-lastMisses;
                if(extra>=lastExtra) current.extra+=extra-lastExtra;
            }
            lastTicks=ticks;lastMisses=misses;lastExtra=extra;
        }
        if(processed) {
            if(started && lastProcessed && processed>=lastProcessed)
                current.processed+=processed-lastProcessed;
            lastProcessed=processed;
        }
        if(!started) return;
        ++current.replies;
        current.skipped+=skipped;current.behind+=behind;
        if(moved<0) return;
        ++current.samples;
        current.moves+=moved;
        if(changed(previousGame,observed)) ++current.turns;
    }
    bool frame(V head,Stamp now=Clock::now(),double blocked=0,double age=0,double period=0,
               Stamp entered={},Stamp rendering={}) {
        if(!started) {
            started=true;start=last=now;previousHead=head;
            return false;
        }
        auto ms=[](Stamp a,Stamp b){return std::chrono::duration<double,std::milli>(a-b).count();};
        double gap=ms(now,last);
        current.peak=std::max(current.peak,gap);
        if(gap>25.0) ++current.longGaps;
        if(entered>=last && rendering>=entered && rendering<=now) {
            current.outside+=ms(entered,last);
            current.setup+=std::max(0.0,ms(rendering,entered)-blocked);
            current.submit+=ms(now,rendering);
        }
        last=now;
        ++current.frames;
        current.blocked+=blocked;current.age+=age;current.period+=period;
        if(changed(previousHead,head)) ++current.heads;
        current.seconds=std::chrono::duration<double>(now-start).count();
        return finish(5);
    }
    bool finish(double minimum) {
        if(current.seconds<minimum) return false;
        latest=current;current={};start=last;
        return true;
    }
};
}
