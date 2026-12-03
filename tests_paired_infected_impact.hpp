#pragma once
#include "tests_physical_infected_melee.hpp"

namespace paired_infected_impact_tests {
using namespace contextual_dodge_motion_tests;
namespace draw=standalone::infected_melee_draw;
namespace pd=standalone::player_dodge;
namespace ea=standalone::enemy_animation;
namespace guard=standalone::r20_off_guard;
using Scene=physical_infected_melee_tests::Scene;

struct Allocation {
    alignas(16) std::array<std::byte,0x1140> object{};
    std::array<std::uintptr_t,2> slot{};
};

// Drive the guest draw and the post-animation callback through the same pair
// of controllers. Each selected allocation has its own generation and slot.
inline void Replay(const char* impactName,unsigned seat,bool host,Id assetKind=0,bool changeDuringRead=false){
    static Id nextScope=121000;
    Scene s;
    const auto scope=++nextScope;
    s.Performer(seat);
    standalone::enemies::scopeVersion=scope;s.map.scope=scope;
    const auto predicate=s.f.image.base+guard::InfectedTable+guard::OffGuardSlot;
    Require(VirtualAlloc(reinterpret_cast<void*>(predicate&~std::uintptr_t{4095}),4096,MEM_COMMIT,PAGE_READWRITE)!=nullptr,
            "infected type page");
    Put(predicate,s.f.image.base+guard::OffGuardRva);
    auto link=s.session.link;link.host=host;
    const auto id=s.map.id,peer=s.map.peerId,name=nr_runner::Sid(impactName);
    const auto actor=mem::Player(seat);
    const pd::Pair pair{s.track.key,peer,standalone::guest_combat::Identify(actor),{s.f.enemyHandle,id},actor,s.body};
    const standalone::r97_roots::Key key{scope,s.map.spawner,s.map.occurrence};
    const auto previous=standalone::r97_commands::nativeVictimPose.exchange(draw::Owns);
    const auto attached=[&]{
        return draw::WithAttached(key,s.body,id,peer,s.map.generation,host,false,[](const auto&){});
    };
    unsigned writes{};
    const auto checkDraw=[&](bool selected){
        Require(attached()==selected,"both current native controllers decide this local impact");
        Require(draw::Owns(key,s.body,id,peer,s.map.generation,false)==(selected&&!host),"guest command job ownership");
        const auto before=writes;
        const bool wrote=ea::CommitGuestCore(s.map,[&]{++writes;return true;});
        Require(wrote==(!selected||host)&&writes==before+unsigned(wrote),"final guest skeleton ownership");
    };
    const auto evaluate=[&]{
        auto before=pd::playerMeleeJournal.Json();
        if(assetKind){
            Put(s.body+0x130,physical_infected_melee_tests::At(31.25f));
            Put(actor+0x130,physical_infected_melee_tests::At(31.75f));
            if(changeDuringRead){
                static std::uintptr_t slot{};
                slot=Address(s.npcController)+0x18;
                physical_infected_melee_tests::Actor::afterRead=[](){Put(slot,mem::Handle{});};
            }
        }
        const auto saved=draw::CurrentHandle(s.f.image.base,s.body);
        draw::Evaluated(key,s.body,id,peer,s.map.generation,host);
        auto after=pd::playerMeleeJournal.Json();
        const auto event=after.rfind(seat?"copy-infected-action-evaluated":"owner-infected-action-evaluated");
        Require(before!=after&&event!=std::string::npos,"the selected seat recorded an evaluated impact");
        if(assetKind){
            const auto row=after.substr(event);
            Require((row.find("meleeBodyPositions")!=std::string::npos)==!changeDuringRead,
                    "body positions require the same action through both reads");
            if(!changeDuringRead)Require(row.find("\"enemy\":[31.250000")!=std::string::npos&&
                row.find("\"player\":[31.750000")!=std::string::npos,"evaluated actor positions retain both identities");
            else Require(!physical_infected_melee_tests::Actor::afterRead,"changed action at the first position read");
            s.NpcAction(saved);
        }
        draw::Evaluated(key,s.body,id,peer,s.map.generation,host);
        Require(after==pd::playerMeleeJournal.Json(),"one evaluation receipt per signed phase");
    };

    using Definition=decltype(s.f.definition);
    Definition flinchDefinition{},impactDefinition{};
    const Id flinch=physical_infected_melee_tests::flinch;
    const bool bash=name==nr_runner::Sid("switchblade-stun-breaker-bash-hit");
    flinchDefinition[0]=flinch;
    impactDefinition[0]=name;
    const Id kind=assetKind?assetKind:nr_runner::Sid(bash?"unsorted":"melee-player-synced-hit");
    impactDefinition[0x10/8]=kind;
    impactDefinition[0x68/8]=117;impactDefinition[0x70/8]=119;
    const auto make=[&](Allocation& target,Definition& def,unsigned generation,bool twoActors){
        target.object=s.f.action;
        const auto at=Address(target.object);
        target.slot={0,at};
        Put(at+0x80,Address(target.slot));Put(at+0x94,generation);Put(at+0xd18,rootLineage);
        Put(at+0xe90,Address(def));
        Put(at+0x1108,twoActors?pair.attacker.handle:mem::Handle{});Put(at+0x1118,pair.defender.handle);
        return pd::Action{at,def[0],rootLineage,generation};
    };
    const auto select=[&](Allocation& alloc,const pd::Action& action){
        const mem::Handle selected{Address(alloc.slot),action.generation};
        Put(Address(s.f.controller)+0x130,selected);s.NpcAction(selected);
        Put(Address(s.f.playerRow)+0x10,action.instance);Put(Address(s.f.enemyRow)+0x10,action.instance);
    };
    Allocation reaction{},first{},second{},third{};
    const auto flinching=make(reaction,flinchDefinition,51,false);
    const auto opening=make(first,impactDefinition,52,true);
    const auto replacement=make(second,impactDefinition,53,true);
    const auto last=make(third,impactDefinition,54,true);
    pd::Move move{};move.episode=scope;move.witnessedPair=true;move.name=flinch;
    move.hostId=host?id:peer;move.guestId=host?peer:id;move.spawner=s.map.spawner;move.ordinal=s.map.occurrence;
    select(reaction,flinching);
    pd::NoteNativeVictim(link,scope,seat,pair,move,flinching);
    checkDraw(true);
    select(first,opening);move.name=name;move.phase={flinch,flinch,1};
    // R120 protected the reaction only; the subsequent native action already
    // owns both bodies here, before the impact's signed stage is registered.
    checkDraw(false);
    auto wrong=move;++wrong.guestId;
    pd::NoteNativeVictim(link,scope,seat,pair,wrong,opening);checkDraw(false);
    pd::NoteNativeVictim(link,scope,seat,pair,move,opening);
    const auto accepted=draw::Status();
    pd::NoteNativeVictim(link,scope,seat,pair,move,opening);
    Require(draw::Status()==accepted,"duplicate signed phase cannot register another impact");
    checkDraw(true);evaluate(); // first shared sample in Jackson
    select(second,replacement);checkDraw(true); // +625 ms
    std::array<std::uintptr_t,2> playerSlot{0,actor},enemySlot{0,s.body};
    const mem::Handle playerAlias{Address(playerSlot),pair.attacker.handle.generation};
    const mem::Handle enemyAlias{Address(enemySlot),pair.defender.handle.generation};
    Put(Address(s.f.playerRow)+0xd0,playerAlias);Put(Address(s.f.enemyRow)+0x1c0,enemyAlias);
    Put(replacement.instance+0x1108,playerAlias);Put(replacement.instance+0x1118,enemyAlias);checkDraw(true);
    enemySlot[1]=actor;checkDraw(false);enemySlot[1]=s.body;
    Put(Address(s.f.playerRow)+0xd0,pair.attacker.handle);Put(Address(s.f.enemyRow)+0x1c0,pair.defender.handle);
    const auto staleKey=standalone::r97_roots::Key{scope+1,key.spawner,key.occurrence};
    Require(!draw::WithAttached(staleKey,s.body,id,peer,s.map.generation,host,false,[](const auto&){}),"expired scope");
    Put(replacement.instance+0x10f0,std::uintptr_t{});checkDraw(false);
    Put(replacement.instance+0x10f0,Address(s.f.enemyRow));checkDraw(true);
    Put(replacement.instance+0x1128,pair.attacker.handle);checkDraw(false);
    Put(replacement.instance+0x1128,mem::Handle{});
    Put(replacement.instance+0xd18,directionLineage);checkDraw(false);
    Put(replacement.instance+0xd18,rootLineage);checkDraw(true);
    Put(Address(s.f.resource)+0x58,18u);checkDraw(false);Put(Address(s.f.resource)+0x58,17u);
    Put(Address(s.f.controller)+0x130,mem::Handle{Address(first.slot),opening.generation});checkDraw(false);
    select(third,last);checkDraw(true); // +891 ms
    auto otherMove=move;++otherMove.guestId;++otherMove.phase.index;
    draw::AdvanceImpact(scope,seat,otherMove,link);checkDraw(true);
    auto otherDef=impactDefinition;Put(last.instance+0xe90,Address(otherDef));checkDraw(false);
    Put(last.instance+0xe90,Address(impactDefinition));
    impactDefinition[0x78/8]=125;checkDraw(false);impactDefinition[0x78/8]=0;
    impactDefinition[0x120/8]=1;checkDraw(false);impactDefinition[0x120/8]=0;
    impactDefinition[0x70/8]=0;checkDraw(false);impactDefinition[0x70/8]=119;
    impactDefinition[0x10/8]=nr_runner::Sid("unsorted");
    checkDraw(bash);impactDefinition[0x10/8]=kind;
    s.NpcAction({});checkDraw(false);checkDraw(false); // both Jackson release samples
    // Even if the slot reuses the old address, a changed generation is a new object.
    Put(opening.instance+0x94,opening.generation+1);
    auto reused=opening;++reused.generation;select(first,reused);checkDraw(false);
    Put(opening.instance+0x94,opening.generation);
    select(second,replacement);checkDraw(true);
    auto advance=move;
    if(seat)advance.ended=true;else{++advance.phase.index;advance.name=nr_runner::Sid("switchblade-light-attack-3");}
    draw::AdvanceImpact(scope,seat,advance,link);checkDraw(false);
    select(first,opening);checkDraw(true);
    s.NpcAction({});checkDraw(false);
    standalone::r97_commands::nativeVictimPose=previous;
}
inline void Run(){
    for(const auto name:{"ellie-2h-blunt-sprinting-attack-hit-1-inf","switchblade-dodge-back-attack-1-hit-inf",
                         "switchblade-light-attack-1-hit-inf","switchblade-light-attack-2-hit-inf",
                         "switchblade-light-attack-3-hit-inf","switchblade-light-attack-4-hit-inf",
                         "switchblade-stun-breaker-left-slash-hit","switchblade-stun-breaker-bash-hit"})
        for(bool host:{false,true})for(unsigned seat:{0u,1u})Replay(name,seat,host);
    std::puts("PASS r121 paired infected impact drawing across three native actions and release on both seats and roles");
}
}
