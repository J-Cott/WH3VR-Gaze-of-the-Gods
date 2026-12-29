#pragma once
#include "camera.h"

namespace bvr {
// A sword in the right hand. Positions are in metres and relative to the head,
// so that walking around the room or leaning is no swing.
struct SwordArm {
    enum Event {Nothing,Light,Heavy};
    static constexpr float reach=.62f;      // From the fist to the part that hits
    // A strike needs this speed and this much travel of the blade.
    static constexpr float fast=2.8f,slow=1.5f,travel=.36f,strike=3.2f;
    V tip{},hand{},fired{};
    XrTime last=0,firedAt=0,poised=0,ready=0,barred=0;
    float speed=0,path=0,peak=0;
    bool spent=false,charged=false,guard=false;
    int strikes=0;
    void lose() {const int n=strikes;*this={};strikes=n;}
    Event update(V fist,V blade,Basis look,XrTime time) {
        const V now=fist+blade*reach;
        const float dt=float(time-last)*1e-9f;
        const bool usable=last && dt>.002f && dt<.12f;
        if(last && dt<=.002f && dt>=0) return Nothing;
        V move{},arm{};
        if(usable) {move=(now-tip)*(1/dt);arm=(fist-hand)*(1/dt);}
        tip=now;hand=fist;last=time;
        // Nobody moves a blade this fast. The tracking has jumped.
        if(!usable || move.dot(move)>30.f*30.f) {speed=path=peak=0;spent=spent && usable;guard=false;poised=barred=0;return Nothing;}
        const float raw=std::sqrt(move.dot(move));
        // One bad sample of the tracking must not count as a blow.
        speed+=(std::min(raw,14.f)-speed)*(1-std::exp(-dt/.018f));
        const float armSpeed=std::sqrt(arm.dot(arm));

        // Drawn back above the shoulder and held for a moment: the next blow
        // is a heavy one. It stays ready while the sword comes down.
        const bool raised=fist.y>-.06f && speed<1.3f;
        if(raised && !guard) {if(!poised) poised=time;} else poised=0;
        if(poised && time-poised>=400000000) {charged=true;ready=time;}
        if(charged && time-ready>900000000) charged=false;

        // Held across the body in front of the face, the sword parries.
        V side{look.right.x,0,look.right.z};
        side=side.dot(side)>.01f?side.unit():V{1,0,0};
        V ahead{look.forward.x,0,look.forward.z};
        ahead=ahead.dot(ahead)>.01f?ahead.unit():V{0,0,-1};
        const float flat=std::abs(blade.dot(side)),front=fist.dot(ahead);
        const bool across=guard?flat>.60f && std::abs(blade.y)<.58f && fist.y>-.42f && front>.12f && speed<2.6f:
                                flat>.80f && std::abs(blade.y)<.38f && fist.y>-.30f && front>.20f && speed<1.0f;
        if(!across) {barred=0;guard=false;}
        else {if(!barred) barred=time;if(time-barred>=90000000) guard=true;}

        if(spent) {
            const float back=raw>.5f?move.dot(fired)/raw:1;
            if(time-firedAt>180000000 && (speed<slow || back<-.25f)) {spent=false;path=peak=0;}
            return Nothing;
        }
        if(speed<slow) {path=peak=0;return Nothing;}
        if(speed<fast && path<=0) return Nothing;
        path+=raw*dt;peak=std::max(peak,speed);
        // The wrist alone can flick a long blade. The fist has to take part.
        if(path<travel || peak<strike || armSpeed<.55f) return Nothing;
        spent=true;firedAt=time;fired=raw>0?move*(1/raw):V{};
        ++strikes;guard=false;barred=poised=0;
        const bool heavy=charged;
        charged=false;path=peak=0;
        return heavy?Heavy:Light;
    }
};
}
