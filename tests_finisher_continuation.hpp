#pragma once
#include "src/player_dodge_native.hpp"
#include "tests_host_hits.hpp"
#include "tests_free_swing_continuation.hpp"
#include "tests_r25_defender_snapshot.hpp"

namespace finisher_continuation_fixture {
namespace pd=standalone::player_dodge;
namespace pf=standalone::player_feedback;
namespace world=standalone::enemies;
namespace rows=standalone::player_melee_participants;
namespace mem=native_join::native;
using r21_enemy_evaluation_fixture::Store;

inline unsigned searches{},preparations{};
inline std::uint8_t __fastcall Select(void*,void*){++searches;SetLastError(281);return 1;}
inline void __fastcall Prepare(void* list,std::uint32_t){
    ++preparations;
    const auto pair=rows::Roles(reinterpret_cast<std::uintptr_t>(list));
    Store(pair.attacker+0x1266,std::uint8_t{1});
    Store(pair.defender+0x1266,std::uint8_t{1});
}
struct Call {void* params{};std::uint8_t result{};DWORD error{};};
inline void __fastcall Choose(void* context){
    auto& call=*static_cast<Call*>(context);
    SetLastError(372);call.result=pd::FindContinuation(call.params,nullptr);call.error=GetLastError();
}
inline void Exercise(r21_enemy_evaluation_fixture::State& actors,r25_defender_snapshot_fixture::Case& f){
    auto& book=world::book;
    const auto previousLink=world::channel.Raw();
    const auto oldSelect=pd::originalPlayerFind;
    const auto oldPrepare=standalone::r24_melee_owner::originalPrepare;
    pd::originalPlayerFind=&Select;standalone::r24_melee_owner::originalPrepare=&Prepare;
    Check(pf::activeAction.Prepare()&&pd::continuations.Prepare(),"both action scopes are available");
    const auto params=f.Ptr(f.params.data()), action=f.Ptr(f.controller.data());
    const auto attacker=params+0x40,defender=attacker+rows::snapshot::RowStride;
    const auto partner=actors.partner.Target(),enemy=actors.npc.Target();
    const auto choose=[&](std::uintptr_t parent,mem::Handle actor,mem::Handle target,bool shouldPrepare,bool shouldEnd){
        f.params.fill(std::byte{});
        Store(params,parent);Store(attacker+0x49c0,2u);Store(attacker+rows::snapshot::RowBytes,std::uint8_t{1});
        Store(defender+rows::snapshot::RowBytes,std::uint8_t{2});
        Store(attacker+rows::snapshot::HandleOffset,actor);Store(defender+rows::snapshot::HandleOffset,target);
        Store(params+0x4a58,UINT32_MAX);
        const auto before=pd::deadTargetContinuations.load();searches=preparations=0;
        pf::ActionFrame frame{action};Call call{reinterpret_cast<void*>(params)};
        pf::activeAction.Within(&frame,&Choose,&call);
        Check(call.result==unsigned(!shouldEnd)&&searches==unsigned(!shouldEnd)&&preparations==unsigned(shouldPrepare),
              "only a live bound copy prepares the rows and only an exact finished target declines selection");
        Check(call.error==(shouldEnd?372UL:281UL)&&pd::deadTargetContinuations.load()==before+unsigned(shouldEnd),
              "a declined follow-up preserves the caller and records one refusal");
    };
    for(const bool hosting:{false,true}){
        const auto now=GetTickCount64();
        host_hit_fixture::Roster game;game.now=now+(hosting?3*ej::EnemyPollMs:0);game.reading.health=70.f;
        nr_enemy::Link link{41,82,2,1,now,true,hosting,true};
        world::channel.LinkState(link);
        nr_enemy::Packet offer{nr_enemy::Kind::Offer,!hosting,41,82,1,2,1};
        offer.capabilities=nr_enemy::CapAuthority;
        Check(world::channel.Receive(offer,now),"received the active encounter's motion offer");
        book.Link(0,false);
        book.Configure(hosting?ej::Role::Host:ej::Role::Join,true,ej::EnemyFollow::Off);
        book.HostAuthority(true);book.Link(link.run,true);book.EnterStandaloneEncounter();
        constexpr std::uint64_t spawner=73;
        book.Spawned(spawner,19,actors.npc.id,game.now);
        ej::EnemyPage page{};page.role=hosting?ej::Role::Join:ej::Role::Host;
        page.sender=hosting?82:41;page.receiver=hosting?41:82;page.seq=2;page.epoch=1;page.serial=1;page.count=1;page.total=1;
        page.entries[0]={spawner,19,83,0,ej::EnemyAlive};page.entries[0].health=70.f;
        book.Receive(page,game.now);game.now+=ej::EnemyPollMs+1;
        book.AfterStandaloneFrame(game,ej::VmCallSite,1);
        free_continuation_tests::Exercise(f,link);
        choose(action,partner,enemy,true,false);
        // An unavailable peer is different from a confirmed kill.
        ++page.serial;page.entries[0].flags=ej::EnemyGone;book.Receive(page,game.now);
        choose(action,partner,enemy,false,false);
        ++page.serial;page.entries[0].flags=ej::EnemyDead;book.Receive(page,game.now);
        const auto view=book.Local(actors.npc.id);
        Check(view.paired&&view.alive&&view.health==70.f&&view.peerKilled&&!view.peerAlive&&!view.killed,
              "the signed death arrived while this enemy's local book still read 70 HP");
        choose(action,partner,enemy,false,true);
        choose(action,partner,enemy,false,true);
        choose(action,actors.host.Target(),enemy,false,false);
        choose(action,partner,actors.other.Target(),false,false);
        choose(action,partner,actors.host.Target(),false,false);
        choose(action+16,partner,enemy,false,false);
        auto oldHandle=enemy;++oldHandle.generation;choose(action,partner,oldHandle,false,false);
        auto stale=link;stale.at-=nr_enemy::LinkFreshMs+1;world::channel.LinkState(stale);
        choose(action,partner,enemy,false,true);
        ++link.encounter;world::channel.LinkState(link);choose(action,partner,enemy,false,false);
    }
    book.Link(0,false);world::channel.LinkState(previousLink);
    pd::originalPlayerFind=oldSelect;standalone::r24_melee_owner::originalPrepare=oldPrepare;
    std::cout<<"PASS r99 copied finisher after confirmed enemy death on both observers\n";
}
}
