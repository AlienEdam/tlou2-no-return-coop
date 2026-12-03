#pragma once
#include "src/r25_defender_snapshot.hpp"
#include "tests_r21_enemy_evaluation.hpp"

namespace r25_defender_snapshot_fixture {
namespace fix=standalone::r25_defender_snapshot;
namespace old=r21_enemy_evaluation_fixture;
namespace owner=standalone::r24_melee_owner;
namespace eval=standalone::r21_enemy_evaluation;
namespace mem=native_join::native;
using old::Store;
struct Case {
    old::State* actors{};
    alignas(std::uintptr_t) std::array<std::byte,0x4a80> params{};
    alignas(std::uintptr_t) std::array<std::byte,0x9c00> manager{};
    std::array<std::byte,0x160> controller{},hostController{};
    std::array<std::uintptr_t,60> componentTable{},managerTable{};
    fix::Locator partnerLocator{},distantLocator{};
    std::array<std::byte,fix::RowBytes> lastSource{},lastDest{};
    enum Change {None,Retarget,Recycle,ChangePose,ChangeCache,ForeignReturn,MaskScope,Overlap,ReplaceRow,
                 ReviveOwner,RepurposeOwner,RetirePartner} mode{};
    bool hooked{},swapOrder{},swapRoles{},poseError{},eligible{};
    unsigned copies{},poses{};
    std::uintptr_t nativeDefender{},observedDefender{};
    void* returned{};
    std::uintptr_t Ptr(const void* value)const{return reinterpret_cast<std::uintptr_t>(value);}
    std::uintptr_t List()const{return Ptr(params.data())+0x40;}
    std::uintptr_t Dst()const{return List()+(swapOrder?0:fix::RowStride);}
    std::uintptr_t Src()const{return Ptr(manager.data())+0x8960;}
};
inline Case* active{};
inline void* __fastcall StockCopy(void* to,const void* source){
    auto& f=*active;auto& a=*f.actors;
    Check(GetLastError()==91,"the native snapshot copier gets its original last error");
    ++f.copies;std::memmove(to,source,fix::RowBytes);
    if(f.mode==Case::Retarget)a.target=a.host.Target();
    if(f.mode==Case::Recycle)Store(a.partner.address+0x94,a.partner.gen+1);
    if(f.mode==Case::ReviveOwner)Store(a.other.address+0x0c,std::uint8_t{0});
    if(f.mode==Case::RepurposeOwner)Store(a.other.address+0x94,a.other.gen+3);
    if(f.mode==Case::RetirePartner)Store(a.partner.address+0x0c,std::uint8_t{1});
    if(f.mode==Case::ChangeCache)Store(f.Src()+fix::HandleOffset,a.other.Target());
    if(f.mode==Case::ReplaceRow)Store(f.Dst()+fix::HandleOffset,a.other.Target());
    SetLastError(92);return f.mode==Case::ForeignReturn?nullptr:to;
}
inline native_join::Body* __fastcall Pose(void* locator,native_join::Body* out){
    auto& f=*active;
    Check(f.Ptr(locator)!=f.actors->partner.address+0x100,"native world geometry is composed on a private locator");
    ++f.poses;std::memcpy(out,static_cast<std::byte*>(locator)+0x30,sizeof(*out));
    static_cast<std::byte*>(locator)[3]=std::byte{0xa7};
    if(f.mode==Case::ChangePose)Store(f.actors->partner.address+0x100,f.distantLocator);
    return f.poseError?nullptr:out;
}
inline void __fastcall CopyRow(void*){
    auto& f=*active;
    const auto src=f.mode==Case::Overlap?f.Dst():f.Src();
    SetLastError(91);
    f.returned=(f.hooked?&fix::Copy:&StockCopy)(reinterpret_cast<void*>(f.Dst()),reinterpret_cast<const void*>(src));
    Check(GetLastError()==92,"the game sees the exact last error returned by its copier");
}
inline void __fastcall Prepare(void*,std::uint32_t){
    auto& f=*active;
    if(f.mode==Case::MaskScope)owner::preparations.Within(nullptr,&CopyRow,nullptr);
    else CopyRow(nullptr);
}
// The common defender resolver at 0xe51920 checks generation and returns the
// object directly. Unlike the r24 observer, it does not inspect object+0x0c.
inline std::uintptr_t RetailDefender(mem::Handle h){
    std::uintptr_t body{};std::uint32_t generation{};
    if(!h.slot||!h.generation||!mem::Read(h.slot+8,body)||!body||
       !mem::Read(body+0x94,generation)||generation!=h.generation)return 0;
    return body;
}
inline std::uint8_t __fastcall Find(void* params,void*){
    auto& f=*active;
    owner::PrepareRows(static_cast<std::byte*>(params)+0x40,0);
    std::memcpy(f.lastDest.data(),reinterpret_cast<const void*>(f.Dst()),f.lastDest.size());
    mem::Handle defender{};native_join::Body pose{};
    std::memcpy(&defender,f.lastDest.data()+fix::HandleOffset,sizeof(defender));
    std::memcpy(&pose,f.lastDest.data()+fix::LocatorOffset+0x30,sizeof(pose));
    // The recorded 14 authored starts require two non-null actors before testing range.
    // The fixture gives P1 and P2 distinct locations and orientations.
    f.nativeDefender=RetailDefender(defender);f.observedDefender=mem::Resolve(defender);
    f.eligible=f.nativeDefender==f.actors->partner.address&&pose.v[0]>0.5f&&pose.v[0]<2.f&&pose.v[5]>0.6f;
    return f.eligible?1:0;
}
inline void __fastcall Evaluate(void*){
    auto& f=*active;owner::Find(&Find,f.params.data(),nullptr);
}
inline void Exercise(old::State& a){
    auto storage=std::make_unique<Case>();auto& f=*storage;active=&f;f.actors=&a;
    const auto savedCopy=fix::originalCopy;const auto savedPose=fix::worldPose;const auto savedGame=fix::game;
    const auto savedEval=eval::originalEvaluate;const auto savedPrepare=owner::originalPrepare;
    fix::game=mem::game;fix::originalCopy=&StockCopy;fix::worldPose=&Pose;
    owner::originalPrepare=&Prepare;eval::originalEvaluate=&Evaluate;
    Check(owner::searches.Prepare()&&owner::preparations.Prepare(),"native directed search and preparation scopes are ready");
    Store(a.partner.address+0x3108,f.Ptr(f.controller.data()));Store(a.host.address+0x3108,f.Ptr(f.hostController.data()));
    Store(f.Ptr(f.controller.data()),f.Ptr(f.componentTable.data()));Store(f.Ptr(f.controller.data())+0x118,a.partner.address);
    Store(f.Ptr(f.controller.data())+0x150,f.Ptr(f.manager.data()));Store(f.Ptr(f.hostController.data())+0x150,f.Ptr(f.params.data()));
    Store(f.Ptr(f.manager.data()),f.Ptr(f.managerTable.data()));
    f.componentTable[0x1d0/8]=fix::game+fix::Pins[5].rva;f.managerTable[0x68/8]=fix::game+fix::Pins[6].rva;
    f.partnerLocator.fill(std::byte{0x3c});f.distantLocator.fill(std::byte{0x19});
    const native_join::Body nearPose{{1.25f,0,0,1,0,0.70710678f,0,0.70710678f}},farPose{{48,1,0,1,0,0,0,1}};
    std::memcpy(f.partnerLocator.data()+0x30,&nearPose,sizeof(nearPose));std::memcpy(f.distantLocator.data()+0x30,&farPose,sizeof(farPose));
    Store(a.host.address+0x100,f.distantLocator);
    auto run=[&](mem::Handle cached,bool shouldRepair,Case::Change mode=Case::None,bool alreadyGood=false){
        f.mode=mode;f.copies=f.poses=0;f.eligible=false;f.returned=nullptr;
        Store(a.partner.address+0x94,a.partner.gen);Store(a.partner.address+0x100,f.partnerLocator);
        a.target=a.partner.Target();f.params.fill(std::byte{});
        const auto other=f.swapOrder?f.List()+fix::RowStride:f.List();
        Store(f.List()+0x49c0,2u);
        Store(other+fix::RowBytes,std::uint8_t(f.swapRoles?2:1));Store(other+fix::HandleOffset,a.npc.Target());
        Store(f.Dst()+fix::RowBytes,std::uint8_t(f.swapRoles?1:2));Store(f.Dst()+fix::HandleOffset,a.partner.Target());
        std::memset(reinterpret_cast<void*>(f.Src()),0x5a,fix::RowBytes);
        cached.reserved=0xa8c42f11;
        Store(f.Src()+fix::HandleOffset,cached);Store(f.Src()+fix::LocatorOffset,alreadyGood?f.partnerLocator:f.distantLocator);
        std::memcpy(f.lastSource.data(),reinterpret_cast<const void*>(f.Src()),f.lastSource.size());
        const auto count=fix::repaired.load();
        eval::Evaluate(reinterpret_cast<void*>(a.npc.address));
        Check(f.copies==1&&fix::repaired.load()-count==(shouldRepair?1u:0u),"one genuine copy and only an authorized P2 materialization");
        Check(f.returned==(mode==Case::ForeignReturn?nullptr:reinterpret_cast<void*>(f.Dst())),"exact native return ABI");
        if(mode!=Case::ChangeCache)Check(!std::memcmp(f.lastSource.data(),reinterpret_cast<const void*>(f.Src()),f.lastSource.size()),"the live probe snapshot stays byte exact");
        if(mode!=Case::Overlap&&mode!=Case::ReplaceRow){
            auto expected=f.lastSource;
            if(shouldRepair){
                std::memcpy(expected.data()+fix::LocatorOffset,f.partnerLocator.data(),f.partnerLocator.size());
                const auto canonical=f.Ptr(a.partner.canonical.data());
                std::memcpy(expected.data()+fix::HandleOffset,&canonical,sizeof(canonical));
                std::memcpy(expected.data()+fix::HandleOffset+8,&a.partner.gen,sizeof(a.partner.gen));
            }
            Check(f.lastDest==expected,"the complete 0x1260 row matches stock or the two fields from the original co-op");
        }
        std::uint8_t intact{};mem::Read(f.Dst()+fix::RowBytes,intact);
        Check(intact==(f.swapRoles?1:2),"the participant role following the stock snapshot stays intact");
    };
    f.hooked=false;run({},false);Check(!f.eligible&&!f.nativeDefender&&!f.observedDefender,"an empty r24 row supplies a null defender to the authored range check");
    f.hooked=true;run({},true);Check(f.eligible&&f.poses==1,"the same native preparation now reaches P2's measured range and facing");
    run(a.partner.Target(),false,Case::None,true);Check(f.eligible&&!f.poses,"healthy P2 uses its untouched original full snapshot");
    run(a.host.Target(),false);Check(!f.poses&&!f.eligible,"an explicitly live P1 snapshot retains P1's pose");
    Store(a.other.address+0x0c,std::uint8_t{2});
    run(a.other.Target(),false);Check(!f.poses&&f.nativeDefender==a.other.address&&f.observedDefender==a.other.address,"an unrelated lifecycle bit leaves a live foreign actor intact");
    Store(a.other.address+0x0c,std::uint8_t{1});
    f.hooked=false;run(a.other.Target(),false);
    Check(!f.eligible&&f.nativeDefender==a.other.address&&!f.observedDefender,"a removed foreign object still reaches stock with its wrong identity while the r24 observer reports unresolved");
    f.hooked=true;const auto removed=fix::removedForeign.load();
    run(a.other.Target(),true);
    Check(f.eligible&&f.nativeDefender==a.partner.address&&f.observedDefender==a.partner.address&&fix::removedForeign.load()==removed+1,
          "a removed foreign owner in P2's dedicated cached row is replaced by measured P2");
    run(a.other.Target(),false,Case::ReviveOwner);
    Check(!f.eligible&&f.nativeDefender==a.other.address&&f.observedDefender==a.other.address,"an owner which became live during native copy stays stock");
    auto stale=a.other.Target();++stale.generation;run(stale,true);
    run(stale,false,Case::RepurposeOwner);Store(a.other.address+0x94,a.other.gen);
    run({},false,Case::RetirePartner);Store(a.partner.address+0x0c,std::uint8_t{0});
    SYSTEM_INFO info{};GetSystemInfo(&info);
    const auto page=info.dwPageSize;
    void* const region=VirtualAlloc(nullptr,2*page,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
    Check(region!=nullptr,"fixture allocated two pages to separate identity and lifecycle fields");
    const auto split=f.Ptr(region)+page;const auto object=split-0x40;
    Store(object+0x94,a.other.gen);
    DWORD previous{};Check(VirtualProtect(region,page,PAGE_NOACCESS,&previous)!=FALSE,"the foreign lifecycle field is unreadable but its generation is readable");
    alignas(16) std::array<std::uintptr_t,2> unreadableFlagsSlot{0,object};
    const mem::Handle unreadableFlags{f.Ptr(unreadableFlagsSlot.data()),a.other.gen,0};
    run(unreadableFlags,false);
    Check(!f.poses&&f.nativeDefender==object&&!f.observedDefender,"unreadable lifecycle flags cannot authorize a defender replacement");
    Check(VirtualFree(region,0,MEM_RELEASE)!=FALSE,"freed fixture pages");
    run({1,9,0},false);
    for(auto mode:{Case::Retarget,Case::Recycle,Case::ChangePose,Case::ChangeCache,Case::ReplaceRow,Case::ForeignReturn,Case::MaskScope,Case::Overlap})
        run({},false,mode);
    f.swapOrder=true;run({},true);f.swapOrder=false;
    f.swapRoles=true;run({},false);f.swapRoles=false;
    f.poseError=true;run({},false);f.poseError=false;
    native_join::Body invalid=nearPose;invalid.v[5]=5;std::memcpy(f.partnerLocator.data()+0x30,&invalid,sizeof(invalid));
    run({},false);std::memcpy(f.partnerLocator.data()+0x30,&nearPose,sizeof(nearPose));
    const auto table=f.managerTable[0x68/8];f.managerTable[0x68/8]=0;run({},false);f.managerTable[0x68/8]=table;
    Store(f.Ptr(f.hostController.data())+0x150,f.Ptr(f.manager.data()));run({},false);
    Store(a.partner.address+0x3108,std::uintptr_t{});Store(a.host.address+0x3108,std::uintptr_t{});
    owner::preparations.Close();owner::searches.Close();
    fix::originalCopy=savedCopy;fix::worldPose=savedPose;fix::game=savedGame;
    eval::originalEvaluate=savedEval;owner::originalPrepare=savedPrepare;active=nullptr;
}
}
inline void R25DefenderSnapshotTests(){r21_enemy_evaluation_fixture::NativeBoundary(&r25_defender_snapshot_fixture::Exercise);}
