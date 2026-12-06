#pragma once
#include "../src/ordinary_locator.hpp"
#include "stalker_swings.hpp"

namespace r248_stalker_tests {
namespace loc=standalone::ordinary_locator;
namespace vr=standalone::victim_roots;
using Id=std::uint64_t;

inline loc::Pose ReadPose(std::istream& input){
    loc::Pose result{{0,0,0,1},{0,0,0,1}};
    input>>result.position[0]>>result.position[1]>>result.position[2];
    Check(bool(input),"three recorded coordinates");return result;
}
inline void Navigation(std::istream& input){
    Id before{},after{};input>>before>>after;
    const auto rig=ReadPose(input);auto stock=ReadPose(input);
    const auto priorHost=ReadPose(input),host=ReadPose(input);
    stock.rotation={0,1,0,0};
    Check(after==before+1&&loc::Metres(rig,stock)>21.f&&loc::Metres(priorHost,host)<.054f,"verified paired navigation edge");
    loc::StalkerChaseHandoff chase{};loc::Pose shown{};
    loc::StalkerDrawHistory draws{};draws.Observe(before,rig);draws.Observe(after,stock);
    const auto previous=draws.Near(after,host);
    Check(previous&&loc::Metres(*previous,rig)<.001f&&!draws.Near(after+1,host),"retain the last displayed frame even if stock evaluates first");
    Check(chase.Place(*previous,stock,host,after,8,16000,true,shown)&&shown.rotation==stock.rotation&&
          loc::Metres(shown,host)<.001f&&loc::Metres(shown,rig)<.30f,"guest keeps the host chase through the real parked result");
    std::cout<<"r248 recorded guest step metres "<<loc::Metres(shown,rig)<<" host error "<<loc::Metres(shown,host)<<"\n";
    auto target=host;auto shownBefore=shown;
    for(unsigned i=1;i<=64;++i){
        target.position[0]+=.04f;
        Check(chase.Place(shownBefore,stock,target,after+i,8+i,16000*(i+1),false,shown)&&
              loc::Metres(shown,target)<.001f&&shown.rotation==stock.rotation,"one second of stale local navigation follows the moving host");
        shownBefore=shown;
    }
    auto prior=chase;
    Check(!chase.Place(shown, target,target,after+65,73,1056000,false,shown)&&!chase.frame,"stock takes back a coherent position");
    auto jump=target;jump.position[0]+=12;
    Check(!prior.Place(shown,stock,jump,after+65,73,1056000,false,shown)&&!prior.frame,"a genuine host relocation breaks the bridge");
    Check(!chase.Place(rig,stock,host,after,8,16000,false,shown)&&!chase.Place(stock,stock,host,after,8,16000,true,shown),
          "an unwitnessed handoff or an already distant display cannot take over");
    auto arm=[&]{Check(chase.Place(rig,stock,host,after,8,16000,true,shown),"fresh handoff armed");};
    arm();Check(!chase.Place(rig,stock,host,after+1,7,15000,false,shown),"older packet retires handoff");
    arm();Check(!chase.Place(rig,stock,host,after+4,9,32000,false,shown),"missing draw continuity retires handoff");
    std::puts("PASS r248 P2 stalker chase handoff at frames 18010 and 18011");
}

inline void FollowUp(std::istream& input){
    Id enemy{},peer{},episode{},root{},strike{},tell{},combo{},playerEpisode{},playerWire{},flinch{},flinchAt{},receiptAt{};
    std::uint16_t occurrence{};std::array<Id,8> wires{};
    input>>enemy>>peer>>occurrence>>episode>>root>>strike>>tell>>combo>>playerEpisode>>playerWire>>flinch>>flinchAt>>receiptAt;
    for(auto& w:wires)input>>w;
    Check(bool(input)&&episode==34&&playerEpisode==61&&receiptAt-flinchAt==469&&wires.front()==55&&wires.back()==62,
          "identified infected and player channels and original timing");
    stalker_swing_tests::Observer o{enemy,peer,root,occurrence};
    o.host.now+=2000;o.guest.now+=2000;
    stalker_branch_tests::Advertise(o.host,o.guest,true);stalker_branch_tests::Advertise(o.guest,o.host,true);
    auto opening=o.mirror.signedStage;
    opening.episode=opening.serial=episode;
    o.mirror={};o.local={};o.starts=0;
    Check(o.Apply(opening),"open recorded stalker sequence");
    for(auto [name,serial]:{std::pair{strike,Id{42}},std::pair{tell,Id{47}}}){
        auto stage=o.Measure(name);stage.episode=episode;stage.serial=serial;
        Check(o.Apply(stage)&&o.mirror.signedStage.name==name,"P1 accepted the recorded signed predecessor");
    }
    auto swing=o.Measure(combo);swing.episode=episode;swing.serial=wires.front();
    vr::Pair hit=o.actors;std::swap(hit.attacker,hit.defender);std::swap(hit.attackerBody,hit.defenderBody);
    vr::Move player{};player.episode=playerEpisode;player.serial=playerWire;player.hostId=enemy;player.guestId=peer;
    player.spawner=o.actors.enemy.spawner;player.ordinal=occurrence;player.name=flinch;
    const vr::Action copied{9000,flinch,{44,1,6},91};
    auto& m=o.mirror;const auto scope=o.host.scope;
    Check(!m.RememberCopiedFlinch(scope,player,o.actors,copied,flinchAt)&&m.RememberCopiedFlinch(scope,player,hit,copied,flinchAt),
          "only P2's copied defender flinch bound to the currently accepted tell is eligible");
    o.local=copied;
    unsigned releases{};
    const auto release=[&](const vr::Action& a){Check(a==o.local,"ends the exact native flinch");++releases;o.local={};return true;};
    const auto free=[] {return true;};
    auto reused=copied;++reused.generation;
    auto other=o.actors;++other.enemy.id;
    auto ended=swing;ended.ended=true;
    auto stale=swing;stale.serial=m.signedStage.serial;
    Check(!m.YieldCopiedFlinch(scope,o.actors,swing,reused,receiptAt,free,release)&&
          !m.YieldCopiedFlinch(scope,other,swing,copied,receiptAt,free,release)&&
          !m.YieldCopiedFlinch(scope+1,o.actors,swing,copied,receiptAt,free,release)&&
          !m.YieldCopiedFlinch(scope,o.actors,ended,copied,receiptAt,free,release)&&
          !m.YieldCopiedFlinch(scope,o.actors,stale,copied,receiptAt,free,release)&&
          !m.YieldCopiedFlinch(scope,o.actors,swing,copied,flinchAt+1501,free,release)&&
          !m.YieldCopiedFlinch(scope,o.actors,swing,copied,receiptAt,[]{return false;},release)&&!releases,
          "wrong allocation, enemy, room, late message, physical contact and death preserve the native action");
    const auto starts=o.starts;
    auto pending=m;
    auto provisional=copied;provisional.lineage={};
    Check(pending.RememberCopiedFlinch(scope,player,hit,provisional,flinchAt)&&
          pending.YieldCopiedFlinch(scope,o.actors,swing,copied,receiptAt,free,[](const auto&){return true;}),
          "the same allocation can finish initializing its native sequence after the original readback");
    auto differentSequence=copied;++differentSequence.lineage.id;
    Check(!m.YieldCopiedFlinch(scope,o.actors,swing,differentSequence,receiptAt,free,release),"a conflicting identified sequence keeps control");
    const standalone::melee_query::Reading clear{0,0,0,true},ownGrab{1,33,enemy,true},foreign{1,111,222,true};
    Check(!vr::PlayersFreeForSwing(ownGrab,clear,enemy,33,o.actors.defender.id)&&
          !vr::PlayersFreeForSwing(clear,foreign,enemy,33,o.actors.defender.id)&&
          vr::PlayersFreeForSwing(clear,clear,enemy,33,o.actors.defender.id),"protect physical grab and foreign partner contact");
    for(const auto serial:wires){
        swing.serial=serial;
        m.YieldCopiedFlinch(scope,o.actors,swing,o.local,receiptAt,free,release);
        o.Apply(swing);
    }
    Check(releases==1&&o.starts==starts+1&&m.stage==3&&m.action.name==combo,"eight refreshes play one signed follow-up");
    std::puts("PASS r248 P1 stalker upward follow-up after the copied chest flinch on wires 55-62");
}
inline void Run(){
    wchar_t path[MAX_PATH]{};
    if(!GetEnvironmentVariableW(L"NR_R248_STALKER",path,MAX_PATH))return;
    std::ifstream in{std::filesystem::path(path)};
    Navigation(in);FollowUp(in);in>>std::ws;Check(in.eof(),"consumed both archived cases");
}
}
