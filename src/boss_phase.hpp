// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "lib/run-join/encounter-start/start_core.hpp"
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <ostream>
#include <span>

namespace standalone::boss_phase {
using Id=std::uint64_t;
using encounter_start::Sid;
constexpr Id Command=Sid("nr-boss-phase");
struct Definition {
    Id room,main,carried;
    const char* name;
};
inline constexpr Definition Split{Sid("t2r-ratking-fight"),Sid("npc-ratking-bloater-1"),Sid("npc-superstalker-3"),"ratking"};
inline constexpr Definition Garage{Sid("t2r-courthouse-carpark"),Sid("npc-infected-bloater-king-carpark-1"),0,"courthouse"};
enum class Step : unsigned {
    Total,Main,Carried,MainRead,CarriedRead,Listener,Thresholds,Released,
    Compare,Claim,Sent,Received,Protected,Entered,Restored,Clamped,Poll,LiveHealth
};
// Only Poll may request a readback. Compare always returns zero or a factor.
inline constexpr unsigned ReadHealth=9;
struct Attempt {
    Id host{},guest{},start{},ticket{},room{};
    bool operator==(const Attempt&)const=default;
    explicit operator bool()const{return host&&guest&&host!=guest&&start&&ticket&&room;}
};
struct Life {
    Id slot{},generation{};
    bool operator==(const Life&)const=default;
    explicit operator bool()const{return slot&&generation;}
};
struct Bodies {
    Life main{},carried{};
    int mode{-1},otherMode{-1};
};
struct Health {
    Life life{};
    Id maximum{},current{};
    float observedMax{},observedHp{};
    bool verified{},recovered{};
};
struct Sample {
    Id tick{},state{},listener{};
    float main{},other{};
    int mode{-1},otherMode{-1};
};
inline float Real(Id word){return std::bit_cast<float>(std::uint32_t(word));}
inline bool Valid(float hp){return std::isfinite(hp)&&hp>=0&&hp<2147483648.f;}
struct Transition {
    Sample before{},after{},entered{},restored{};
    Id sent{},received{};
};
struct Record {
    Attempt key{};
    unsigned factor{},changes{},blocked{},claimed{};
    Health main{},carried{};
    Id listener{},released{};
    bool local{},needsSetup{};
    float second{},third{};
    Sample firstBlocked{},last{};
    const char* reason{"waiting for setup"};
    std::array<Transition,2> events{};
};
inline bool Ready(bool same,bool main,bool carried,bool listener,bool released){
    return same&&main&&carried&&listener&&released;
}
// Called under the existing boss lock. The stock VM still owns the comparison,
// broadcast, protection, state change and both Courthouse clamps.
class Gate {
    Record r_{},previous_{};
    Life first_{},second_{};
    unsigned pending_{};
    Id total_{};
    Health priorCarried_{};
    void Clear(){
        if(r_.key.room)previous_=r_;
        r_={};first_={};second_={};pending_=0;total_=0;priorCarried_={};
    }
    void Bind(Attempt key,Bodies b){
        if(key!=r_.key){
            const bool fresh=r_.key.room==key.room&&(r_.factor>1||r_.needsSetup);
            Clear();r_.key=key;r_.needsSetup=fresh;
        }
        if((first_&&b.main&&first_!=b.main)||(second_&&b.carried&&second_!=b.carried)){
            // Wait for fresh setup on a replacement even if the settings
            // lease has expired. Its setup chooses its own multiplier.
            const auto changes=r_.changes;
            const bool scaled=r_.factor>1||r_.needsSetup;
            const auto carried=r_.carried.verified?r_.carried:priorCarried_;
            Clear();r_.key=key;r_.needsSetup=scaled;r_.changes=changes+1;
            if(carried.verified&&(!b.carried||carried.life==b.carried))priorCarried_=carried;
        }
        if(b.main)first_=b.main;
        if(b.carried)second_=b.carried;
    }
    static void Verify(Health& h,Life who,std::span<const Id> a){
        if(!who||who!=h.life||!h.maximum||h.verified||a[0]!=h.maximum||a[1]!=h.current)return;
        const auto maximum=Real(a[2]),hp=Real(a[3]);
        if(!Valid(maximum)||!Valid(hp))return;
        h.observedMax=maximum;h.observedHp=hp;
        h.verified=maximum==float(h.maximum)&&hp==float(h.current);
    }
    static void Recover(Health& h,Id maximum,Id current){
        if(h.verified)return;
        const float observed=Real(maximum),hp=Real(current);
        if(!Valid(observed)||!Valid(hp))return;
        h.observedMax=observed;h.observedHp=hp;
        // Damage may have landed since the setter. A missing body's zero
        // cannot establish that its scaled health was ever present.
        h.recovered=h.verified=observed==float(h.maximum)&&hp>0&&hp<=float(h.current);
    }
    unsigned Block(const char* why){
        if(!r_.blocked++)r_.firstBlocked=r_.last;
        r_.reason=why;pending_=0;return 0;
    }
public:
    void Reset(){Clear();}
    const Record& Current()const{return r_;}
    const Record& Latest()const{return r_.key.room?r_:previous_;}
    // Args exclude the command, room and step. Only a setup action can
    // latch a factor. A poll during loading cannot choose the fight's scale.
    unsigned Event(Attempt key,Bodies b,unsigned setting,Step step,std::span<const Id> a,Id now,Id departed=0){
        const bool split=key.room==Split.room;
        if(!split&&key.room!=Garage.room)return 0;
        const bool setup=step==Step::Total||step==Step::Main||step==Step::Carried;
        if(!key){
            const bool here=r_.key.room==key.room;
            if(here&&departed&&departed==r_.key.ticket&&(r_.factor||r_.needsSetup)){
                // Finish this opening, including any outstanding setter and
                // readback. Bind retires the total and factor together on
                // replacement. A fresh local opening then starts at stock.
                key=r_.key;setting=1;
            }else if(here&&(r_.factor>1||r_.needsSetup)){
                return step==Step::Total?1:Block("unconfirmed departure");
            }else{
                if(step==Step::Claim&&pending_&&r_.key.room!=key.room)return Block("room changed before dispatch");
                if(setup)return step==Step::Carried?0:1;
                return setting==1&&(step==Step::Poll||step==Step::Compare||step==Step::Claim);
            }
        }
        if(step==Step::Claim&&pending_&&r_.key!=key)return Block("attempt changed before dispatch");
        Bind(key,b);
        if(departed)r_.local=true;
        if(setup){
            if(a.size()!=3)return 0;
            // Courthouse A15 owns the choice. A16 can only spend that
            // body's computed total, never choose a new factor or scale it again.
            if(!split&&step==Step::Main&&(!total_||a[1]!=total_||a[2]!=total_))
                return Block("missing or changed setup total");
            if(departed&&step==Step::Carried&&!r_.factor)return Block("missing main setup");
            if(!r_.factor)r_.factor=a[0]==4&&setting>=1&&setting<=8?setting:1;
            r_.needsSetup=false;
            const unsigned f=r_.factor;
            if(step==Step::Total){
                if(a[1]&&a[1]<=0x7fffffffU/f)total_=a[1]*f;
                return f;
            }
            const bool carried=step==Step::Carried;
            if(carried&&f==1)return 0;
            // A single missed lookup in A16 cannot erase the A15 identity.
            // Readback and both clamps still require a fresh matching body.
            const Life life=carried?b.carried:first_;
            auto& h=carried?r_.carried:r_.main;
            if((f>1||!split)&&h.maximum)return 0; // a missed lookup must not repeat a write
            if(carried){
                const float maximum=Real(a[1]),hp=Real(a[2]);
                if(!life||!Valid(maximum*f)||!Valid(hp)||maximum<1||hp<=0||hp>maximum)return 0;
                // Replacing just the main body must not multiply an already
                // scaled passenger or restore its wounds. Require a new
                // same-life reading before accepting that setup again.
                if(priorCarried_.verified&&priorCarried_.life==life&&maximum==float(priorCarried_.maximum)){
                    h=priorCarried_;h.observedMax=maximum;h.observedHp=hp;return 0;
                }
                const Id scaled=Id(hp*f);
                h={life,Id(maximum*f),scaled?scaled:1};
            }else{
                const unsigned scale=split?f:1; // garage total already includes f
                if(!a[2]||a[2]>a[1]||a[1]>0x7fffffffU/scale)return 1;
                h={life,a[1]*scale,a[2]*scale};
            }
            return carried||split?f:1;
        }
        if(step==Step::MainRead||step==Step::CarriedRead){
            if(a.size()==4){
                if(step==Step::MainRead)Verify(r_.main,b.main,a);
                else Verify(r_.carried,b.carried,a);
            }
            return 0;
        }
        // The one-shot actions record what the script did even if a lookup
        // missed a previously bound body. Bind retires these observations on
        // any change. Both live identities are mandatory at poll and claim.
        const bool bound=first_&&(!split||(second_&&first_.slot!=second_.slot));
        const bool same=bound&&b.main==first_&&(!split||b.carried==second_);
        const bool stock=!r_.needsSetup&&(r_.factor?r_.factor:setting)==1;
        if(step==Step::Listener&&split&&bound&&a.size()==1&&
           (a[0]==Sid("wait-enable")||a[0]==Sid("check-split")))r_.listener=a[0];
        if(step==Step::Thresholds&&!split&&bound&&a.size()==2){
            const float two=Real(a[0]),three=Real(a[1]);
            if(Valid(two)&&Valid(three)&&three>0&&two>three&&two<float(r_.main.maximum)){
                r_.second=two;r_.third=three;
            }
        }
        if(step==Step::Released&&bound&&a.size()==1&&a[0]==(split?Sid("setup-split"):Sid("phase-one")))r_.released=now;
        if(step==Step::Poll||step==Step::LiveHealth){
            const bool pending=same&&r_.factor>1&&r_.main.life==b.main&&r_.main.maximum&&
                (!split||(r_.carried.life==b.carried&&r_.carried.maximum))&&
                (!r_.main.verified||(split&&!r_.carried.verified));
            pending_=0;
            if(step==Step::LiveHealth){
                if(!pending||a.size()!=(split?4u:2u))return 0;
                Recover(r_.main,a[0],a[1]);
                if(split)Recover(r_.carried,a[2],a[3]);
                return 1;
            }
            if(pending&&a.size()==4)return ReadHealth;
            step=Step::Compare;
        }
        if(step==Step::Claim){
            if(!pending_||(!a.empty()&&pending_!=a[0])||(!stock&&!same))return Block("changed before dispatch");
            const unsigned index=pending_-1;pending_=0;
            if(!stock&&(r_.claimed&(1u<<index)))return Block("already dispatched");
            r_.claimed|=1u<<index;r_.events[index].before=r_.last;r_.reason="dispatched";return 1;
        }
        if(step==Step::Sent){if(r_.claimed&1)r_.events[0].sent=now;return 0;}
        if(step==Step::Received){if(r_.claimed&1)r_.events[0].received=now;return 0;}
        if(a.size()!=4)return 0;
        const float hp=Real(a[0]),other=Real(a[1]);
        const Sample s{now,a[2],a[3],Valid(hp)?hp:-1.f,Valid(other)?other:-1.f,b.mode,b.otherMode};
        const unsigned index=!split&&a[3]==2?1u:0u;
        auto& event=r_.events[index];
        if(step==Step::Compare){
            r_.last=s;pending_=0;
            const bool main=r_.main.verified&&r_.main.life==b.main;
            const bool carried=!split||(r_.carried.verified&&r_.carried.life==b.carried);
            const bool listener=split?r_.listener&&r_.listener==s.listener:
                r_.second>0&&r_.third>0&&other==(index?r_.third:r_.second);
            const bool released=r_.released&&s.state==(split?Sid("setup-split"):index?Sid("phase-two"):Sid("phase-one"));
            if(!stock){
                if(!Ready(same,main,carried,listener,released))
                    return Block(!same?"body missing":!main?"main health":!carried?"carried health":
                                 !listener?"listener or thresholds":"opening or phase");
                if(!r_.factor||!Valid(hp)||hp<=0||hp>float(r_.main.maximum)||!Valid(other)||
                   (split&&other>float(r_.carried.maximum)))return Block("invalid health");
                if(r_.claimed&(1u<<index))return Block("already dispatched");
                if(index&&!(r_.claimed&1))return Block("first phase missing");
            }
            pending_=index+1;r_.reason=stock?"stock":"ready";return stock?1:r_.factor;
        }
        if(r_.claimed&(1u<<index)){
            if(step==Step::Protected||step==Step::Clamped)event.after=s;
            if(step==Step::Entered&&!event.entered.tick)event.entered=s;
            if(step==Step::Restored)event.restored=s;
        }
        return 0;
    }
};
inline void Write(std::ostream& out,const Record& r){
    if(!r.key.room){out<<"null";return;}
    auto hp=[&](const Health& h){
        out<<"{\"generation\":"<<h.life.generation<<",\"expected\":["<<h.maximum<<','<<h.current
           <<"],\"readback\":["<<h.observedMax<<','<<h.observedHp<<"],\"verified\":"<<h.verified<<",\"recovered\":"<<h.recovered<<'}';
    };
    auto sample=[&](const Sample& s){
        if(!s.tick){out<<"null";return;}
        out<<"{\"tick\":"<<s.tick<<",\"state\":"<<s.state<<",\"listenerOrPhase\":"<<s.listener
           <<",\"mainHp\":"<<s.main<<(r.key.room==Split.room?",\"carriedHp\":":",\"threshold\":")<<s.other<<",\"mode\":"<<s.mode<<",\"carriedMode\":"<<s.otherMode<<'}';
    };
    out<<"{\"room\":\""<<(r.key.room==Split.room?Split.name:Garage.name)<<"\",\"hostBoot\":"<<r.key.host
       <<",\"guestBoot\":"<<r.key.guest<<",\"start\":"<<r.key.start<<",\"attempt\":"<<r.key.ticket
       <<",\"factor\":"<<r.factor<<",\"local\":"<<r.local<<",\"claimed\":"<<r.claimed<<",\"replacements\":"<<r.changes<<",\"blocked\":"<<r.blocked
       <<",\"reason\":\""<<r.reason<<"\",\"listener\":"<<r.listener<<",\"released\":"<<r.released<<",\"main\":";
    hp(r.main);out<<",\"carried\":";hp(r.carried);
    out<<",\"thresholds\":["<<r.second<<','<<r.third<<"],\"firstBlocked\":";sample(r.firstBlocked);
    out<<",\"last\":";sample(r.last);out<<",\"transitions\":[";
    bool first=true;
    for(const auto& t:r.events){
        if(!first)out<<',';first=false;
        out<<"{\"before\":";sample(t.before);out<<",\"sent\":"<<t.sent<<",\"received\":"<<t.received
           <<",\"after\":";sample(t.after);out<<",\"entered\":";sample(t.entered);
        out<<",\"restored\":";sample(t.restored);out<<'}';
    }
    out<<"]}";
}
}
