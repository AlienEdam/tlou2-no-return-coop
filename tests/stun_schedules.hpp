// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "../src/stun_follow.hpp"
#include "../src/clicker_reaction_wire.hpp"
#include "../src/hostage.hpp"
#include "stun_copy_order.hpp"
#include <functional>
#include <thread>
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
    bool otherLives{};
    static constexpr unsigned count=28;
    static Event Decode(unsigned n){
        if(n==27)return {0,0,false,false,false,false,true};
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
    bool otherLives{};
    unsigned checks{},cleanups{};
    std::function<const char*(unsigned)> duringCheck;
    explicit Receiver(Book& b,unsigned serial,bool host=true,bool human=true,bool impact=false,unsigned ms=720):book(b){
        key={{101,202,3,serial},{human?77ULL:8410816843716098218ULL,1,9001,9002},1,host};
        packet.symbol=451;packet.onset=900;packet.firstTick=950;packet.firstFrame=17;
        packet.firstPhase=.01f;packet.index=0;packet.candidates=1;packet.generation=12;
        packet.nativeStun=2;packet.leg=packet.firearmWitness=!impact;packet.thrownImpact=impact;
        packet.window={impact?524288u:512u,ms};
        book.Wound(key,!host,32,10,8,{},0,990,!impact,!impact,impact,{},impact?life:hits::Stamp{});
        book.Settled(key,!impact,impact?12u:0u,false,impact?hits::Stamp{}:life);
        book.Peer(key,packet,1000,20);
    }
    static std::int64_t Clock(Id at){return static_cast<std::int64_t>(at)*12884901888LL/10;}
    Id Now()const{return now;}
    Id Frame()const{return now;}
    Id Controller()const{return 7;}
    const char* Blocked(){
        if(duringCheck)return duringCheck(++checks);
        if(otherLives){
            const auto& t=key.target;
            knee_reaction::OwnershipScan scan({33,t.spawner,t.occurrence,t.hostId,t.guestId});
            knee_reaction::OwnershipScan::Arrival({33,t.spawner,2,t.hostId,t.guestId});
            knee_reaction::OwnershipScan::Arrival({33,t.spawner,1,t.hostId+1,t.guestId});
            if(!scan||!scan.Stable())throw std::runtime_error("unrelated update spent a recheck");
            ++checks;
        }
        return grab?"grab":busy?"guard lock":nullptr;
    }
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
        ++cleanups;timer.action=3;timer.deadline=timer.clock;
    }
    template<class Refresh> std::int64_t Issue(bool original,const char*& reason,Refresh refresh){
        const auto w=refresh();
        if(!w.Valid())return 0;
        if(busy||book.contended||grab||timer.Active()||w.flags!=packet.window.flags||original==bool(first))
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
        otherLives=e.otherLives;grab=e.grab;busy=e.lock==1;book.contended=e.lock==2;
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
// Deliver both renewals before a single scan finishes. The sender and the
// network worker use the real signed channel. Count even a successful rescan
// as a failure for a different life.
inline void Overlap(Book& book){
    using Scan=knee_reaction::OwnershipScan;
    const auto require=[](bool ok){if(!ok)throw std::runtime_error("hostage overlap");};
    unsigned rows{},serial=700000;
    for(bool host:{true,false})for(bool human:{true,false})for(bool impact:{false,true})
    for(unsigned mode=0;mode<6;++mode){
        Receiver r(book,++serial,host,human,impact,3989);
        const auto& t=r.key.target;
        const hostage::Life target{t.spawner,t.occurrence,t.hostId,t.guestId},other{77,2,9021,9022};
        hostage::Channel local,peer;
        local.Connect(33,880);peer.Connect(33,880);
        nr_enemy::Link link{101,202,3,serial,890,true,!host,true};
        auto remote=link;remote.host=host;
        auto sign=[](auto bytes){return encounter_join::Hmac({},bytes);};
        auto verify=[&](auto bytes,auto tag){
            const auto mac=sign(bytes);return std::equal(mac.begin(),mac.end(),tag.begin(),tag.end());
        };
        local.Send(link,33,900,sign,[&](auto bytes){require(peer.Receive(bytes,remote,33,910,verify));});
        const bool held=mode==4;
        if(held)local.Sample(33,999,target,10,4);
        const unsigned phase=mode==3?2:mode==5?3:1;
        const unsigned updates=mode==0||held?0:mode==1?1:2;
        unsigned accepted{};
        r.duringCheck=[&](unsigned check)->const char*{
            Scan scan({33,t.spawner,t.occurrence,t.hostId,t.guestId});
            require(bool(scan));
            if(!local.WoundFree(33,r.now,target))return "hostage";
            if(check==phase)for(unsigned i=0;i<updates;++i){
                const Id at=940+30*i;
                peer.Sample(33,at,other,11,5);
                peer.Send(remote,33,at,sign,[&](auto bytes){
                    std::thread worker([&]{if(local.Receive(bytes,link,33,r.now,verify))++accepted;});
                    worker.join();
                });
                require(accepted==i+1&&!local.WoundFree(33,r.now,other)&&local.WoundFree(33,r.now,target));
                require(scan.Stable());
            }
            return nullptr;
        };
        for(Id tick=1000;tick<=1144;tick+=16){
            r.Step(tick,{});
            require(r.first==(held?0u:1000u)&&r.firstMs==(held?0u:3969u)&&accepted==updates);
            require(!r.retries&&!r.cleanups&&!r.play.firstPending&&r.layers==1&&r.timer.Active()!=held);
        }
        ++rows;
    }
    require(rows==48);
    const knee_reaction::Life target{33,77,1,9002,9001};
    Scan scan(target);
    require(bool(scan));
    for(auto field:{&knee_reaction::Life::scope,&knee_reaction::Life::spawner,&knee_reaction::Life::occurrence,
                    &knee_reaction::Life::host,&knee_reaction::Life::guest}){
        auto other=target;
        ++(other.*field);
        Scan::Arrival(other);
        require(scan.Stable());
    }
    Scan::Arrival(target);
    require(!scan.Stable());
    scan.Arm();
    for(unsigned i=0;i<256;++i)Scan::Arrival({33,77,2,9002,9001});
    require(scan.Stable());
    Scan::Arrival(target);
    require(!scan.Stable());
    std::cout<<"PASS r746 48 hostage schedules, 40 immediate requests, 8 holds, no unrelated rechecks or cleanups\n";
}
inline void Run(){
    auto book=std::make_unique<Book>();
    constexpr auto n=Event::count;
    unsigned checks{},deferred{},recovered{},tightened{},overlaps{},original{};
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
        bool added=false;
        for(Id tick:{1000,1015,1060,1125}){
            const auto event=Event::Decode(path%n);
            added|=event.otherLives;
            step(tick,event);path/=n;
        }
        original+=!added;overlaps+=receiver.checks;
        // Unlock, cross admission, clear at and around the retry intervals,
        // and run past every possible end. Terminal events must stay final.
        step(1130,{});
        for(Id tick:{1140,1265,1390,1515,1640,1705})step(tick,{0,0,true});
    }
    if(!deferred||!recovered||!tightened||!overlaps||original!=531441)throw std::runtime_error("missing stun schedule coverage");
    std::cout<<"PASS r746 "<<n*n*n*n<<" owner stun schedules, "<<checks<<" pass comparisons, "
             <<deferred<<" deferrals, "<<recovered<<" recovered first calls, "<<tightened<<" tighter active timers\n";
    std::cout<<"PASS r746 "<<original<<" original schedules and "<<overlaps<<" checks with unrelated updates\n";
    Overlap(*book);
    stun_ack_tests::Run();
    stun_copy_tests::Run();
}
}
