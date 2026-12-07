#pragma once
#include "relocated_infected.hpp"

namespace r244_tests {
namespace pd=standalone::player_dodge;
namespace rule=standalone::signed_stage;
using pd::Id;

struct BodyRow { Id id{},generation{},before{},after{}; };
struct Recording {
    unsigned run{},encounter{},occurrence{};
    Id spawner{},host{},guest{},root{},intro{},finish{},playerClip{},enemyClip{};
    unsigned playerActionGeneration{},enemyActionGeneration{};
    Id arrival{},decisionTick{};
    BodyRow partner{},infected{},physical{};
    Id episode{1},wire{3};unsigned phase{2};
};

// Each native slot points into its own arena. The recorded addresses supply only
// the relative displacement. Production identity checks read the back-pointer,
// generation, entity, retirement flag and slot again.
struct Body {
    alignas(16) std::array<unsigned char,0x4000> storage{};
    std::array<std::uintptr_t,2> slot{};
    standalone::guest_combat::Actor actor{};
    void Init(const BodyRow& row){
        actor={{reinterpret_cast<std::uintptr_t>(slot.data()),static_cast<unsigned>(row.generation)},row.id};
    }
    std::uintptr_t Place(const BodyRow& row,bool moved){
        const auto offset=0x2000+(moved?static_cast<std::int64_t>(row.after)-static_cast<std::int64_t>(row.before):0);
        Check(offset>=0&&offset+0xd0<=static_cast<std::int64_t>(storage.size()),"recorded body fits its private arena");
        const auto body=reinterpret_cast<std::uintptr_t>(storage.data()+offset);
        slot[1]=body;
        std::memcpy(reinterpret_cast<void*>(body+0x80),&actor.handle.slot,sizeof(actor.handle.slot));
        std::memcpy(reinterpret_cast<void*>(body+0x94),&actor.handle.generation,sizeof(actor.handle.generation));
        std::memcpy(reinterpret_cast<void*>(body+0xc0),&actor.id,sizeof(actor.id));
        return body;
    }
};
struct Case {
    static constexpr Id scope=244;
    Body partner{},infected{},physical{};
    pd::Mirror play{};
    pd::ReceivedStage received{};
    pd::Pair fresh{};
    nr_enemy::View roster{};
    nr_enemy::Binding mapped{};
    pd::Replay request{};
    pd::Waiting pending{};
    Id time{},leasedPartner{};
    unsigned lookups{};

    explicit Case(const Recording& c):time(c.decisionTick){
        partner.Init(c.partner);infected.Init(c.infected);physical.Init(c.physical);
        physical.Place(c.physical,false);
        pd::Pair prior{{c.run,c.encounter,1,c.spawner,c.host,static_cast<std::uint16_t>(c.occurrence)},c.guest,
                       partner.actor,infected.actor,partner.Place(c.partner,false),infected.Place(c.infected,false)};
        pd::Move intro{};
        intro.name=c.intro;intro.episode=c.episode;intro.serial=c.wire-1;intro.phase={c.root,c.root,c.phase-1};intro.witnessedPair=true;
        intro.hostId=c.host;intro.guestId=c.guest;intro.spawner=c.spawner;intro.ordinal=prior.enemy.occurrence;
        play.scope=scope;play.episode=intro.episode;play.pair=prior;play.last=intro;play.lastSignedPlayback=intro.serial;
        play.startedAt=c.arrival-453;play.accepted={0xb000,c.intro,{},13};
        received={scope,intro,prior,play.startedAt};
        fresh=prior;fresh.attackerBody=partner.Place(c.partner,true);fresh.defenderBody=infected.Place(c.infected,true);
        leasedPartner=fresh.attackerBody;
        roster.key=fresh.enemy;roster.peerId=fresh.peer;roster.alive=roster.peerAlive=roster.paired=true;
        mapped.actor=fresh.defenderBody;mapped.id=c.host;mapped.generation=fresh.defender.handle.generation;
        auto finish=intro;finish.name=c.finish;finish.serial=c.wire;finish.phase={c.root,c.intro,c.phase};
        finish.performers=pd::melee::NativePair{{c.finish,c.playerClip,c.playerActionGeneration,0},
                                               {c.finish,c.enemyClip,c.enemyActionGeneration,1}};
        request.scope=scope;request.unified=true;request.nativePlayerAttack=true;request.receivedAt=c.arrival;
        request.move=finish;request.pair=fresh;request.link.host=true;request.link.run=c.run;request.link.encounter=c.encounter;
        pending.move=finish;pending.arrival=c.arrival;
    }
    bool Prepare(){
        return pd::PrepareSignedStage(play,pending,request,received,{},[&](const pd::Replay& r,Id arrival){
            ++lookups;
            return rule::InWindow(arrival,time)&&leasedPartner==r.pair.attackerBody&&r.pair.attacker.Matches(leasedPartner)&&
                   pd::ResolvedSignedDefender(r.pair,r.move,r.link,roster,mapped,physical.slot[1]);
        });
    }
};

inline void Replay(const Recording& c,bool hostGrab){
    Case f(c);
    Check(f.play.pair.attackerBody!=f.fresh.attackerBody&&(f.play.pair.defenderBody!=f.fresh.defenderBody)==(c.infected.before!=c.infected.after)&&
          f.play.pair.attacker==f.fresh.attacker&&f.play.pair.defender==f.fresh.defender,"both registered bodies moved");
    Check(f.Prepare()&&f.lookups==1&&f.play.pair==f.fresh&&f.received.pair==f.fresh&&
          f.pending.trace.receivedPredecessorSerial==c.wire-1&&f.play.lastSignedPlayback==c.wire-1&&f.received.move.serial==c.wire&&
          f.pending.arrival==c.arrival,"same native occupants and original signed order reach the controller decision");
    unsigned calls{};
    const pd::Action exact{0x12340,c.finish,{},7};
    const auto sample=[&](const pd::Action& returned){
        pd::StageSample s{};
        s.reads={c.physical.id,c.partner.id,c.infected.id,{0,0,0,true},{0,0,0,true},{0,0,0,true}};
        if(hostGrab)s.reads.enemy=s.reads.local={nr_runner::Sid("npc-infected-front-standing-struggle-enter"),c.infected.id,c.physical.id,true};
        rule::Proof proof{};proof.stable=true;proof.playing=returned.instance!=0;
        if(returned.instance)s.playing=s.player=exact;
        s.decision=rule::Decide(s.reads,proof);
        return s;
    };
    const auto result=pd::PlaySignedStage(f.play,f.pending,f.request,sample,[&](pd::Action){
        ++calls;f.request.acceptedAt=f.time;return pd::vr::Submission{exact,false};
    },[&]{return f.time;},[](const pd::StageSample&){});
    if(hostGrab){
        Check(!calls&&result==pd::Result::Occupied&&f.play.lastSignedPlayback==c.wire-1,"the physical host keeps the real stalker grab");
        return;
    }
    Check(calls==1&&result==pd::Result::FreshPhase&&f.play.lastSignedPlayback==c.wire,"a free pair starts the signed chest stab once");
    Check(!f.Prepare()&&calls==1,"a repeated finish cannot play twice");
    auto end=f.request.move;end.serial=c.wire+1;end.ended=true;
    Check(pd::EndSignedInfected(f.play,Case::scope,end,f.fresh,[]{return false;})&&f.play.terminal.serial==c.wire+1,
          "the original signed end matches the current actor bodies");
}

inline void Run(){
    wchar_t path[MAX_PATH]{};
    if(!GetEnvironmentVariableW(L"NR_R244_STALKER_CHEST",path,MAX_PATH))return;
    std::ifstream in{std::filesystem::path(path)};
    Recording c{};
    in>>c.run>>c.encounter>>c.spawner>>c.occurrence>>c.host>>c.guest>>c.root>>c.intro>>c.finish
      >>c.playerClip>>c.enemyClip>>c.playerActionGeneration>>c.enemyActionGeneration>>c.arrival>>c.decisionTick;
    for(auto* row:{&c.partner,&c.infected,&c.physical})in>>row->id>>row->generation>>row->before>>row->after;
    Check(in&&c.partner.before!=c.partner.after&&c.infected.before!=c.infected.after&&c.physical.before==c.physical.after,
          "the signed r242 approach and stab include both moving performers and a separate host");
    standalone::infected_archetype::registry.Begin(Case::scope);
    standalone::infected_archetype::registry.Observe(Case::scope,c.spawner,nr_runner::Sid("infected-stalker"));
    Replay(c,false);Replay(c,true);
    const auto reject=[&](auto change){
        Case f(c);const auto saved=f.play.pair;
        change(f);
        Check(!f.Prepare()&&f.play.pair==saved&&f.received.pair==saved&&f.received.move.serial==2&&
              !f.pending.binding.scope,"an invalid relocation cannot commit either actor or advance order");
    };
    reject([](Case& f){++f.request.pair.attacker.handle.generation;});
    reject([](Case& f){++f.request.pair.defender.id;});
    reject([](Case& f){++f.roster.key.occurrence;});
    reject([](Case& f){f.partner.slot[1]=f.play.pair.attackerBody;});
    reject([](Case& f){f.infected.slot[1]=f.play.pair.defenderBody;});
    reject([](Case& f){f.leasedPartner=f.physical.slot[1];});
    reject([](Case& f){f.roster.peerKilled=true;});
    reject([](Case& f){f.time=f.pending.arrival+501;});
    reject([](Case& f){f.play.lastSignedPlayback=0;});
    reject([](Case& f){f.request.move.phase.previous=1;});
    reject([](Case& f){std::swap(f.request.move.performers->player.clip,f.request.move.performers->infected.clip);});
    reject([](Case& f){f.pending.nativeStartIssued=true;});
    Case guest(c);guest.request.link.host=false;guest.request.nativePlayerAttack=false;
    Check(guest.Prepare(),"the same signed terminal is eligible on the guest observer");
    reject([](Case& f){f.pending.submitted.returned.instance=0xb00;});
    auto other=c;other.spawner=standalone::runner_swing::Spawner;
    Case runner(other);Check(runner.Prepare()&&runner.lookups==1,"the registered terminal clips prove either infected archetype");
    std::puts("PASS r276 signed terminal relocation checks either seat, the original deadline and prior submission");
    std::puts("PASS r244 relocated stalker chest finishers rebind both roles before native playback and protect the host grab");
}
}
