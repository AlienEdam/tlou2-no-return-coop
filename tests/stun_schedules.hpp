// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "../src/stun_follow.hpp"
#include <iostream>
#include <stdexcept>

namespace stun_schedule_tests {
using namespace standalone;
namespace cr=clicker_reaction;
using Id=std::uint64_t;

// Four consecutive passes. Each can carry a repeat, a clear and a lock
// conflict together, or one of the three irreversible interruptions.
struct Event {
    unsigned remaining{},lock{};
    bool clear{},newer{},grab{},end{};
    static constexpr unsigned count=27;
    static Event Decode(unsigned n){
        if(n>=24)return {0,0,false,n==24,n==25,n==26};
        constexpr unsigned times[]{0,40,175,900};
        return {times[n/6],n%3,((n/3)%2)!=0};
    }
};

// Independent millisecond model. Keep the history of signed observations,
// not a simulated controller or ledger. A new call spends one allowance only
// when the target is free, the deadline is live and the call actually runs.
struct Reference {
    std::array<Id,5> ends{1700};
    unsigned used=1,retries{};
    Id first{},firstMs{},last{},lastMs{};
    bool active{},closed{},pending{};
    Id End()const{return *std::min_element(ends.begin(),ends.begin()+used);}
    void Step(Id at,Event e){
        if(e.remaining)ends[used++]=at+e.remaining;
        if(e.clear)active=false;
        pending=false;
        if(closed||e.newer||e.grab||e.end||at>=End()||(!first&&at>1125)){
            active=false;closed=true;return;
        }
        if(e.lock){pending=!first;return;}
        if(!first){first=at;firstMs=End()-at;active=true;return;}
        if(active||(last&&at-last<125))return;
        if(retries==3){closed=true;return;}
        ++retries;last=at;lastMs=End()-at;active=true;
    }
};

// Inject only the try-lock outcome. Every available read and reservation
// goes through the production ledger, including its per-life accounting.
struct Book : cr::Ledger {
    bool contended{};
    Permit FollowCurrent(const cr::Row& r,const cr::Playback& p,Id tick,Id& end,Decision step=Decision::Observe){
        if(!contended)return cr::Ledger::FollowCurrent(r,p,tick,end,step);
        end=r.AllowedEnd(p);
        return Permit::Busy;
    }
};
struct Receiver {
    Book& book;
    cr::Key key{};
    cr::Witness packet{};
    cr::TimerSample timer{};
    cr::Playback play{};
    static constexpr hits::Stamp life{4,10,32,64};
    Id now{},first{},firstMs{},last{},lastMs{};
    unsigned retries{},layers{};
    bool busy{},grab{};
    explicit Receiver(Book& b,unsigned serial):book(b){
        key={{101,202,3,serial},{77,1,9001,9002},1,true};
        packet.symbol=451;packet.onset=900;packet.firstTick=950;packet.firstFrame=17;
        packet.firstPhase=.01f;packet.index=0;packet.candidates=1;packet.generation=12;
        packet.nativeStun=2;packet.leg=packet.firearmWitness=true;packet.window={512,720};
        book.Wound(key,false,32,10,8,{},0,990,true,true);
        book.Settled(key,true,0,false,life);
        book.Peer(key,packet,1000,20);
    }
    static std::int64_t Clock(Id at){return static_cast<std::int64_t>(at)*12884901888LL/10;}
    Id Now()const{return now;}
    Id Frame()const{return now;}
    Id Controller()const{return 7;}
    const char* Blocked()const{return grab?"grab":busy?"guard lock":nullptr;}
    bool Adopt()const{return false;}
    std::optional<cr::TimerSample> Timer(Id ctl)const{
        if(ctl!=Controller())throw std::runtime_error("wrong stun controller");
        return timer;
    }
    bool Shorten(const cr::Playback& p,std::int64_t earlier){
        if(p.nativeDeadline!=timer.deadline||earlier>=timer.deadline||earlier<=timer.clock)
            throw std::runtime_error("wrong timer comparison");
        timer.deadline=earlier;return true;
    }
    void End(const cr::Playback& p){
        if(p.nativeDeadline!=timer.deadline)throw std::runtime_error("lost timer after shortening");
        timer.action=3;timer.deadline=timer.clock;
    }
    template<class Refresh> std::int64_t Issue(bool original,const char*& reason,Refresh refresh){
        const auto w=refresh();
        if(!w.Valid())return 0;
        if(busy||book.contended||grab||timer.Active()||w.flags!=512||original==bool(first))
            throw std::runtime_error("unverified or duplicate stun call");
        if(original){first=now;firstMs=w.milliseconds;}
        else{++retries;last=now;lastMs=w.milliseconds;}
        timer={1,w.flags,Clock(now+w.milliseconds),Clock(now)};
        reason="accepted";
        return timer.deadline;
    }
    template<class Refresh> std::int64_t Reenter(Id,const char*& reason,Refresh refresh){
        return Issue(false,reason,refresh);
    }
    void Step(Id at,Event e){
        now=at;timer.clock=Clock(now);
        grab=e.grab;busy=e.lock==1;book.contended=e.lock==2;
        if(e.clear||timer.clock>=timer.deadline)timer.action=3;
        if(e.remaining||e.end){
            auto repeat=packet;
            if(e.end)repeat.endTick=now;
            else repeat.window.milliseconds=e.remaining+20;
            book.Peer(key,repeat,now,20);
        }
        if(e.newer){auto next=key;++next.serial;book.AppliedHit(next,life);}
        book.Present(key.scope,now,[&](const cr::Row& r,wd::Probe& probe){
            auto p=r.playback;
            cr::ApplyNativeStun(r,p,now,20.f,[]{return cr::ControlRead{cr::Control::Free};},
                [&](auto w){
                    cr::RequestOwnerStun(book,r,p,*this,Controller(),now,w,
                        [&](const char*& reason,auto refresh){return Issue(true,reason,refresh);});
                });
            // One short layer. Its end must not kill a pending first call.
            if(p.state==cr::Presentation::Waiting){++layers;p.state=cr::Presentation::Witness;}
            else p.state=cr::Presentation::Ended;
            cr::FollowStun(book,r,p,*this,probe);
            play=p;return p;
        });
    }
    void Compare(const Reference& expected,unsigned schedule)const{
        const bool live=timer.Active()&&timer.deadline>timer.clock;
        if(first==expected.first&&firstMs==expected.firstMs&&retries==expected.retries&&
           last==expected.last&&lastMs==expected.lastMs&&live==expected.active&&
           (!live||timer.deadline==Clock(expected.End()))&&play.firstPending==expected.pending&&
           play.stunReceipt.tick==first&&play.stunReceipt.requested.milliseconds==firstMs&&layers<=1)return;
        std::cerr<<"schedule "<<schedule<<" tick "<<now<<" first "<<first<<"/"<<expected.first
                 <<" retries "<<retries<<"/"<<expected.retries<<" active "<<live<<"/"<<expected.active
                 <<" pending "<<play.firstPending<<"/"<<expected.pending<<" due "<<timer.deadline
                 <<"/"<<Clock(expected.End())<<" last "<<last<<"/"<<expected.last<<" ms "<<lastMs<<"/"<<expected.lastMs<<"\n";
        throw std::runtime_error("stun schedule diverged from reference");
    }
};
inline void Run(){
    auto book=std::make_unique<Book>();
    constexpr auto n=Event::count;
    unsigned checks{},deferred{},recovered{},tightened{};
    for(unsigned code=0;code<n*n*n*n;++code){
        Receiver receiver(*book,code+1);
        Reference ref;
        auto step=[&](Id at,Event e){
            const auto previous=ref.End();
            const bool waiting=ref.pending,held=ref.active;
            ref.Step(at,e);receiver.Step(at,e);receiver.Compare(ref,code);++checks;
            deferred+=ref.pending;
            recovered+=waiting&&ref.first==at;
            tightened+=held&&ref.active&&!e.clear&&ref.End()<previous;
        };
        unsigned path=code;
        for(Id tick:{1000,1015,1060,1125}){step(tick,Event::Decode(path%n));path/=n;}
        // Unlock, cross admission, clear at and around the retry intervals,
        // and run past every possible end. Terminal events must stay final.
        step(1130,{});
        for(Id tick:{1140,1265,1390,1515,1640,1705})step(tick,{0,0,true});
    }
    if(!deferred||!recovered||!tightened)throw std::runtime_error("missing stun schedule coverage");
    std::cout<<"PASS r746 "<<n*n*n*n<<" owner stun schedules, "<<checks<<" pass comparisons, "
             <<deferred<<" deferrals, "<<recovered<<" recovered first calls, "<<tightened<<" tighter active timers\n";
}
}
