#pragma once
#include "camera.h"
#include <filesystem>
#include <cstdarg>
#include <cstring>
#include <share.h>

namespace bvr {
namespace fs = std::filesystem;
struct CardAction {
    int serial=0;
    float x=-1,y=-1;
    int slot=0,token=0;
    void set(float u=-1,float v=-1) {++serial;x=u;y=v;slot=token=0;}
    // Positive slots request a spell or unit ability, zero is a mouse double-click or reset.
    void tap(Pointer p,TouchTaps::Result kind) {
        set(p.x,p.y);slot=kind==TouchTaps::Next?-2:-1;
    }
    void shoulder() {set();slot=-3;}
    void control() {set();slot=-4;}   // Take or leave the selected unit
    void adopt() {set();slot=-5;}     // It was taken with the keyboard
    void spell(int index,int revision) {set();slot=index;token=revision;}
};
// pose.txt is a latest-value mailbox. Lua can skip a pose or answer an
// older one while a newer one is in flight. Keep metadata for every possible
// reply until it is acknowledged or superseded, without queuing old movement.
struct PosePipeline {
    static constexpr int capacity=8;
    struct Ticket {
        CaptureHistory::Stamp view{};
        ULONGLONG sent=0;
        int action=0;
    };
    Ticket tickets[capacity]{};
    int accepted=0,latest=0,actionDone=0;
    ULONGLONG progress=0;
    bool waiting() const {return latest>accepted;}
    ULONGLONG stalled(ULONGLONG now) const {return waiting()?now-progress:0;}
    void discard(int sequence) {accepted=latest=sequence;}
    bool canSend(const Settings& s) const {
        if(!waiting()) return true;
        // Keep the first packet for a card/spell action until Lua sees it.
        return (s.paired() || (s.poseStream && s.delay==0 && s.shared())) && !s.overview && !s.tactical &&
               latest-accepted<capacity && tickets[latest%capacity].action==actionDone;
    }
    void publish(int sequence,Ticket ticket) {
        if(!waiting()) progress=ticket.sent;
        latest=sequence;
        tickets[latest%capacity]=ticket;
    }
    const Ticket* acknowledge(int sequence,ULONGLONG now) {
        if(sequence<=accepted || sequence>latest) return nullptr;
        accepted=sequence;
        progress=now;
        const auto& ticket=tickets[sequence%capacity];
        actionDone=ticket.action;
        return &ticket;
    }
};
// The controllers while one unit is under control. The script hands them to the
// third-person mod in place of the keyboard and mouse.
struct UnitDrive {
    enum Button {Attack=1,Mode=2,Jump=4,Sprint=8,Block=16,Lock=32,View=64,Fly=128};
    bool on=false,heavy=false;
    int buttons=0,swings=0,pick=0,cast=0,place=0;
    float x=0,y=0,zoom=0,yaw=0;
    V hand{},point{0,0,1};
    int print(char* out,size_t room,int seq) const {
        const V p=point.unit();
        return snprintf(out,room," U %d %.2f %.2f %.2f %.4f %.3f %.3f %.3f %.4f %.4f %.4f %d %d %d %d %d %d\n",
            buttons,x,y,zoom,yaw,hand.x,hand.y,hand.z,p.x,p.y,p.z,swings,int(heavy),pick,cast,place,seq);
    }
};
struct UnitState {
    enum Flag {First=1,Ranged=2,Armed=4,Blocking=8,Single=16,Locked=32,Sprinting=64,CanJump=128,AbilityReady=256};
    bool on=false;
    int flags=0,health=0,stamina=0,ammo=-1,hits=0,hurts=0,slot=0;
    float reach=0;
    char ability[48]{};
    bool has(Flag f) const {return (flags&f)!=0;}
    bool parse(const char* text) {
        UnitState s;
        if(sscanf_s(text," UNIT %d %d %d %d %d %d %d %f %47s",&s.flags,&s.health,&s.stamina,&s.ammo,&s.hits,&s.hurts,
                    &s.slot,&s.reach,s.ability,unsigned(sizeof s.ability))!=9) return false;
        if(s.health<0 || s.health>100 || s.stamina<0 || s.stamina>100 || s.ammo<-1 || s.ammo>100 ||
           !(s.reach>=0 && s.reach<=1000)) return false;
        for(char& c:s.ability) if(c=='_') c=' ';
        s.on=true;*this=s;return true;
    }
};
struct Link {
    fs::path folder;
    UnitDrive drive;
    int id=0,seq=0;
    ULONGLONG sent=0;
    char line[512]{};
    DWORD pending=0;
    // Opening a file every frame lets antivirus and the file system stall the
    // game's render thread. Hold both mailboxes and the log open instead. One
    // fixed-size write replaces the whole packet, so Lua cannot see half of it.
    bool direct=true,proved=false;
    HANDLE poseFile=INVALID_HANDLE_VALUE,replyFile=INVALID_HANDLE_VALUE;
    ULONGLONG replySince=0;
    mutable FILE* logFile=nullptr;
    Link()=default;
    Link(const Link&)=delete;
    ~Link() {closeFiles();if(logFile) fclose(logFile);}
    static void shut(HANDLE& file) {
        if(file!=INVALID_HANDLE_VALUE) CloseHandle(file);
        file=INVALID_HANDLE_VALUE;
    }
    void closeFiles() {shut(poseFile);shut(replyFile);}
    struct EyeRecord {int rig=0,side=0;V pos{};};
    struct Reply {EyeRecord current{},prior{},older{},oldest{};int status=0,number=0,processed=0,ticks=0,misses=0,extra=0; float error=-1,dot=-1;SpellMap spells,abilities;UnitInfo info,tip;float barFade=1;bool menu=false;UnitState unit;int ui=-1,groups=-1;bool groupsRead=false,chosen=false;Radar radar;int followId=0,followState=0,click=0,result=0;float terrain=0;HudRects panels{};CardRect bar{},army{};V observed{},base{},destination{};bool hasDestination=false;int moved=-1;
        // Campaign map: height above which the camera started, its lowest
        // height here, and the places of the interface.
        bool campaign=false,flat=false,hasHeight=false,hasHud=false;
        float height=0,floor=0;
        HudRegions hud;
    };
    // Campaign: the camera of the last image that was recognised.
    EyeRecord drawn{};
    void log(const char* fmt,...) const {
        if(folder.empty()) return;
        // Lua appends to the same log, so never deny other writers.
        if(!logFile) logFile=_wfsopen((folder/L"session.log").c_str(),L"a",_SH_DENYNO);
        FILE* f=logFile;
        if(!f) return;
        fprintf(f,"%llu  ",GetTickCount64());
        va_list args;
        va_start(args,fmt);vfprintf(f,fmt,args);va_end(args);
        fputc('\n',f);fflush(f);
    }
    void flush() {
        if(!pending) return;
        auto path=folder/L"pose.txt";
        if(direct) {
            if(poseFile==INVALID_HANDLE_VALUE) {
                poseFile=CreateFileW(path.c_str(),GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,
                                     nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
                if(poseFile==INVALID_HANDLE_VALUE) {
                    DWORD err=GetLastError();
                    if(err==ERROR_SHARING_VIOLATION||err==ERROR_LOCK_VIOLATION) return;
                    throw std::runtime_error("Cannot write BattlefieldVR/pose.txt, Windows error "+std::to_string(err));
                }
            }
            char packet[sizeof line-1];
            memset(packet,' ',sizeof packet);
            memcpy(packet,line,pending-1);
            packet[sizeof packet-1]='\n';
            OVERLAPPED start{};DWORD written=0;
            if(WriteFile(poseFile,packet,sizeof packet,&written,&start) && written==sizeof packet) pending=0;
            else shut(poseFile);
            return;
        }
        // Do not let a Lua tick read a truncated or partially written pose.
        HANDLE file=CreateFileW(path.c_str(),GENERIC_WRITE,FILE_SHARE_DELETE,
                                nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(file==INVALID_HANDLE_VALUE) {
            DWORD err=GetLastError();
            if(err==ERROR_SHARING_VIOLATION||err==ERROR_LOCK_VIOLATION) return;
            throw std::runtime_error("Cannot write BattlefieldVR/pose.txt, Windows error "+std::to_string(err));
        }
        DWORD written=0;
        BOOL ok=WriteFile(file,line,pending,&written,nullptr);
        CloseHandle(file);
        if(ok&&written==pending) pending=0;
    }
    void send(int mode,Pose p={},Settings s={},CardAction action={},Pointer pointer={},float terrainAspect=0,V baseline={},int epoch=0) {
        auto pos=p.pos,dir=p.axes.forward;
        ++seq;
        char probe[64]{};
        if(s.campaign) {
            if(mode==2) snprintf(probe,sizeof probe," %d %d %.6f",drawn.rig,drawn.side,drawn.pos.y);
        } else if(terrainAspect>0 && !s.overview && s.controls.laser.range==3 &&
           pointer.x>=0 && pointer.x<1 && pointer.y>=0 && pointer.y<1) {
            // Camera-local right and up slopes per metre of forward travel.
            float slope=halfTan(s.fov)/(s.vertical?1.f:terrainAspect);
            int bytes=snprintf(probe,sizeof probe," %.6f %.6f %d",
                               (2*pointer.x-1)*slope*terrainAspect,(1-2*pointer.y)*slope,s.scale);
            if(bytes<=0 || bytes>=sizeof probe) probe[0]=0;
        }
        auto& boxes=s.controls.hud;
        char layout[128]{};
        if(mode==2) {
            // Extra fields precede the legacy card offsets and the camera tag.
            snprintf(layout,sizeof layout," %d %d %d %d %d %d %d %d %d %d %d %d %d %d 43",
                boxes[0].scale,boxes[1].x,boxes[1].y,boxes[1].scale,
                boxes[2].x,boxes[2].y,boxes[2].scale,boxes[3].x,boxes[3].y,boxes[3].scale,
                boxes[4].x,boxes[4].y,boxes[5].x,boxes[5].y);
        }
        char stereo[72]{};
        if(epoch && s.paired())
            snprintf(stereo,sizeof stereo," %.6f %.6f %.6f %d",baseline.x,baseline.y,baseline.z,epoch);
        int n=snprintf(line,sizeof line,"BVR1 %d %d %d %.6f %.6f %.6f %.7f %.7f %.7f %d %d %d %.7f %.7f %.5f %.5f %d %d %d %d %d %d %d%s%s %d %d %d%s %d %d\n",
                       id,seq,mode,pos.x,pos.y,pos.z,dir.x,dir.y,dir.z,s.fov,s.sign,
                       action.serial,action.x,action.y,pointer.x,pointer.y,int(s.overview),
                       s.barLift,int(std::round(s.hudInset*1000)),s.controls.fadeBar?s.idleAlpha:100,s.groundClearance,action.slot,action.token,probe,layout,boxes[0].x,boxes[0].y,int(s.tactical),stereo,*stereo?(s.eyeClock?(s.freeEyes?15:14):13):s.paired()?12:s.activeBlend?100+s.activeBlend:11,seq);
        // Lua keeps only the unit's own part back when it reads the pose.
        if(n>0 && drive.on && mode==2 && !s.campaign) {
            char part[160];
            const int extra=drive.print(part,sizeof part,seq);
            if(extra>0 && extra<int(sizeof part) && n-1+extra<int(sizeof line)) {memcpy(line+n-1,part,extra+1);n+=extra-1;}
        }
        if(n<=0||n>=sizeof line) throw std::runtime_error("Camera packet too large");
        pending=DWORD(n);
        sent=GetTickCount64();
        flush();
    }
    void connect() {
        // Keep session numbers exact even in Lua builds using single-precision numbers.
        id=int((GetTickCount64() ^ (GetCurrentProcessId()*7919u))&0xffffff)+1;
        seq=0;proved=false;
        closeFiles();
        send(1);
    }
    Reply receive(int first=0) {
        const auto now=GetTickCount64();
        // If this build of the game cannot share an open pose file, the very
        // first handshake fails. Return to one exclusive open per packet.
        if(direct && !proved && seq==1 && !pending && now-sent>700) {
            direct=false;closeFiles();pending=DWORD(strlen(line));
            log("Mailbox sharing unavailable. Opening pose.txt per packet");
        }
        flush();
        if(pending) return {};
        // Lua must be free to replace the reply while this handle is open.
        if(replyFile==INVALID_HANDLE_VALUE) {
            replyFile=CreateFileW((folder/L"reply.txt").c_str(),GENERIC_READ,
                FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
            if(replyFile==INVALID_HANDLE_VALUE) return {};
            replySince=now;
        }
        char reply[2048]{};
        DWORD n=0;
        OVERLAPPED start{};
        BOOL ok=ReadFile(replyFile,reply,sizeof(reply)-1,&n,&start);
        // Reopen now and then while idle in case the file itself was replaced.
        // Without sharing, hold this file no longer than the read itself.
        if(!direct || now-replySince>250) shut(replyFile);
        if(!ok||!n||reply[n-1]!='\n') return {};
        Reply r;
        int session=0,number=0,tail=0;
        if(sscanf_s(reply,"BVR1 %d %d %d %f %f %d",&session,&number,&r.status,&r.error,&r.dot,&tail)==6 &&
           session==id && number>=(first?first:seq) && number<=seq && tail==number) {
            r.number=number;
            proved=true;replySince=now;
            if(auto data=strstr(reply," V ")) {
                V v;int moved;
                if(sscanf_s(data," V %f %f %f %d",&v.x,&v.y,&v.z,&moved)==4 &&
                   (moved==0 || moved==1) && std::abs(v.dot(v)-1)<.001f) {
                    r.observed=v;r.moved=moved;
                }
            }
            if(auto data=strstr(reply," EYE ")) {
                V& p=r.destination;
                r.hasDestination=sscanf_s(data," EYE %f %f %f",&p.x,&p.y,&p.z)==3 && p.dot(p)<1.e10f;
            }
            if(auto data=strstr(reply," RIG ")) {
                auto& c=r.current;
                if(r.hasDestination && sscanf_s(data," RIG %d %d",&c.rig,&c.side)==2) c.pos=r.destination;
                else c={};
            }
            if(auto data=strstr(reply," PRIOR ")) {
                auto& p=r.prior;
                if(sscanf_s(data," PRIOR %d %d %f %f %f",&p.rig,&p.side,&p.pos.x,&p.pos.y,&p.pos.z)!=5) p={};
            }
            if(auto data=strstr(reply," OLDER ")) {
                auto& p=r.older;
                if(sscanf_s(data," OLDER %d %d %f %f %f",&p.rig,&p.side,&p.pos.x,&p.pos.y,&p.pos.z)!=5) p={};
            }
            if(auto data=strstr(reply," OLDEST ")) {
                auto& p=r.oldest;
                if(sscanf_s(data," OLDEST %d %d %f %f %f",&p.rig,&p.side,&p.pos.x,&p.pos.y,&p.pos.z)!=5) p={};
            }
            if(auto data=strstr(reply," F ")) {
                V b{};
                if(sscanf_s(data," F %f %f",&b.x,&b.z)==2 && std::abs(b.dot(b)-1)<.001f) r.base=b.unit();
            }
            if(auto data=strstr(reply," Q ")) {
                int count=0;
                if(sscanf_s(data," Q %d",&count)==1 && count>0 && count<=number) r.processed=count;
            }
            if(auto data=strstr(reply," TICKS ")) {
                int ticks,misses;
                if(sscanf_s(data," TICKS %d %d",&ticks,&misses)==2 && ticks>0 && misses>=0 && misses<=ticks) {
                    r.ticks=ticks;r.misses=misses;
                }
            }
            if(auto data=strstr(reply," EXTRA ")) {
                int n=0;
                if(sscanf_s(data," EXTRA %d",&n)==1 && n>0 && n<=r.ticks) r.extra=n;
            }
            const char* names[]={" B "," P "," W "," D "," U "," N "};
            for(int i=0;i<panelCount;++i) if(auto data=strstr(reply,names[i])) r.panels[i].parse(data);
            // CardRect skips one label character, starting at the R in BAR.
            if(auto data=strstr(reply," BAR ")) r.bar.parse(data+3);
            if(auto data=strstr(reply," A ")) r.army.parse(data);
            if(auto data=strstr(reply," S ")) r.spells.parse(data);
            if(auto data=strstr(reply," L ")) r.abilities.parse(data);
            if(auto data=strstr(reply," I ")) r.info.parse(data);
            if(auto data=strstr(reply," M ")) r.radar.parse(data);
            if(auto data=strstr(reply," H ")) r.tip.parseTip(data);
            r.menu=strstr(reply," GAMEMENU")!=nullptr;
            if(auto data=strstr(reply," UNIT ")) r.unit.parse(data);
            r.campaign=strstr(reply," CAMPAIGN")!=nullptr;
            r.flat=strstr(reply," FLAT")!=nullptr;
            if(auto data=strstr(reply," CAMP "))
                r.hasHeight=sscanf_s(data," CAMP %f %f",&r.height,&r.floor)==2 &&
                    std::abs(r.height)<1000 && std::abs(r.floor)<1000;
            if(auto data=strstr(reply," HUD ")) r.hasHud=r.hud.parse(data);
            if(auto data=strstr(reply," UI ")) {
                int shown=0;
                if(sscanf_s(data," UI %d",&shown)==1 && (shown==0 || shown==1)) r.ui=shown;
            }
            // Which unit groups exist, whether the game showed any so far,
            // and whether units are selected right now.
            if(auto data=strstr(reply," GROUPS ")) {
                int bits,read,any;
                if(sscanf_s(data," GROUPS %d %d %d",&bits,&read,&any)==3 && bits>=0 && bits<512) {
                    r.groups=bits;r.groupsRead=read!=0;r.chosen=any!=0;
                }
            }
            if(auto data=strstr(reply," FADE ")) {
                int percent=100;
                if(sscanf_s(data," FADE %d",&percent)==1 && percent>=0 && percent<=100) r.barFade=percent*.01f;
            }
            if(auto data=strstr(reply," T ")) {
                float distance=0;
                if(sscanf_s(data," T %f",&distance)==1 && distance>=2 && distance<=80) r.terrain=distance;
            }
            if(auto data=strstr(reply," FOLLOW ")) {
                int serial,state;
                if(sscanf_s(data," FOLLOW %d %d",&serial,&state)==2 && serial>0 && state>=-5 && state<=2) {
                    r.followId=serial;r.followState=state;
                }
            }
            if(auto data=strstr(reply," C ")) sscanf_s(data," C %d %d",&r.click,&r.result);
            return r;
        }
        return {};
    }
    void stop() {
        if(id) {
            try {
                send(0);
                // A concurrent script read can briefly own the mailbox.
                for(int retry=0;pending && retry<4;++retry) {Sleep(1);flush();}
            } catch(...) {}
            id=0;
        }
        closeFiles();
    }
};
}
