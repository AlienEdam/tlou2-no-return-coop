#pragma once
#include "../src/melee_arguments.hpp"
#include "../src/command_wire.hpp"
#include "../src/victim_phase.hpp"
#include "../src/pair_clock.hpp"
#include "enemies.hpp"
void R17NativeVictimPlayback();
namespace r17_root_fixture {
using Infected=enemy_fixture::InfectedActor;
inline void* __fastcall Solve(void* instanceRoot,unsigned index){
    auto* instance=static_cast<std::uint8_t*>(instanceRoot)-0x40;
    std::uint64_t* mask{};nr_enemy::pose::NativePose* worlds{};
    std::memcpy(&mask,instance+0xa0,sizeof(mask));std::memcpy(&worlds,instance+0xe8,sizeof(worlds));
    standalone::player_math::Matrix matrix{};std::memcpy(matrix.data(),instanceRoot,sizeof(matrix));
    for(unsigned i=0;i<=index;++i){
        const float distance=float(i+1);
        for(unsigned k=0;k<3;++k)worlds[i].position[k]=matrix[12+k]+matrix[k]*distance;
        worlds[i].position[3]=1;*mask|=1ULL<<i;
    }
    return worlds+index;
}
inline void RenderAndRestore(){
    namespace a=standalone::enemy_animation;namespace math=standalone::player_math;namespace rt=standalone::r97_roots;
    Infected npc(false);const auto oldRead=a::readNativeRoot;const auto oldSolver=a::worldJoint;
    a::readNativeRoot=&Infected::Read;a::worldJoint=&Solve;
    const auto now=GetTickCount64();
    auto stock=enemy_fixture::MovingInfected(false);Infected::Write(npc.body.data(),&stock);
    auto matrix=math::MatrixFrom({stock.position,stock.rotation});matrix[13]+=.4f;
    Infected::Put(npc.instance,0x40,matrix);const auto original=matrix;
    const a::Map map{Infected::Address(npc.body),111,54,101,100,11,0,987,Infected::Address(npc.handle)};
    std::array<a::Map,a::Slots> mapped{};mapped[0]=map;a::MapActors(mapped,1,true);a::activeScope=map.scope;a::active=true;
    auto& slot=a::slots[0];
    const rt::Pose remote{{31,5,13,1},{0,1,0,0}};
    std::array<float,8> previousFrame{},turnedFrame{};
    Check(standalone::victim_root::Spacing({{0,0,0,1},{0,0,0,1}},{{1,0,2,1},{0,0,0,1}},previousFrame)&&
          standalone::victim_root::Spacing(remote,{{30,5,11,1},{0,1,0,0}},turnedFrame)&&previousFrame==turnedFrame,
          "the same attacker-victim formation has the same local offset and facing after a half-turn and translation");
    Check(a::PlaceVictimRoot(slot,map,Infected::Address(npc.handle),remote,now),"the verified NPC post-blend buffer accepts the sampled victim draw root");
    std::memcpy(matrix.data(),npc.instance.data()+0x40,sizeof(matrix));
    Check(matrix[12]==31.f&&std::fabs(matrix[13]-5.4f)<.001f&&matrix[0]==-1.f&&npc.worlds[2].position[0]==28.f&&
          npc.Position().position==stock.position&&npc.Position().rotation==stock.rotation,
          "a rotated and displaced victim visibly moves its solved world joint while P1's physical actor stays at its own position and angle");
    // The pre-native callback must also restore a released mapping after the encounter or actor map clears.
    a::active=false;a::MapActors({},0,true);
    a::Render(npc.callback.data(),8,true);
    std::memcpy(matrix.data(),npc.instance.data()+0x40,sizeof(matrix));
    Check(matrix==original&&npc.worlds[2].position[0]==stock.position[0]+3.f&&npc.Position().position==stock.position&&
          a::pendingRootViews.load()==0,"the next native job restores the original skeleton matrix and derived worlds after release");
    a::MapActors(mapped,1,true);a::active=true;
    Check(a::PlaceVictimRoot(slot,map,Infected::Address(npc.handle),remote,now),"another qualifying victim visual can start");
    auto newer=original;newer[12]+=1;Infected::Put(npc.instance,0x40,newer);
    a::Render(npc.callback.data(),8,true);std::memcpy(matrix.data(),npc.instance.data()+0x40,sizeof(matrix));
    Check(matrix==newer&&!a::pendingRootViews,"release preserves a newer renderer-owned matrix of the same generation");
    a::active=false;a::MapActors({},0,true);a::readNativeRoot=oldRead;a::worldJoint=oldSolver;
}
}
inline void R17VictimCommandUnits(){
    {
        namespace pc=standalone::pair_clock;
        using Clock=standalone::r97_roots::Clock;
        const standalone::r97_commands::Phase phase{{11,31,0,3},4,51,61,0x1100,8,true,{71,0x2200,9}};
        pc::Presented proof{phase,7};
        Check(!proof.Record(6,0x2200,9,100,10)&&!proof.Record(7,0x2200,8,100,10)&&
              proof.Record(7,0x2200,9,100,10)&&!proof.Record(7,0x2200,9,90,11),
              "only a verified presentation of the current P2 actor advances its clock");
        auto next=phase;++next.key.episode;
        Check(proof.Read(phase,9)==100&&proof.Read(phase,110)==100&&!proof.Read(phase,111)&&!proof.Read(next,11),"other episodes and stale attacker poses fall back");
        constexpr std::int64_t wrap=1LL<<32;
        Clock clock{wrap-20000,wrap+20000,wrap-100000},previous{};
        Check(pc::Follow(clock,previous,3*wrap-2000,100000)&&clock.first==wrap-2000&&clock.last==clock.first,
              "a displayed partner frame before the 32-bit wrap drives the victim at the same source time");
        clock={wrap-20000,wrap+20000,wrap-110000};
        Check(!pc::Follow(clock,previous,0,100000)&&clock.first==wrap-2000,"a missed attacker draw cannot rewind the victim");
        clock={wrap-20000,wrap+20000,wrap-100000};
        Check(!pc::Follow(clock,previous,3*wrap+900000,100000)&&clock.last==wrap+20000,"an unrelated player clock falls back to native victim timing");
        clock={wrap-20000,wrap+20000,wrap-100000};
        Check(!pc::Follow(clock,previous,wrap+1000,400000),"a displayed partner cannot revive expired victim frames");
        Clock outside{100000,160000,0},range{};
        Check(!pc::Follow(outside,range,99999,110000),"a player frame from before the victim episode keeps independent timing");
        range={};Clock advancing{100000,160000,0};
        Check(!pc::Follow(advancing,range,0,100000),"temporary player-clock loss permits ordinary victim draws to advance");
        advancing={100000,160000,0};
        Check(pc::Follow(advancing,range,102000,116000)&&advancing.first==116000,
              "recovering a slower attacker cannot rewind a draw made between two network updates");
    }
    namespace c=standalone::r97_commands;namespace w=standalone::command_wire;
    namespace arg=standalone::melee_arguments;
    const c::Actor guest{{6,1003,2},0x8100,2300,19,3,false,true,7400};
    const c::Phase phase{{6,1003,2,37},44,7400,2300,0x8100,3,false};
    Check(phase.Matches(guest,false)&&!phase.Matches(guest,true),"victim command authority follows the signed actor on this PC");
    auto changed=guest;++changed.peerId;
    Check(!phase.Matches(changed,false),"same spawner and local ID cannot authorize a different counterpart");
    c::Record record{};record.spawner=1003;record.ordinal=2;record.sequence=1;record.captureUs=0xfffffff8u;
    record.episode=37;record.name=44;record.hostId=7400;record.guestId=2300;record.rootUs=4;record.root.position[0]=1.75f;
    record.payload={0x31,0x94,0x74};
    nr_enemy::Link h{11,12,3,4,2000,true,true,true};auto g=h;g.host=false;
    encounter_join::Digest key{};key[5]=53;nr_enemy::Signer signer(key);
    auto sign=[&](auto bytes){return signer.Mac(bytes);};
    auto verify=[&](auto bytes,auto mac){const auto expected=sign(bytes);return std::equal(expected.begin(),expected.end(),mac.begin(),mac.end());};
    std::vector<std::uint8_t> data;auto send=[&](auto bytes){data.assign(bytes.begin(),bytes.end());return true;};
    unsigned delivered{};
    auto accept=[&](const auto& received){++delivered;return c::SameWindow(received,phase)&&received.root.position==record.root.position&&
        received.payload==record.payload&&received.captureUs==record.captureUs&&received.rootUs==record.rootUs;};
    Check(!w::Emit(record,h,sign,send)&&w::Emit(record,g,sign,send)&&w::Victim(data),"only the guest can sign its paired enemy animation");
    const auto count=w::received.load();
    Check(w::Read(data,h,2003,verify,accept)&&delivered==1&&w::received.load()==count+1,"the host receives the signed root and original list bytes across clock wrap");
    const auto beforeRefused=w::refused.load();
    bool consulted{};
    Check(w::Read(data,h,2003,verify,[&](const auto&){consulted=true;return false;})&&consulted&&
          w::refused.load()==beforeRefused+1&&w::received.load()==count+1,
          "an authenticated frame refused by the application is counted once without changing accepted frames");
    const auto valid=data;data[80]^=1;
    auto stale=h;++stale.encounter;
    Check(w::Read(data,h,2003,verify,accept)&&w::Read(valid,g,2003,verify,accept)&&w::Read(valid,stale,2003,verify,accept)&&delivered==1,
          "a reflected direction, altered guest actor, or stale encounter cannot submit commands");
    record.root.rotation={0,0,0,0};Check(!w::Emit(record,g,sign,send),"invalid root rotation cannot create a playback clock");
    record.root.rotation={0,0,0,1};record.rootUs=200000;
    Check(!w::Emit(record,g,sign,send),"a guest list cannot borrow an unrelated captured root");
    auto bound=[](std::uintptr_t p,std::uint64_t id,std::uint32_t generation){return (p==300&&id==30&&generation==3)||(p==800&&id==80&&generation==8);};
    auto matched=[](arg::Cursor& cursor){const auto id=cursor.values[cursor.position++];return id==30?std::uintptr_t{300}:std::uintptr_t{800};};
    auto absent=[](arg::Cursor& cursor){++cursor.position;return std::uintptr_t{};};
    auto mismatched=[](arg::Cursor& cursor){++cursor.position;return std::uintptr_t{800};};
    Check(arg::MatchWith(30,300,3,80,800,8,matched,bound)&&!arg::MatchWith(30,300,4,80,800,8,matched,bound)&&
          !arg::MatchWith(30,300,3,80,800,8,absent,bound)&&!arg::MatchWith(30,300,3,80,800,8,mismatched,bound),
          "both stock actor arguments and their live weak generations must resolve to the verified participants");
    r17_root_fixture::RenderAndRestore();R17NativeVictimPlayback();
}
