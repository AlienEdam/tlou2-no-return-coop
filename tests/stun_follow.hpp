// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "../src/stun_follow.hpp"

namespace stun_follow_tests {
using namespace standalone;
namespace cr=clicker_reaction;
using Id=std::uint64_t;
enum Kind { Knee,Leg,Bottle,Brick };
struct Scene : knee_tests::Game {
    std::unique_ptr<cr::Ledger> book=std::make_unique<cr::Ledger>();
    cr::Key key{{101,202,3,2},{77,1,9001,9002},1,true};
    cr::Witness owner{};
    cr::Playback play{};
    cr::TimerSample timer{};
    const char* blocked{};
    bool refuse{},adopt{},lateGrab{},endInside{},endAfter{},human{},replaceAtWrite{},repeatAfter{};
    unsigned initial{},reentries{},cleanups{},readings{},nested{};
    unsigned queueAge=10,transit=20,repeatAtRefresh{};
    wd::Ticket ticket{};
    Id through{};
    static constexpr std::int64_t Clock(Id ms){return static_cast<std::int64_t>(ms*6442450944ULL/5);}
    bool Shorten(const cr::Playback& p,std::int64_t end){
        if(replaceAtWrite)++timer.deadline;
        if(p.nativeController!=controller||p.nativeDeadline!=timer.deadline||p.nativeFlags!=timer.flags)return false;
        Check(end>timer.clock&&end<timer.deadline,"shorten only earlier finite matching deadlines");
        timer.deadline=end;return true;
    }
    Scene(Kind kind,bool host=true,bool isHuman=true,unsigned available=3990,unsigned delay=20,bool bind=true):
        human(isHuman),transit(delay){
        ledger=book.get();key.hostOrigin=host;
        key.target.spawner=human?77:runner_swing::Spawner;
        owner.symbol=451;owner.onset=190;owner.firstFrame=17;owner.firstTick=200;
        owner.firstPhase=.01f;owner.index=0;owner.candidates=1;owner.generation=12;owner.nativeStun=2;
        owner.knee=kind==Knee;owner.leg=kind==Leg;owner.thrownImpact=kind==Bottle||kind==Brick;
        owner.firearmWitness=!owner.thrownImpact;
        owner.window={owner.thrownImpact?524288u:512u,available+queueAge};
        if(bind)StartHit(kind);
    }
    void StartHit(Kind kind,unsigned generation=10){
        const hits::Stamp life{4,generation,32,64};
        cr::Sample sample{8,controller,6,101,now-10,1,0,true};
        const auto impact=owner.thrownImpact;
        wd::Input input{};
        if(impact)input.weapon=encounter_start::Sid(kind==Bottle?"bottle":"brick");
        ledger->Wound(key,!key.hostOrigin,32,generation,8,sample,0,now-10,!impact,!impact,impact,input,impact?life:hits::Stamp{});
        ledger->Settled(key,!impact,impact?owner.generation:0,false,impact?hits::Stamp{}:life);
        Send();
    }
    void Send(){
        const auto secret=r41_wound_tests::PairKey();
        ++owner.copyNumber;
        auto bytes=cr::Encode(secret,key,owner,true,owner.firstTick+queueAge,true,true,true);
        cr::Witness w;cr::Key k;
        if(owner.leg){
            Check(bytes[3]=='6'&&cr::Decode(secret,bytes,k,w,true,true,false)&&k==key&&
                  w.legFallback&&!w.leg&&!w.knee&&w.endTick==owner.endTick&&w.sendAgeMs==queueAge&&
                  w.window.milliseconds==(owner.endTick?0:owner.window.Aged(queueAge).milliseconds),
                  "leg timing survives one-sided agreement without granting recovery");
            auto old=cr::Encode(secret,key,owner,true,owner.firstTick+10,true);
            Check(old[3]=='3'&&cr::Decode(secret,old,k,w,true,true)&&!w.leg&&!w.knee,"ordinary legacy wound");
        }
        Check(cr::Decode(secret,bytes,k,w,true,true,true)&&k==key&&w.leg==owner.leg,"signed stun round trip");
        ledger->Peer(k,w,now,transit);
    }
    void OwnerEnd(){owner.endTick=owner.firstTick+200;Send();}
    const char* Blocked()const{return blocked;}
    bool Adopt()const{return adopt;}
    std::optional<cr::TimerSample> Timer(Id ctl){
        ++readings;
        if(ctl!=controller)return {};
        return timer;
    }
    void End(const cr::Playback& p){
        if(p.nativeController==controller&&timer.deadline==p.nativeDeadline&&timer.flags==p.nativeFlags){
            ++cleanups;timer.deadline=timer.clock;
        }
    }
    template<class Refresh> std::int64_t Reenter(Id ctl,const char*& result,Refresh refresh){
        if(lateGrab)blocked="hostage";
        if(endInside)OwnerEnd();
        if(repeatAtRefresh){queueAge=repeatAtRefresh;Send();}
        auto w=refresh();
        if(!w.Valid())return 0;
        ++reentries;
        Check(ctl==controller&&timer.action==3&&w.flags==owner.window.flags&&w.milliseconds<=owner.window.milliseconds,
              "only a cleared bound timer may return");
        ledger->Present(key.scope,now,[&](const cr::Row& r){++nested;return r.playback;});
        if(refuse){result="stock returned false";return 0;}
        if(endAfter)OwnerEnd();
        duration=w.milliseconds;
        timer.action=1;timer.deadline=Clock(now+duration);
        if(repeatAfter){queueAge=91;Send();}
        result="stock accepted with verified deadline";
        return timer.deadline;
    }
    void Step(Id tick){
        now=tick;timer.clock=Clock(tick);
        ledger->Present(key.scope,now,[&](const cr::Row& r,wd::Probe& probe){
            if(r.key!=key)return r.playback;
            row=&r;ticket=r.decision;
            auto p=r.playback;
            if(!adopt)cr::ApplyNativeStun(r,p,tick,float(transit),[]{return cr::ControlRead{cr::Control::Free};},
                [&](cr::NativeWindow w){
                    Check(ledger->ReserveNative(r),"one original timer reservation");
                    ++initial;timer.action=1;timer.flags=w.flags;timer.deadline=Clock(tick+w.milliseconds);
                    p.nativeController=controller;p.nativeFlags=w.flags;p.nativeDeadline=timer.deadline;p.nativeRequested=true;
                    p.stunReceipt.requested=w;p.stunReceipt.tick=tick;p.stunReceipt.Observe(tick,true);
                    probe.Add(wd::Request,"original",{obs::Tag(controller),32,1,w.milliseconds,w.flags,1,1,1});
                });
            if(r.peer.knee){
                phase=.001f+float(now-1000)/10000.f;
                proof={timer.Active()?1:0,0};
                p=knee_reaction::Present(r,*this,[&]{return p;},p);
            }else p.state=cr::Presentation::Ended; // A short local layer cannot end the owner's timer.
            cr::FollowStun(*ledger,r,p,*this,probe);
            through=r.AllowedEnd(p);
            if(repeatAtRefresh&&p.follow.active)
                Check(ledger->FollowCurrent(r,p,tick,through)==cr::Ledger::Permit::Yes,"read latest limit after refresh");
            play=p;row=nullptr;
            return p;
        });
    }
    void Clear(Id tick){timer.action=3;Step(tick);}
};
// Saved request windows, service ages and clears. The stock replies after
// the clear are simulated. No local knee is inferred from a positive timer.
inline void Saved(){
    struct Case {Kind kind;bool host;unsigned window,age,requested,clear,end;};
    for(auto c:std::array<Case,5>{{
        {Bottle,false,5981,0,5963,16,672},{Knee,true,4713,15,4689,0,3610},
        {Knee,true,3896,0,3885,16,2141},{Bottle,false,5964,16,5941,16,1344},
        {Knee,false,4676,16,4651,31,4687}
    }}){
        Scene x(c.kind,c.host,false,c.window,c.window-c.age-c.requested);
        const Id start=1000+c.age;
        x.Step(start);
        Check(x.play.stunReceipt.requested.milliseconds==c.requested,"saved acceptance window");
        if(!c.clear){
            x.Step(start+2000);x.blocked="occupied action";x.Clear(start+2016);
            Check(!x.reentries&&!x.play.follow.active&&x.cleanups==1,"yield to the partner's grab");
            continue;
        }
        x.Clear(start+c.clear);
        Check(x.reentries==1&&x.duration+c.clear==c.requested,"saved early clear uses only remaining time");
        const auto stop=start+(std::min)(c.end,c.requested);
        x.Step(stop-1);
        Check(x.play.follow.active&&x.timer.Active(),"held to the last millisecond");
        if(c.end<=c.requested)x.OwnerEnd();
        x.Step(stop);
        Check(!x.play.follow.active&&x.cleanups==1,"owner end or earlier deadline");
    }
}
inline void RepeatsAndOrder(){
    unsigned clocks{},orders{};
    for(bool host:{false,true})for(bool human:{false,true})for(auto kind:{Knee,Leg,Bottle,Brick}){
        // The first packet takes 95 ms, the next takes 20. Estimated transit
        // is 20 for both. The original arrival must not move on a repeat.
        for(unsigned test=0;test<5;++test){
            Scene s(kind,host,human,3990,20,false);
            s.now=1095;s.queueAge=0;s.StartHit(kind);
            if(test!=0)s.Step(1095);
            if(test>=3){
                s.repeatAtRefresh=test==3?91:3980;
            }else{
                s.now=1105;s.queueAge=85;s.Send();
                s.now=1109;s.queueAge=0;s.Send(); // A delayed, looser packet.
            }
            if(test==0){
                s.Step(1111);
                Check(s.initial==1&&s.play.stunReceipt.requested.milliseconds==3889,"first call uses earliest signed limit");
            }else{
                s.Clear(test==2?5035:1111);
                Check(s.play.stunReceipt.requested.milliseconds==3980,"repeat preserves the first receipt");
                if(test==2||test==4)Check(!s.reentries&&s.cleanups==1&&!s.play.follow.active,"expired repeat prevents issue");
                else Check(s.reentries==1&&s.duration==3889,"repeat caps retry including final refresh");
            }
            if(test!=4)Check(s.through==5000,"tightest owner deadline wins");
            ++clocks;
        }
        for(unsigned test=0;test<10;++test){
            Scene s(kind,host,human,3990,20,false);
            s.key.serial=3;
            auto later=s.key;later.serial=4;
            hits::Stamp life{4,10,32,64};
            switch(test){
            case 0:break;
            case 1:s.Send();break; // Witness before either contact binds.
            case 2:later.hostOrigin=!host;break;
            case 3:++later.scope.encounter;break;
            case 4:++later.target.occurrence;break;
            case 5:++life.generation;break;
            case 6:++life.book;break;
            case 7:++life.entry;break;
            case 8:later.serial=s.key.serial;break;
            case 9:break;
            }
            s.ledger->AppliedHit(later,life);
            if(test==9){
                auto earlier=s.key;earlier.serial=1;s.ledger->AppliedHit(earlier,life);
                for(unsigned i=0;i<130;++i){
                    auto other=s.key;other.target.guestId+=i+1;
                    s.ledger->Peer(other,s.owner,s.now,20);
                }
            }
            s.StartHit(kind);s.Step(1000);s.Clear(1016);
            if(test<2||test==9)Check(!s.initial&&!s.reentries&&s.play.follow.stopped,"late binding cannot revive an older hit");
            else Check(s.initial==1&&s.reentries==1,"other owner, scope, target, life or equal serial cannot retire this hit");
            ++orders;
        }
    }
    using Root=enemy_motion::RootAuthority;
    using bystander::native::knee::StunRootAllowed;
    const cr::ControlRead solo{cr::Control::Solo,15};
    Check(StunRootAllowed(solo,{Root::Solo,15})&&!StunRootAllowed(solo,{Root::Solo,16})&&
          !StunRootAllowed({cr::Control::Free},{Root::Solo,15}),"solo root must match the verified move");
    for(auto root:{Root::Signed,Root::Attached,Root::Performer,Root::Participant,Root::Combat,Root::Unreadable,Root::Unobserved})
        Check(!StunRootAllowed(solo,{root,15}),"a solo role cannot override protected root ownership");
    std::cout<<"PASS r746 signed repeat deadlines and applied hit ordering. "<<clocks<<" deadlines, "<<orders<<" orders, solo root guards\n";
}
inline void ActiveLimits(){
    unsigned cases{};
    for(bool host:{false,true})for(bool human:{false,true})for(auto kind:{Knee,Leg,Bottle,Brick}){
        for(unsigned variant=0;variant<5;++variant){
            Scene s(kind,host,human,3990,20,false);
            s.now=1095;s.queueAge=0;s.StartHit(kind);
            if(variant==3){
                s.adopt=true;s.timer={1,s.owner.window.flags,Scene::Clock(6000),0};
            }
            s.Step(1095);
            s.repeatAfter=variant==1;
            if(variant!=2&&variant!=3)s.Clear(1111);
            const auto prior=s.timer.deadline;
            if(variant==1)Check(prior<=Scene::Clock(5000)&&s.duration==3964,"repeat inside retry shortens returned timer");
            s.now=1190;s.queueAge=170;s.Send();
            s.replaceAtWrite=variant==4;
            s.Step(1191);
            if(variant==4){
                Check(s.play.follow.stopped&&s.timer.deadline==prior+1&&!s.cleanups,"lost timer comparison leaves replacement alone");
            }else if(variant==3){
                Check(s.timer.deadline==prior&&!s.play.nativeDeadline,"do not shorten adopted timer");
                s.OwnerEnd();s.Step(1200);
                Check(s.timer.deadline==prior&&!s.cleanups,"adopted timer survives end");
            }else{
                const auto actual=s.timer.deadline;
                Check(actual<=Scene::Clock(5000)&&actual>Scene::Clock(4999)&&s.play.nativeDeadline==actual&&
                      s.play.follow.expected==actual&&s.play.stunReceipt.tick==1095&&
                      s.play.stunReceipt.requested.milliseconds==3980,"active deadline follows repeat without replacing receipt");
                s.now=1200;s.queueAge=0;s.Send();s.Step(1200);
                Check(s.timer.deadline==actual,"looser repeat cannot extend running timer");
                s.OwnerEnd();s.Step(1215);
                Check(s.cleanups==1&&!s.play.follow.active,"cleanup compares the shortened timer");
            }
            ++cases;
        }
    }
    std::cout<<"PASS r746 "<<cases<<" active limits, in-call repeats, original receipts, adopted and replaced timers\n";
}
inline void Run(){
    Saved();
    RepeatsAndOrder();
    ActiveLimits();
    unsigned recoveries{},terminals{};
    for(bool host:{false,true})for(bool human:{false,true})for(auto kind:{Knee,Leg,Bottle,Brick}){
        Scene s(kind,host,human);
        s.Step(1000);s.Clear(1016);
        Check(s.initial==1&&s.reentries==1&&!s.nested&&s.timer.Active()&&s.duration==3954&&
              s.through==4970&&!s.play.knee.confirmed,"+16 ms action 3 re-enters once with aged time");
        s.Send();s.Step(1150);s.Step(2000);s.Step(3900);
        Check(s.play.follow.active&&s.timer.Active()&&s.reentries==1&&s.play.stunReceipt.tick==1000&&
              s.play.stunReceipt.firstClearAfterActive==1016,"holds beyond verification and search limits");
        s.OwnerEnd();s.Step(3916);
        Check(s.cleanups==1&&!s.play.follow.active&&!s.play.nativeDeadline&&s.play.follow.stopped,
              "signed END shortens only this deadline");
        s.owner.endTick=0;s.Send();s.Clear(3932);
        Check(s.reentries==1,"late state cannot reopen END");
        if(wd::Enabled()){
            auto* record=wd::Get(s.ticket);
            Check(record&&record->events[wd::Request].Ready()&&record->events[wd::Request].result.values[3]==3970,
                  "initial receipt preserved");
            auto& events=wd::follows[s.ticket-1];
            Check(events.calls[0].Ready()&&events.calls[0].result.values[3]==3954&&events.end.Ready()&&
                  events.end.result.tick==3916,"re-entry and final reason retained after the ledger lock");
        }
        ++recoveries;
        for(unsigned edge=0;edge<14;++edge){
            Scene x(kind,host,human);x.Step(1000);
            switch(edge){
            case 0:x.OwnerEnd();break;
            case 1:x.blocked="death";break;
            case 2:x.blocked="physical grab";break;
            case 3:x.blocked="hostage";break;
            case 4:x.blocked="rescue";break;
            case 5:x.blocked="finisher";break;
            case 6:{auto k=x.key;++k.serial;x.ledger->Wound(k,!host,32,10,8,{},0,1010,true,true);break;}
            case 7:x.controller++;break;
            case 8:x.timer.deadline+=100;break;
            case 9:x.timer.flags^=0x800;break;
            case 10:x.lateGrab=true;break;
            case 11:x.endInside=true;break;
            case 13:{auto k=x.key;++k.serial;x.ledger->AppliedHit(k,{4,10,32,64});break;}
            case 12:{auto k=x.key;++k.serial;x.ledger->Peer(k,x.owner,1010,20.);break;}
            }
            x.Clear(1016);x.blocked=nullptr;x.Step(1150);
            Check(!x.reentries&&!x.play.follow.active&&x.play.follow.stopped,"terminal condition cannot reopen");
            if(edge>=7&&edge<=9)Check(!x.cleanups,"foreign timer remains intact");
            ++terminals;
        }
    }
    Scene bound(Knee);
    bound.Step(1000);bound.Clear(1016);bound.Clear(1032);bound.Clear(1140);
    Check(bound.reentries==1,"no frame-rate retry loop");
    bound.Clear(1141);bound.Clear(1266);bound.Clear(1391);
    Check(bound.reentries==3&&!bound.play.follow.active&&
          std::string_view(bound.play.follow.stopped)=="life retry limit","hard life bound");
    if(wd::Enabled()){
        const auto& log=wd::follows[bound.ticket-1];
        Check(log.calls[0].Ready()&&log.calls[1].Ready()&&log.calls[2].Ready()&&log.end.Ready(),"all calls survive");
    }
    ++bound.key.serial;++bound.owner.symbol;bound.now=1600;bound.StartHit(Knee);bound.Step(1600);bound.Clear(1616);
    Check(bound.initial==2&&bound.reentries==3&&!bound.play.follow.active,"next hit cannot reset allowance");
    ++bound.key.serial;++bound.owner.symbol;bound.now=1800;bound.StartHit(Knee,11);bound.Step(1800);bound.Clear(1816);
    Check(bound.initial==3&&bound.reentries==4&&bound.play.follow.active,"new generation gets its own allowance");
    Scene expire(Bottle);expire.Step(1000);expire.Clear(4969);
    Check(expire.duration==1&&expire.reentries==1,"only one millisecond left");
    expire.Step(4970);expire.Clear(4971);
    Check(!expire.play.follow.active&&expire.reentries==1,"signed deadline is exclusive");
    Scene refused(Leg);refused.refuse=true;refused.Step(1000);refused.Clear(1016);refused.Clear(1300);
    Check(refused.reentries==1&&!refused.play.follow.active&&
          std::string_view(refused.play.follow.stopped)=="stock returned false","record refusal, no retry storm");
    Scene race(Brick);race.endAfter=true;race.Step(1000);race.Clear(1031);
    Check(race.reentries==1&&race.cleanups==1&&!race.play.follow.active,"end inside request closes returned timer");
    Scene local(Bottle);local.adopt=true;local.timer={1,524288,Scene::Clock(6000),0};
    local.Step(1000);local.Clear(1016);local.OwnerEnd();local.Step(1032);
    Check(local.initial==0&&local.reentries==1&&local.cleanups==1,"verified local impact can precede the first call");
    Scene withdraw(Knee);withdraw.Step(1000);withdraw.owner.knee=false;withdraw.owner.withdrawn=true;withdraw.Send();withdraw.Clear(1016);
    Check(!withdraw.reentries&&withdraw.cleanups==1,"owner knee withdrawal stops before clear");
    Check(cr::LegJoint(encounter_start::Sid("r_upper_leg"))&&cr::LegJoint(encounter_start::Sid("l_knee"))&&
          !cr::LegJoint(0)&&!cr::LegJoint(encounter_start::Sid("head")),"leg contacts require a known joint");
    std::cout<<"PASS r746 signed knee, leg, bottle and brick recovery at +16 ms, owner end and life limit. "
             <<recoveries<<" recoveries, "<<terminals<<" stop cases, 5 saved timings, "<<bound.readings<<" timer reads\n";
}
}
