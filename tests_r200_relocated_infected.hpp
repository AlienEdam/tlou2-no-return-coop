#pragma once
#include "tests_r195_signed_predecessor.hpp"

namespace r200_tests {
namespace pd=standalone::player_dodge;
namespace rule=standalone::signed_stage;
using pd::Id;

struct Row {
    Id episode{},serial{},arrival{},tick{},move{},root{},previous{},spawner{},host{},guest{},saved{},fresh{};
    unsigned phase{},occurrence{},generation{},run{},encounter{};
    Id scope{};
};

// Replay the offsets in private fixture storage. The production handle resolver
// reads the live slot, the object's generation, back-pointer, entity ID and flags.
struct Observer {
    alignas(16) std::array<unsigned char,0x4000> bodies{};
    std::array<std::uintptr_t,2> slot{};
    pd::Mirror played{};
    pd::ReceivedStage received{};
    pd::Pair pair{};
    nr_enemy::Link link{};
    nr_enemy::View roster{};
    nr_enemy::Binding mapped{};
    Id origin{},scope{},physical{0x8000};

    std::uintptr_t Address(Id recorded)const{
        Check(recorded>=origin&&recorded-origin+0xd0<bodies.size(),"archived body fits the fixture arena");
        return reinterpret_cast<std::uintptr_t>(bodies.data())+(recorded-origin);
    }
    void At(Id recorded){
        pair.defenderBody=Address(recorded);
        slot[1]=pair.defenderBody;
        std::memcpy(reinterpret_cast<void*>(slot[1]+0x80),&pair.defender.handle.slot,sizeof(std::uintptr_t));
        std::memcpy(reinterpret_cast<void*>(slot[1]+0x94),&pair.defender.handle.generation,sizeof(unsigned));
        std::memcpy(reinterpret_cast<void*>(slot[1]+0xc0),&pair.defender.id,sizeof(Id));
        mapped.actor=slot[1];mapped.id=pair.defender.id;mapped.generation=pair.defender.handle.generation;
    }
    void Open(const Row& row){
        origin=row.saved-0x3000;scope=row.scope;link.host=true;link.run=row.run;link.encounter=row.encounter;
        pair.enemy={row.run,row.encounter,1,row.spawner,row.host,static_cast<std::uint16_t>(row.occurrence)};
        pair.peer=row.guest;pair.defender={{reinterpret_cast<std::uintptr_t>(slot.data()),row.generation},row.host};
        pair.attacker={{0x9000,20},123};pair.attackerBody=0xa000;
        roster.key=pair.enemy;roster.peerId=pair.peer;roster.alive=roster.peerAlive=roster.paired=true;
        At(row.saved);
        auto root=Stage(row);root.name=row.root;root.serial=row.episode;root.phase={};root.performers.reset();
        played={scope,row.episode};played.pair=pair;played.last=root;played.lastSignedPlayback=root.serial;
        played.startedAt=row.arrival-1;played.accepted={0xb000,root.name,{},13};
        received={scope,root,pair,played.startedAt};
    }
    static pd::Move Stage(const Row& row){
        pd::Move m{};m.episode=row.episode;m.serial=row.serial;m.witnessedPair=true;m.spawner=row.spawner;
        m.hostId=row.host;m.guestId=row.guest;m.ordinal=static_cast<std::uint16_t>(row.occurrence);m.name=row.move;
        m.phase={row.root,row.previous,row.phase};
        // Old journals omit the descriptors. Only generic-only moves need a fixture
        // descriptor to enter the signed-stage rule; no clip or controller is played.
        if(!pd::melee::ValidPlayerAction(m))m.performers=pd::melee::NativePair{{m.name,51,8,0},{m.name,52,9,1}};
        return m;
    }
    bool Lookup(const pd::Move& m)const{
        return pd::ResolvedSignedDefender(pair,m,link,roster,mapped,physical);
    }
    bool Prepare(pd::Waiting& w,Id tick,pd::Replay& request,unsigned& lookups,const pd::ReceivedStage& skipped={}){
        request={link,scope,w.move,pair};request.unified=true;request.receivedAt=w.arrival;
        return pd::PrepareSignedStage(played,w,request,received,skipped,[&](const pd::Replay& r,Id arrival){
            ++lookups;
            return rule::InWindow(arrival,tick)&&Lookup(r.move);
        });
    }
};
inline Row First(){
    return {100,101,164902156,164902156,8874781666149271063ULL,9777226096975510655ULL,9777226096975510655ULL,
            8410816843716098218ULL,8419395286976064213ULL,8419395286976064213ULL,
            0x914faf0d80ULL,0x914faf0500ULL,1,2,63043,1,1,10};
}
inline void Controls(){
    const auto row=First();
    const auto reject=[&](auto change){
        Observer o;o.Open(row);const auto original=o.played.pair;
        o.At(row.fresh);pd::Waiting w{Observer::Stage(row),row.arrival};pd::Replay r{};unsigned queries{};
        change(o,w);
        Check(!o.Prepare(w,row.tick,r,queries)&&o.played.pair==original&&o.received.pair==original&&
              o.received.move.serial==row.episode&&!w.binding.scope,"invalid relocation cannot update a predecessor or bind a stage");
    };
    reject([](auto& o,auto&){++o.pair.defender.handle.generation;});
    reject([](auto& o,auto&){o.pair.defender.handle.slot+=16;}); // identical generation in a different slot
    reject([](auto& o,auto&){++o.pair.defender.id;});
    reject([](auto& o,auto&){++o.pair.enemy.occurrence;});
    reject([](auto& o,auto&){++o.roster.key.occurrence;});
    reject([](auto& o,auto&){++o.roster.key.spawner;});
    reject([](auto& o,auto&){++o.roster.key.book;});
    reject([](auto& o,auto&){++o.link.encounter;});
    reject([](auto& o,auto&){++o.link.run;});
    reject([](auto& o,auto&){++o.scope;});
    reject([](auto& o,auto&){++o.roster.peerId;});
    reject([](auto& o,auto&){o.roster.alive=false;});
    reject([](auto& o,auto&){o.roster.paired=false;});
    reject([](auto& o,auto&){o.roster.peerKilled=true;});
    reject([](auto& o,auto&){o.slot[1]=0;});
    reject([](auto& o,auto&){o.slot[1]=o.played.pair.defenderBody;});
    reject([](auto& o,auto&){*reinterpret_cast<unsigned char*>(o.slot[1]+0x0c)=1;});
    reject([](auto& o,auto&){++*reinterpret_cast<unsigned*>(o.slot[1]+0x94);});
    reject([](auto& o,auto&){++*reinterpret_cast<Id*>(o.slot[1]+0xc0);}); // recycled slot and generation, different entity
    reject([](auto& o,auto&){++o.mapped.generation;});
    reject([](auto& o,auto&){o.mapped.actor=o.played.pair.defenderBody;});
    reject([](auto& o,auto&){o.physical=o.pair.defenderBody;});
    reject([](auto& o,auto&){o.physical=o.pair.attackerBody;});
    reject([](auto& o,auto&){++o.pair.attackerBody;});
    reject([](auto&,auto& w){--w.move.serial;});
    reject([](auto&,auto& w){++w.move.phase.index;});
    reject([](auto&,auto& w){++w.move.phase.previous;});
    reject([](auto&,auto& w){w.arrival-=501;});

    Observer o;o.Open(row);
    pd::Waiting w{Observer::Stage(row),row.arrival};pd::Replay r{};unsigned queries{};
    Check(o.Prepare(w,row.tick,r,queries)&&!queries,"ordinary binding does not re-query a changed body");
    auto end=w.move;end.ended=true;++end.serial;
    w.returnedDodge={o.played.accepted,o.pair,row.arrival,"fixture"};
    o.At(row.fresh);
    const auto proof=[&]{return o.Lookup(end);};
    Check(pd::PendingSignedEnd(w,o.scope,end,o.pair,proof),"signed END stays behind its relocated pending start");
    Check(!pd::EndSignedInfected(o.played,o.scope,end,o.pair,proof)&&o.played.pair.defenderBody==o.Address(row.saved),
          "wrong-phase END cannot alter the played binding");
    Check(o.Prepare(w,row.arrival+500,r,queries)&&queries==1&&w.binding.pair==o.pair&&
          o.received.pair==o.pair&&o.played.pair==o.pair&&w.returnedDodge.pair==o.pair&&
          w.returnedDodge.startedAt==row.arrival&&w.arrival==row.arrival,
          "a pending stage, its returned allocation and both predecessors retain their clocks on relocation");
    w.returnedDodge={};
    unsigned starts{};
    const auto preserve=[&](const pd::Action&){
        pd::StageSample s{};s.decision={rule::Branch::Preserve,"infected action targets the physical player",o.pair.enemy.id,{},"target"};
        return s;
    };
    Check(pd::PlaySignedStage(o.played,w,r,preserve,[&](pd::Action){++starts;return pd::vr::Submission{};},
          [&]{return row.arrival+500;},[](const pd::StageSample&){})==pd::Result::Occupied&&!starts&&
          o.played.lastSignedPlayback==row.episode,"native P1 ownership remains decisive after successful relocation");
    o.At(row.saved);
    const auto accepted=o.played.accepted;
    Check(!pd::RefreshPlayingDefender(o.played,o.scope,o.pair,[]{return false;})&&
          pd::RefreshPlayingDefender(o.played,o.scope,o.pair,[&]{return o.Lookup(o.played.last);})&&
          o.played.accepted==accepted&&o.played.lastSignedPlayback==row.episode,
          "maintenance retains the original native allocation only after lookup and local fight clearance");
    auto closing=o.played.last;closing.ended=true;closing.serial=end.serial;
    o.At(row.fresh);
    Check(pd::EndSignedInfected(o.played,o.scope,closing,o.pair,[&]{return o.Lookup(closing);})&&
          o.played.terminal.serial==closing.serial&&o.played.pair==o.pair,"matching signed END follows a live relocation");

    for(bool host:{true,false}){
        Observer live;live.Open(row);
        live.link.host=host;live.pair.peer=77;live.roster.peerId=77;
        auto stage=Observer::Stage(row);
        (host?stage.guestId:stage.hostId)=77;
        live.played.pair=live.received.pair=live.pair;
        (host?live.played.last.guestId:live.played.last.hostId)=77;
        live.received.move=live.played.last;
        live.At(row.fresh);
        pd::Waiting child{stage,row.arrival};pd::Replay request{};unsigned checked{},calls{};
        Check(live.Prepare(child,row.tick,request,checked)&&checked==1&&
              pd::NativePredecessor(live.played,request).accepted==live.played.accepted,
              "continuation finds its verified native predecessor on either observer");
        const pd::Action exact{0x12340,stage.name,{},7};
        const auto sample=[&](const pd::Action& returned){
            pd::StageSample s{};
            if(returned.instance){s.playing=s.player=exact;s.decision={rule::Branch::A,"fixture native readback"};}
            else s.decision={rule::Branch::C,"fixture clear pair"};
            return s;
        };
        auto result=pd::PlaySignedStage(live.played,child,request,sample,[&](pd::Action){
            ++calls;request.acceptedAt=row.tick;return pd::vr::Submission{exact,false};
        },[&]{return row.tick;},[](const pd::StageSample&){});
        Check((result==pd::Result::FreshPhase||result==pd::Result::VictimStarted)&&calls==1&&live.played.lastSignedPlayback==stage.serial,
              "a relocated successor starts once with exact native readback");
    }
}
inline void Archive(){
    Observer o;Row row;unsigned rows{},changes{};
    while(std::cin>>row.episode>>row.serial>>row.arrival>>row.tick>>row.move>>row.root>>row.previous>>row.spawner
          >>row.host>>row.guest>>row.saved>>row.fresh>>row.phase>>row.occurrence>>row.generation>>row.run>>row.encounter>>row.scope){
        if(row.phase==1){
            o=Observer{};o.Open(row);
            // The r197 mirror had already closed on a lost binding in all three episodes.
            o.played.closed=true;o.played.bindingInterrupted=true;o.played.accepted={};
        }
        const auto before=o.played.pair.defenderBody;
        o.At(row.fresh);
        auto archived=o.pair;archived.defenderBody=o.Address(row.saved);
        pd::Waiting w{Observer::Stage(row),row.arrival};pd::Replay r{};unsigned queries{};
        Check(pd::OnlyDefenderMoved(archived,o.pair)&&o.Lookup(w.move),"archived old and freshly resolved identities agree");
        Check(o.Prepare(w,row.tick,r,queries)&&w.binding.pair==o.pair&&o.played.pair==o.pair&&o.received.pair==o.pair&&
              w.trace.receivedPredecessorSerial==row.serial-1&&w.arrival==row.arrival&&o.played.lastSignedPlayback==row.episode,
              "archived successor admitted to native checks without crediting playback");
        Check(queries==unsigned(before!=o.pair.defenderBody),"one lookup per actual address change");
        changes+=queries;++rows;
        std::cout<<row.serial<<' '<<w.trace.receivedPredecessorSerial<<' '<<o.received.move.serial<<' '
                 <<o.played.lastSignedPlayback<<' '<<queries<<' '<<w.move.performers.has_value()<<'\n';
    }
    Check(std::cin.eof()&&rows==72&&changes==6,"all three archived episodes and six successive relocations");
}
inline void Run(){
    Controls();
    std::puts("PASS r200 signed infected relocation preserves occurrence, native identity and stage order");
}
}
