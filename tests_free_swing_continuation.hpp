#pragma once
#include "src/player_dodge_native.hpp"
#include "tests_r25_defender_snapshot.hpp"

namespace free_continuation_tests {
namespace pd=standalone::player_dodge;
namespace pf=standalone::player_feedback;
namespace parts=standalone::player_melee_participants;
namespace mem=native_join::native;
using r21_enemy_evaluation_fixture::Store;
using Scene=r25_defender_snapshot_fixture::Case;
enum class Case {Ready,EmptyCache,Alias,UnverifiedSource,OtherOutput,AlreadyEmpty,OtherActor};
struct Run {
    Scene& scene;
    Case test{};
    pd::Replay opening{};
    pf::ActionFrame tick{};
    std::array<mem::Handle,5> output{};
    unsigned prepared{},selected{};
    std::uint8_t answer{};
    DWORD error{};
};
inline thread_local Run* live{};
inline void __fastcall Prepare(void* list,std::uint32_t){
    auto& r=*live;const auto at=reinterpret_cast<std::uintptr_t>(list);
    Check(at==r.scene.List(),"only the current single-role continuation is prepared");
    ++r.prepared;Store(at+0x1266,std::uint8_t{1});
    if(r.test==Case::Ready||r.test==Case::OtherOutput)return;
    Store(at+parts::snapshot::HandleOffset,mem::Handle{});
    const auto source=r.scene.Src()+(r.test==Case::UnverifiedSource?16:0);
    pd::Copied(at,source);
}
inline std::uint8_t __fastcall Select(void* raw,void* output){
    auto& r=*live;const auto row=reinterpret_cast<std::uintptr_t>(raw)+0x40;
    if(r.test!=Case::OtherActor)
        Check(parts::Prepared(row)&&parts::Owned(row,r.opening.pair.attacker,r.opening.pair.attackerBody),
              "the native animation selector only receives a prepared, resolving actor");
    ++r.selected;
    const auto at=reinterpret_cast<std::uintptr_t>(output);
    Store(at+8,r.test==Case::Alias?r.scene.actors->partner.Seat():r.opening.pair.attacker.handle);
    if(r.test==Case::OtherOutput)Store(at+8+sizeof(mem::Handle),r.scene.actors->npc.Target());
    SetLastError(281);return 1;
}
inline void __fastcall Find(void* raw){
    auto& r=*static_cast<Run*>(raw);
    SetLastError(372);r.answer=pd::FindContinuation(r.scene.params.data(),r.output.data());r.error=GetLastError();
}
inline void __fastcall FirstTick(void* raw){
    auto& r=*static_cast<Run*>(raw);pf::activeAction.Within(&r.tick,&Find,&r);
}
inline void Exercise(Scene& f,const nr_enemy::Link& link){
    const auto originalFind=pd::originalPlayerFind;
    const auto originalPrepare=standalone::r24_melee_owner::originalPrepare;
    pd::originalPlayerFind=&Select;standalone::r24_melee_owner::originalPrepare=&Prepare;
    Check(!pd::freeInstance.load()&&pd::replay.Prepare()&&pf::activeAction.Prepare()&&pd::continuations.Prepare(),
          "replay starts before an observer lease exists");
    const auto& actors=*f.actors;
    const auto scope=standalone::enemies::scopeVersion.load();
    const pd::Pair solo{{},0,standalone::guest_combat::Identify(actors.partner.address),{},actors.partner.address,0};
    for(auto test:{Case::EmptyCache,Case::Alias,Case::Ready,Case::UnverifiedSource,Case::OtherOutput,Case::AlreadyEmpty,Case::OtherActor}){
        Run r{f,test};live=&r;
        r.opening.link=link;r.opening.scope=scope;r.opening.pair=solo;r.opening.entered=true;
        r.opening.move.name=nr_runner::Sid("switchblade-light-attack-1");r.opening.move.episode=19;
        r.opening.selectedOpening=r.output.data();r.tick.action=f.Ptr(f.controller.data());
        f.params.fill(std::byte{});f.poseError=false;
        const auto at=f.Ptr(f.params.data()),row=f.List();
        Store(at,r.tick.action);Store(row+0x49c0,1u);Store(row+parts::snapshot::RowBytes,std::uint8_t{1});
        Store(row+parts::snapshot::HandleOffset,test==Case::OtherActor?actors.host.Target():
              test==Case::AlreadyEmpty?mem::Handle{}:test==Case::Alias?actors.partner.Target():solo.attacker.handle);
        Store(actors.partner.address+0x100,f.partnerLocator);
        Store(f.Src()+parts::snapshot::HandleOffset,mem::Handle{});
        pd::replay.Within(&r.opening,&FirstTick,&r);
        const bool entered=test==Case::EmptyCache||test==Case::Alias||test==Case::Ready||test==Case::OtherOutput||test==Case::OtherActor;
        Check(r.prepared==unsigned(test!=Case::OtherActor&&test!=Case::AlreadyEmpty)&&
              r.selected==unsigned(entered)&&r.answer==unsigned(entered&&test!=Case::OtherOutput)&&
              r.error==(entered?281UL:372UL),"synchronous free swing safely prepares, refuses or preserves the selected actor");
        Check(parts::Empty(f.Src()),"the partner's shared source stays empty");
    }
    // Exercise the real fallback entry after the replay owner has gone away.
    // Shipyard's fault had one prepared role-1 row and an empty character handle.
    for(auto test:{Case::AlreadyEmpty,Case::EmptyCache,Case::Ready,Case::OtherActor}){
        Run r{f,test};live=&r;r.opening.pair=solo;
        const auto row=f.List();
        f.params.fill(std::byte{});
        Store(row+0x49c0,1u);Store(row+parts::snapshot::RowBytes,std::uint8_t{1});
        Store(row+0x1266,std::uint8_t(test==Case::AlreadyEmpty));
        const auto input=test==Case::OtherActor?actors.host.Target():test==Case::AlreadyEmpty?mem::Handle{}:solo.attacker.handle;
        Store(row+parts::snapshot::HandleOffset,input);
        Find(&r);
        const bool valid=test==Case::Ready||test==Case::OtherActor;
        Check(r.answer==unsigned(valid)&&r.selected==unsigned(valid)&&r.error==(valid?281UL:372UL),
              "a retired solo action reaches stock only with a resolving performer");
        Check(r.prepared==unsigned(test==Case::Ready||test==Case::EmptyCache),
              "only a live unprepared partner needs a checked stock preparation");
    }
    std::puts("PASS r141 Shipyard single-attacker continuation, empty prepared row, cache loss and valid local swing");
    live=nullptr;pd::originalPlayerFind=originalFind;standalone::r24_melee_owner::originalPrepare=originalPrepare;
    std::puts("PASS r121 nested single-attacker switchblade lookup before its first tick returns");
}
}
