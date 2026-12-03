#pragma once
#include "tests_r20_off_guard.hpp"

namespace r22_repeat_fixture {
namespace guard=standalone::r20_off_guard;
namespace melee=standalone::r97_melee;
namespace practice=standalone::practice;
namespace trace=standalone::runner_trace;
namespace stun=standalone::r22_stun;
using guard::Id;
using r20_off_guard_fixture::Store;
constexpr Id Left=nr_runner::Sid("fist-light-attack-left-1-hit-inf");
constexpr Id Throw=nr_runner::Sid("fist-stun-throw-finisher-sync");
inline Id stockValue{};inline bool stockOK{},turnover{};inline unsigned calls{};
inline bool Stock(void*,const Id*,unsigned,Id* result,void*,Id){
    Check(GetLastError()==441,"real stun getter receives the original last error");
    ++calls;if(result)*result=stockValue;
    if(turnover)practice::room.Bind(0);
    SetLastError(442);return stockOK;
}
inline void VmLabel(std::uintptr_t){SetLastError(443);}
inline void Passive(guard::Candidate c,const nr_enemy::Link& link,unsigned slot,std::uintptr_t base){
    namespace world=standalone::enemies;
    const auto oldLink=world::channel.Raw();world::channel.LinkState(link);
    nr_enemy::Packet offer{nr_enemy::Kind::Offer,true,link.hostBoot,link.joinBoot,1,link.run,link.encounter,{}};
    Check(world::channel.Receive(offer,GetTickCount64()),"stun readback fixture accepts a fresh peer");
    const auto oldImage=practice::image;const auto oldSize=practice::imageSize;
    const auto oldDispatch=practice::dispatchStock;const auto oldVm=practice::onVmFunction;const auto oldStun=practice::onStockStun;
    const bool oldEnabled=practice::room.enabled.load();
    practice::SetEnabled(true);practice::room.Bind(32);
    Check(practice::room.Enter(32,practice::RoomTask)&&practice::room.Wave(practice::room.token.load()),"practice fixture requests the runner");
    practice::room.Remember(practice::Runner,c.npc.body,c.npc.id,base);
    Check(practice::RunnerId()==c.npc.id,"stun fixture has a verified native runner");
    const bool oldTrace=trace::configured.exchange(true),oldRoom=trace::inRoom.exchange(true);
    const Id oldSubject=trace::subject.exchange(c.npc.id);const auto oldUsed=trace::used;
    practice::image=base;practice::imageSize=0x680000;practice::dispatchStock=&Stock;
    practice::onVmFunction=&VmLabel;practice::onStockStun=&guard::ObserveStockStun;
    const auto now=GetTickCount64();c.sampled=now;c.expires=now+400;c.move=Left;
    c.flags=guard::Signed|guard::Exposed|guard::Practice|guard::NativeAction({Left,c.player.id,c.npc.id,true},0,c.npc.id,c.player.id);
    guard::PublishCandidate(slot,c);
    auto invoke=[&](Id rva,unsigned argc,Id subject,Id value,bool ok,bool records){
        std::array<Id,2> object{0,base+rva},args{subject,0};
        const auto before=trace::used;const auto beforeCalls=calls;Id returned=9001;
        stockValue=value;stockOK=ok;SetLastError(441);
        const auto dispatched=practice::Dispatch(object.data(),args.data(),argc,&returned,nullptr,0);
        Check(dispatched==ok&&returned==value&&calls==beforeCalls+1&&GetLastError()==442,
              "passive observation retains the original VM call, Boolean and error");
        Check(trace::used==before+unsigned(records),"only a natural successful getter on the bound guest runner publishes");
        if(records){
            const auto& r=trace::pending[before];
            Check(r.kind==static_cast<unsigned>(trace::Kind::GuestRunnerStun)&&r.a==c.npc.id&&r.b==c.player.id&&r.c==Left&&
                  (r.flags&3u)==static_cast<unsigned>(stun::Getter(rva))&&bool(r.flags&4u)==bool(value)&&
                  (r.flags&(8u|16u|64u|128u))==(8u|16u|64u|128u)&&r.values[0]==70&&r.values[1]==70&&
                  r.values[3]==c.npc.generation&&r.values[5]==c.player.generation,
                  "T19 preserves the actual stock result, both generations, measured HP, recent move and signed engagement");
        }
    };
    turnover=false;
    invoke(0x640210,1,c.npc.id,0,true,true);
    invoke(0x640210,1,c.npc.id,1,true,true);
    invoke(0x640160,1,c.npc.id,1,true,true);
    invoke(0x640160,1,c.player.id,0,true,false);
    const auto& knee=stun::counts[stun::Index(stun::Predicate::Knee)];
    const auto single=knee.oneArgument.load(),withFirst=knee.withFirstArgument.load();
    invoke(0x640160,2,c.npc.id,0,true,true);
    invoke(0x640160,0,c.npc.id,1,true,false);
    Check(knee.oneArgument==single&&knee.withFirstArgument==withFirst+1,"surplus arguments preserve the first runner argument and a zero-argument call supplies none");
    invoke(0x640161,1,c.npc.id,0,true,false);invoke(0x640160,1,c.npc.id,2,true,false);
    invoke(0x640160,1,c.npc.id,1,false,false);
    auto replaced=c;++replaced.npc.generation;guard::PublishCandidate(slot,replaced);
    invoke(0x640160,1,c.npc.id,1,true,false);guard::PublishCandidate(slot,c);
    trace::inRoom=false;invoke(0x640160,1,c.npc.id,1,true,false);trace::inRoom=true;
    turnover=true;invoke(0x640160,1,c.npc.id,1,true,false);turnover=false;
    trace::used=oldUsed;trace::subject=oldSubject;trace::inRoom=oldRoom;trace::configured=oldTrace;
    practice::onStockStun=oldStun;practice::onVmFunction=oldVm;practice::dispatchStock=oldDispatch;
    practice::image=oldImage;practice::imageSize=oldSize;practice::SetEnabled(oldEnabled);
    world::channel.LinkState(oldLink);
}
template<class Ask> void Callback(guard::Candidate c,Ask ask,const nr_enemy::Link& link,unsigned slot,std::uintptr_t base){
    auto now=GetTickCount64();c.sampled=now;c.expires=now+400;c.spawner=19;c.ordinal=2;c.hostEnemy=400;
    const auto publish=[&](Id move,Id attacker,Id defender,Id finisher,bool exposed=true){
        c.move=move;c.flags=guard::Signed|(exposed?guard::Exposed:0u)|
            guard::NativeAction({move,attacker,defender,true},finisher,c.npc.id,c.player.id);
        guard::candidates.Publish(slot,c);
    };
    const auto query=[&](std::uint8_t expected){ask(c.player.body,37,expected);};
    // Physical seat entries can reference a different handle slot for the same body.
    std::array<std::uintptr_t,2> localAlias{0,c.player.body},partnerAlias{0,c.partner.body};
    const auto seat=[&](const auto& alias,const guard::Identity& actor){
        return native_join::native::Handle{reinterpret_cast<std::uintptr_t>(alias.data()),actor.generation};
    };
    Store(base+0x41227b0,seat(localAlias,c.player));Store(base+0x41227c0,seat(partnerAlias,c.partner));
    melee::visual.Reset();
    publish(Left,c.player.id,c.npc.id,0);query(0);
    melee::VisualPhase phase{c.scope,1,Left,c.spawner,c.hostEnemy,c.npc.id,c.player.id,c.npc.body,c.player.body,
                             c.npc.generation,c.player.generation,static_cast<std::uint16_t>(c.ordinal),false};
    Check(melee::visual.Observe(phase,now),"an actual P2 ordinary strike owns the victim animation");
    query(0);ask(c.player.body,0,0);
    auto measured=c;guard::CheckDisplay(measured,now);
    Check((measured.flags&(guard::OrdinaryContact|guard::IncomingMove|guard::VisualOwner|guard::OrdinaryVisual))==
          (guard::OrdinaryContact|guard::IncomingMove|guard::VisualOwner|guard::OrdinaryVisual)&&!(measured.flags&guard::Occupied),
          "the ordinary contact and its reciprocal display stay independent of off-guard eligibility");
    auto different=phase;different.episode++;different.playerGeneration++;
    Check(melee::visual.Observe(different,now),"fixture publishes a new participant generation");query(37);
    different=phase;different.episode+=2;different.name=Throw;
    Check(melee::visual.Observe(different,now),"a new finisher can precede the next script-frame sample");query(37);
    melee::visual.Reset();publish(Left,c.player.id,c.npc.id,1);query(37);
    publish(Left,c.partner.id,c.npc.id,0);query(37);
    publish(Throw,c.player.id,c.npc.id,0);query(37);
    publish(Left,c.player.id,c.npc.id,0,false);query(37);
    publish(Left,c.player.id,c.npc.id,0);Store(c.healthComponent+0x40,58);query(0);Store(c.healthComponent+0x40,70);
    localAlias[1]=c.partner.body;query(37);localAlias[1]=c.player.body;
    partnerAlias[1]=c.player.body;query(37);partnerAlias[1]=c.partner.body;
    Passive(c,link,slot,base);
    Store(base+0x41227b0,native_join::native::Handle{c.player.handle,c.player.generation});
    Store(base+0x41227c0,native_join::native::Handle{c.partner.handle,c.partner.generation});
}
inline void Run(){
    for(const auto ordinary:{Left,nr_runner::Sid("fist-light-attack-1-hit-inf"),nr_runner::Sid("fist-wall-attack-enter-right-hit")}){
        const auto state=guard::NativeAction({ordinary,10,20,true},0,20,10);
        Check((state&guard::OrdinaryContact)&&!(state&guard::Occupied),"each recorded ordinary action keeps its contact and signed exposure");
    }
    Check(!guard::OrdinaryHit(Throw)&&!guard::OrdinaryHit(nr_runner::Sid("meatshield-knee-grab-left"))&&
          !(guard::NativeAction({Left,20,10,true},0,20,10)&guard::OrdinaryContact)&&
          (guard::NativeAction({0x12345678,10,20,true},0,20,10)&guard::Occupied)&&
          !guard::NativeAction({Left,10,20,false},0,20,10),"genuine finishers, reversed roles and unknown actions retain their own eligibility");
    r20_off_guard_fixture::NativeDecision([](auto&&... args){Callback(args...);});
}
}
inline void R22RepeatMeleeUnits(){r22_repeat_fixture::Run();}
