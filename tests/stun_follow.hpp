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
    bool refuse{},adopt{},lateGrab{},endInside{},endAfter{},human{};
    unsigned initial{},reentries{},cleanups{},readings{},nested{};
    unsigned queueAge=10,transit=20;
    wd::Ticket ticket{};
    static constexpr std::int64_t unit=1288490189LL;
    Scene(Kind kind,bool host=true,bool isHuman=true,unsigned available=3990,unsigned delay=20):
        human(isHuman),transit(delay){
        ledger=book.get();key.hostOrigin=host;
        key.target.spawner=human?77:runner_swing::Spawner;
        owner.symbol=451;owner.onset=190;owner.firstFrame=17;owner.firstTick=200;
        owner.firstPhase=.01f;owner.index=0;owner.candidates=1;owner.generation=12;owner.nativeStun=2;
        owner.knee=kind==Knee;owner.leg=kind==Leg;owner.thrownImpact=kind==Bottle||kind==Brick;
        owner.firearmWitness=!owner.thrownImpact;
        owner.window={owner.thrownImpact?524288u:512u,available+queueAge};
        StartHit(kind);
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
        auto bytes=cr::Encode(secret,key,owner,true,owner.firstTick+queueAge,true,true);
        cr::Witness w;cr::Key k;
        if(owner.leg){
            Check(bytes[3]=='6'&&!cr::Decode(secret,bytes,k,w,true,true,false),"leg needs peer support");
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
        auto w=refresh();
        if(!w.Valid())return 0;
        ++reentries;
        Check(ctl==controller&&timer.action==3&&w.flags==owner.window.flags&&w.milliseconds<=owner.window.milliseconds,
              "only a cleared bound timer may return");
        ledger->Present(key.scope,now,[&](const cr::Row& r){++nested;return r.playback;});
        if(refuse){result="stock returned false";return 0;}
        if(endAfter)OwnerEnd();
        duration=w.milliseconds;
        timer.action=1;timer.deadline=timer.clock+unit*duration;
        result="stock accepted with verified deadline";
        return timer.deadline;
    }
    void Step(Id tick){
        now=tick;timer.clock=std::int64_t(tick)*unit;
        ledger->Present(key.scope,now,[&](const cr::Row& r,wd::Probe& probe){
            if(r.key!=key)return r.playback;
            row=&r;ticket=r.decision;
            auto p=r.playback;
            if(!adopt)cr::ApplyNativeStun(r,p,tick,float(transit),[]{return cr::ControlRead{cr::Control::Free};},
                [&](cr::NativeWindow w){
                    Check(ledger->ReserveNative(r),"one original timer reservation");
                    ++initial;timer.action=1;timer.flags=w.flags;timer.deadline=timer.clock+unit*w.milliseconds;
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
inline void Run(){
    Saved();
    unsigned recoveries{},terminals{};
    for(bool host:{false,true})for(bool human:{false,true})for(auto kind:{Knee,Leg,Bottle,Brick}){
        Scene s(kind,host,human);
        s.Step(1000);s.Clear(1016);
        Check(s.initial==1&&s.reentries==1&&!s.nested&&s.timer.Active()&&s.duration==3954&&
              s.play.follow.through==4970&&!s.play.knee.confirmed,"+16 ms action 3 re-enters once with aged time");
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
    Scene local(Bottle);local.adopt=true;local.timer={1,524288,Scene::unit*6000,0};
    local.Step(1000);local.Clear(1016);local.OwnerEnd();local.Step(1032);
    Check(local.initial==0&&local.reentries==1&&local.cleanups==1,"verified local impact can precede the first call");
    Scene withdraw(Knee);withdraw.Step(1000);withdraw.owner.knee=false;withdraw.Send();withdraw.Clear(1016);
    Check(!withdraw.reentries&&withdraw.cleanups==1,"owner knee withdrawal stops before clear");
    Check(cr::LegJoint(encounter_start::Sid("r_upper_leg"))&&cr::LegJoint(encounter_start::Sid("l_knee"))&&
          !cr::LegJoint(0)&&!cr::LegJoint(encounter_start::Sid("head")),"leg contacts require a known joint");
    std::cout<<"PASS r746 signed knee, leg, bottle and brick recovery at +16 ms, owner end and life limit. "
             <<recoveries<<" recoveries, "<<terminals<<" stop cases, 5 saved timings, "<<bound.readings<<" timer reads\n";
}
}
