#pragma once
#include "../src/engaged_wire.hpp"
#include "../src/lib/enemy/types.hpp"
#include "../src/engaged_native.hpp"
#include <stdexcept>
#include <source_location>

namespace engaged_tests {
namespace e=standalone::engaged;
inline void Check(bool ok,std::source_location at=std::source_location::current()){
    if(!ok)throw std::runtime_error("engaged infected interrupt regression at line "+std::to_string(at.line()));
}
inline bool expectSuppressed{};
inline void __fastcall NativeResponse(void* victim,void*,void*,std::uintptr_t,std::uintptr_t){
    const std::array<e::Id,2> controller{0,reinterpret_cast<e::Id>(victim)};
    Check(e::Reaction(reinterpret_cast<e::Id>(controller.data()),1)==expectSuppressed);
}
// The stock stand-in releases a hold only when the original reaction event and
// both outputs reach it. Run the identical call with the feature off and on.
inline bool grabbed{};
inline e::Id expectedEvent{},forwarded{};
inline unsigned char __fastcall ReleaseOnHit(e::Id,e::Id event,e::Id first,e::Id second){
    ++forwarded;
    if(event!=expectedEvent||first!=51||second!=72)return 0;
    grabbed=false;return 1;
}
inline void CheckGrabShot(e::Id victim,native_join::native::Handle shooter,unsigned kind,e::Id weapon,bool protectedHit){
    namespace mt=standalone::melee_trace;
    namespace gc=standalone::guest_combat;
    gc::WeaponAttack attack{};attack.Put(8,shooter);attack.Put(0x18,kind);attack.Put(0x20,weapon);attack.Put(0x40,50.f);
    gc::ReactionSource source{victim,reinterpret_cast<e::Id>(attack.data.data())};
    const std::array<e::Id,2> ctl{0,victim};
    auto* priorSource=gc::reactionSource.Set(&source);
    auto* previous=mt::original<mt::TakeHit>;mt::original<mt::TakeHit> =reinterpret_cast<void*>(&ReleaseOnHit);
    const auto priorGate=e::reactionGate;
    expectedEvent=reinterpret_cast<e::Id>(&ctl);
    for(bool feature:{false,true}){
        grabbed=true;forwarded=0;e::reactionGate=feature?&e::Reaction:nullptr;
        const bool block=feature&&protectedHit;
        const auto result=mt::HitHook(reinterpret_cast<e::Id>(ctl.data()),expectedEvent,51,72);
        Check(grabbed==block&&forwarded==1&&result==unsigned(!block));
    }
    e::reactionGate=priorGate;mt::original<mt::TakeHit> =previous;gc::reactionSource.Set(priorSource);
}
inline void NativeContacts(bool attackerHost){
    using namespace r34_weapon_tests;
    namespace mem=native_join::native;
    namespace guard=standalone::r20_off_guard;
    contextual_dodge_motion_tests::Image image;
    auto storage=std::make_unique<Fixture>(false);auto& f=*storage;Fixture::active=&f;
    NavigationActor otherPlayer{1,27};
    const auto& strike=strikes[0];const auto target=Target(strike);
    const auto table=image.base+guard::InfectedTable,entry=table+guard::OffGuardSlot;
    Check(VirtualAlloc(reinterpret_cast<void*>(entry&~e::Id{4095}),4096,MEM_COMMIT,PAGE_READWRITE)!=nullptr);
    mem::Write(entry,image.base+guard::OffGuardRva);mem::Write(f.enemies[0].Address(),table);
    mem::Write(f.Hp(0),image.base+gc::HealthVtable);
    mem::Write(image.base+0x41227b0,attackerHost?f.player.handle:otherPlayer.handle);
    mem::Write(image.base+0x41227c0,attackerHost?otherPlayer.handle:f.player.handle);
    const bool priorWorld=standalone::enemies::worldActive.exchange(true);
    const bool priorPractice=native_join::practiceProfile.exchange(false);
    const auto room=standalone::enemies::scopeVersion.load(),now=GetTickCount64();
    e::state.Route(room,true);
    const auto edge=[&](e::Stage type){e::state.Edge(room,target,!attackerHost,0,40,type,now,now);};
    edge(e::Stage::Attack);
    // Run the same constructor, debit, response wrapper and fiber binding the
    // host uses. The fixture substitutes only the game's native methods.
    const h::Event event{scope,1,target,strike.amount,h::Cause::WeaponMelee,0,{},strike.impact};
    const auto contact=[&](int before,int after,bool suppress){
        mem::Write(f.Hp(0)+0x40,before);expectSuppressed=suppress;
        h::MeleeApplication applied{};gc::ScopedDebit own(f.Hp(0));
        const auto writes=f.writes;
        Check(gc::ApplyWeaponAttack(Image,event,f.player.handle,reinterpret_cast<void*>(f.enemies[0].Address()),
            {Fixture::Init,Fixture::Destroy,Fixture::Debit,NativeResponse},[]{return true;},[]{return true;},applied));
        int hp{};Check(mem::Read(f.Hp(0)+0x40,hp)&&hp==after&&f.writes==writes+1&&applied.responseReturned);
    };
    contact(70,20,true);contact(50,0,false);
    const auto ranged=[&]{
        mem::Write(f.Hp(0)+0x40,31);
        const auto body=f.enemies[0].Address();
        CheckGrabShot(body,f.player.handle,0,nr_runner::Sid("pistol-beretta"),false);
        CheckGrabShot(body,f.player.handle,1,nr_runner::Sid("brick"),false);
        CheckGrabShot(body,f.player.handle,1,nr_runner::Sid("bottle"),false);
        CheckGrabShot(body,f.player.handle,1,standalone::player_shots::PipeBombItem,false);
        CheckGrabShot(body,f.player.handle,2,standalone::player_shots::ArrowExplosion,false);
        CheckGrabShot(body,f.player.handle,1,standalone::player_shots::ArrowExplosion,false);
        CheckGrabShot(body,f.player.handle,1,standalone::player_shots::TrapMineItem,false);
        CheckGrabShot(body,f.player.handle,2,nr_runner::Sid("pistol-beretta"),false);
        CheckGrabShot(body,f.player.handle,1,strike.impact.weapon,true);
        CheckGrabShot(body,f.player.handle,3,standalone::player_shots::ArrowExplosion,false);
    };
    ranged();
    edge(e::Stage::Hold);contact(70,20,true);ranged();contact(50,0,true);
    edge(e::Stage::End);contact(70,20,false);
    std::array<e::Id,40> definition{};std::array<e::Id,10> descriptor{};
    std::array<e::Id,6> playerTrack{},enemyTrack{};
    definition[0]=standalone::r97_melee::BackHeadStabFinisher;
    definition[2]=nr_runner::Sid("melee-player-finisher-with-intro");
    definition[0x68/8]=reinterpret_cast<e::Id>(playerTrack.data());
    descriptor[0]=reinterpret_cast<e::Id>(definition.data());
    auto selected=reinterpret_cast<e::Id>(descriptor.data());
    mem::Write(selected+8,f.player.handle);mem::Write(selected+24,f.enemies[0].handle);
    edge(e::Stage::Finisher);Check(e::Selection(selected));
    const auto priorGate=e::selectionGate;e::selectionGate=&e::Selection;
    Check(standalone::player_dodge::CommitImplementation(descriptor.data())==0);
    e::selectionGate=priorGate;
    definition[0x70/8]=reinterpret_cast<e::Id>(enemyTrack.data());
    playerTrack[4]=standalone::terminal_tracks::pairs[0][0];enemyTrack[4]=standalone::terminal_tracks::pairs[0][1];
    Check(!e::Selection(selected));
    const auto journal=e::gateJournal.Json();
    const auto checkDecision=[&](const char* reason,bool blocked){
        std::ostringstream expected;
        expected<<"\"path\":\"native finisher commit\",\"reason\":\""<<reason<<"\",\"ownerHost\":"<<int(!attackerHost)
                <<",\"attackerHost\":"<<int(attackerHost)<<",\"move\":"<<definition[0]<<",\"blocked\":"<<int(blocked);
        Check(journal.find(expected.str())!=std::string::npos);
    };
    checkDecision("suppressed",true);checkDecision("lethal",false);
    definition[0]=standalone::r97_melee::InfectedReactionNames[0];
    definition[2]=0;definition[0x70/8]=0;
    const auto oldTrace=e::traceGates.load();
    for(bool swapped:{false,true}){
        mem::Write(selected+8,swapped?f.enemies[0].handle:f.player.handle);
        mem::Write(selected+24,swapped?f.player.handle:f.enemies[0].handle);
        for(bool tracing:{false,true}){
            e::traceGates=tracing;
            edge(e::Stage::Attack);
            mem::Write(f.Hp(0)+0x40,20);
            Check(e::Selection(selected));
            edge(e::Stage::LethalFinisher);Check(e::Selection(selected));
            edge(e::Stage::End);
            edge(e::Stage::Attack);Check(e::Selection(selected));
            int hp{};Check(mem::Read(f.Hp(0)+0x40,hp)&&hp==20);
            mem::Write(f.Hp(0)+0x40,0);Check(!e::Selection(selected));
            edge(e::Stage::Hold);mem::Write(f.Hp(0)+0x40,20);Check(e::Selection(selected));
            edge(e::Stage::End);Check(!e::Selection(selected));
        }
    }
    e::traceGates=oldTrace;
    std::ostringstream reaction;
    reaction<<"\"path\":\"native reaction commit\",\"reason\":\"suppressed\",\"ownerHost\":"<<int(!attackerHost)
            <<",\"attackerHost\":"<<int(attackerHost)<<",\"move\":"<<definition[0]<<",\"blocked\":1}";
    Check(e::gateJournal.Json().find(reaction.str())!=std::string::npos);
    e::state.Route(0,false);standalone::enemies::worldActive=priorWorld;
    native_join::practiceProfile=priorPractice;Fixture::active=nullptr;
}
inline void SignedStages(){
    namespace m=standalone::r97_melee;
    namespace a=standalone::infected_archetype;
    const auto root=nr_runner::Sid("switchblade-light-attack-1-hit");
    const e::Id room=71;e::state.Route(room,true);
    auto move=contextual_dodge_motion_tests::Opening(0);
    a::registry.Begin(room);a::registry.Observe(room,move.spawner,a::Sid("infected-runner"));
    move.name=root;move.witnessedPair=true;
    m::Messages stages(m::Stream::PlayerDodges);
    const auto episode=stages.Publish(room,100,move);
    Check(episode&&e::state.Find(room,true,move.hostId,101).ownerHost);
    const e::Target stageTarget{move.spawner,move.ordinal,move.guestId,move.hostId};
    const auto savedTrace=e::traceGates.load();
    for(bool tracing:{false,true}){
        e::traceGates=tracing;
        const auto decide=[&](bool lineage,bool lethal){
            return e::SignedStageBlocked(room,true,move.hostId,101,33,root,stageTarget,e::Input::Melee,lineage,lethal);
        };
        Check(!decide(false,false)&&decide(true,false)&&!decide(true,true));
    }
    e::traceGates=savedTrace;
    const auto rows=e::gateJournal.Json();
    for(const char* reason:{"no signed melee lineage","suppressed","lethal"}){
        std::ostringstream expected;
        expected<<"\"path\":\"signed player stage\",\"reason\":\""<<reason<<"\",\"ownerHost\":1,\"attackerHost\":0,\"move\":"
                <<root<<",\"blocked\":"<<int(std::string_view(reason)=="suppressed");
        Check(rows.find(expected.str())!=std::string::npos);
    }
    move.name=m::InfectedReactionNames[0];move.phase={root,root,1};move.episode=episode;
    Check(m::SignedMeleeFlinch(move));
    move.witnessedPair=false;Check(!m::SignedMeleeFlinch(move));move.witnessedPair=true;
    move.phase={};Check(!m::SignedMeleeFlinch(move));
    move.phase={m::PlayerDodgeRoot,m::PlayerDodgeRoot,1};Check(!m::SignedMeleeFlinch(move));
    move.phase={root,root,1};move.ended=true;Check(!m::SignedMeleeFlinch(move));
    move.name=root;move.phase={};Check(stages.Publish(room,103,move));
    Check(!e::state.Find(room,true,move.hostId,104).target);
    e::Target target{move.spawner,move.ordinal,move.guestId,move.hostId};
    e::RefusedStage(room,82,target);
    Check(e::WasRefused(room,82,target)&&!e::WasRefused(room,83,target)&&!e::WasRefused(room+1,82,target));
    ++target.occurrence;Check(!e::WasRefused(room,82,target));
    e::state.Route(0,false);
}
inline void Run(){
    SignedStages();
    NativeContacts(false);NativeContacts(true);
    constexpr e::Target enemy{411,3,90,501},other{412,3,91,502};
    constexpr e::Id room=17;
    for(bool hostPlayer:{false,true}){
        e::State s;s.Route(room,true);
        const auto stage=[&](e::Stage type,unsigned lane,e::Id ep,e::Id at){
            s.Edge(room,enemy,hostPlayer,lane,ep,type,at,at);
        };
        const auto hit=[&](e::Input in,bool killer,e::Id now){
            return e::Suppress(s.Find(room,true,enemy.hostId,now),!hostPlayer,in,killer);
        };
        stage(e::Stage::Attack,1,7,100);
        Check(hit(e::Input::Melee,false,101)&&!hit(e::Input::Melee,true,102));
        Check(!e::Suppress(s.Find(room,true,enemy.hostId,103),hostPlayer,e::Input::Melee,false));
        Check(!s.Find(room,true,other.hostId,103).target);
        s.Edge(room,enemy,!hostPlayer,0,12,e::Stage::Melee,104,104);
        Check(hit(e::Input::Melee,false,104));
        stage(e::Stage::End,1,6,105);Check(hit(e::Input::Melee,false,105));
        stage(e::Stage::End,1,7,106);Check(!hit(e::Input::Melee,false,106));
        stage(e::Stage::Finisher,0,15,110);
        Check(hit(e::Input::Finisher,false,111)&&!hit(e::Input::Finisher,true,111));
        s.Edge(room,enemy,!hostPlayer,3,14,e::Stage::LethalFinisher,112,112);
        const auto takeover=s.Find(room,true,enemy.hostId,112);
        Check(takeover.terminal&&takeover.ownerHost!=hostPlayer);
        stage(e::Stage::End,0,15,112);
        Check(s.Find(room,true,enemy.hostId,112).terminal);
        s.Death(room,enemy);Check(!hit(e::Input::Melee,false,112));
        stage(e::Stage::Pair,0,16,120);stage(e::Stage::Hold,3,100,122);
        Check(hit(e::Input::Melee,false,123)&&hit(e::Input::Finisher,false,123));
        s.Edge(room,enemy,!hostPlayer,0,41,e::Stage::LethalFinisher,124,124);
        Check(s.Find(room,true,enemy.hostId,124).hold);
        stage(e::Stage::Escape,3,100,125);Check(!s.Find(room,true,enemy.hostId,126).target);
        stage(e::Stage::Attack,1,18,140);stage(e::Stage::Dodge,0,200,141);
        Check(!hit(e::Input::Melee,false,142));
        stage(e::Stage::Melee,0,20,200);Check(!hit(e::Input::Melee,false,2200));
        s.Snapshot(room,2200);Check(!s.Find(room,true,enemy.hostId,2201).target);
        stage(e::Stage::Melee,0,23,2300);
        Check(!s.Find(room+1,true,enemy.hostId,2301).target);
        e::enabled=false;Check(!hit(e::Input::Melee,false,2301));e::enabled=true;
    }
    // Exercise the production snapshot encoder, MAC verification, receiver and replay fence.
    nr_enemy::Link link{101,202,3,4,1000,true,true,true};
    e::state.Route(room,true);
    e::state.Edge(room,enemy,true,1,90,e::Stage::Pair,1000,1000);
    std::vector<std::uint8_t> packet;
    const auto sign=[](e::Bytes b){std::array<std::uint8_t,32> mac{};for(auto c:b)mac[0]^=c;return mac;};
    const auto verify=[&](e::Bytes b,e::Bytes tag){const auto mac=sign(b);return std::equal(tag.begin(),tag.end(),mac.begin());};
    const auto send=[&](e::Bytes b){packet.assign(b.begin(),b.end());};
    e::Send(link,room,1000,sign,send,[](e::Target){return false;});
    auto start=packet;
    e::state.Edge(room,enemy,true,1,90,e::Stage::End,1041,1041);
    e::Send(link,room,1041,sign,send,[](e::Target){return false;});
    link.host=false;e::state.Route(room,false);
    auto corrupted=start;corrupted.back()^=1;
    Check(!e::Receive(corrupted,link,room,1050,verify));
    Check(e::Receive(start,link,room,1050,verify));
    Check(e::Suppress(e::state.Find(room,false,90,1051),false,e::Input::Melee,false));
    const auto committed=e::state.Find(room,false,90,1051);
    Check(committed.committed&&!committed.hold&&!committed.terminal&&
          e::Suppress(committed,false,e::Input::Finisher,true));
    Check(!e::state.Find(room,false,90,1300).target);
    Check(e::Receive(packet,link,room,1060,verify)&&e::Receive(start,link,room,1070,verify));
    Check(!e::state.Find(room,false,90,1071).target);
    {
        namespace fo=standalone::fight_owner;
        const auto owner=[&](e::Id now){return fo::book.Find(room,false,enemy.guestId,now).owner;};
        fo::book.Stage(room,enemy,false,1,false,false,1100,1100);
        fo::book.Stage(room,enemy,true,1,false,false,1150,1150);
        link.host=true;e::state.Route(room,true);
        e::Send(link,room,1200,sign,send,[](e::Target){return false;});
        const auto fights=packet;
        link.host=false;e::state.Route(room,false);
        Check(owner(1210)==fo::Player::Host);
        auto bad=fights;bad.back()^=1;
        Check(!e::Receive(bad,link,room,1210,verify)&&owner(1210)==fo::Player::Host);
        for(std::size_t cut=1;cut<=fights.size();++cut){
            // A correctly signed short packet must fail on its own length.
            std::vector<std::uint8_t> part(fights.begin(),fights.begin()+(fights.size()-cut));
            if(part.size()>e::Mac){
                part.resize(part.size()-e::Mac);const auto mac=sign(part);part.insert(part.end(),mac.begin(),mac.end());
            }
            Check(!e::Receive(part,link,room,1210,verify));
        }
        Check(owner(1210)==fo::Player::Host&&e::Receive(fights,link,room,1210,verify)&&owner(1211)==fo::Player::Guest);
        std::puts("PASS r823 the signed host decision names the fight owner on the guest");
    }
    e::state.Route(0,false);
    const auto gates=e::gateJournal.Json();
    for(const auto* reason:{"suppressed","lethal","no published window"})
        Check(gates.find(std::string("\"reason\":\"")+reason+"\"")!=std::string::npos);
    std::puts("PASS opposing native flinches yield in either role and lethal finishers preserve committed pairs");
    std::puts("PASS native finisher gate records the selected move and decision for either attacker");
    std::puts("PASS engaged reaction decisions identify the native gate and matched contact window");
    std::puts("PASS opposing ordinary melee preserves a grab while excluded weapon reactions pass on both seats");
    std::puts("PASS signed host engagement preserves damage and lethal finishers on both seats");
}
}

