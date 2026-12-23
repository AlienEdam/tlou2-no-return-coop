// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "coop_profile.hpp"
#include "tw_player_locator.hpp"
#include "rescue_alignment.hpp"
#include "partner_velocity.hpp"
#include "partner_motion_journal.hpp"
#include <atomic>
#include <cstring>

namespace standalone::tw_player_root_commit {
namespace mem=native_join::native;
using native_join::Body;
using tw_player_locator::Pin;
inline constexpr std::uintptr_t Cache=0x4122450,Call=0xdb7ffd,Stock=0x133da80;
inline constexpr Pin Writers[]{
    {"world BoundFrame",0x1dc9320,0x9b,0x010fe80890c9bc36ULL},
    {"world pose",0x1dc93c0,0x27,0x3b0769c276509512ULL},
    {"local pose",0x1dc93f0,0x23,0xb437b50f6835f276ULL},
    {"world rotation",0x1dc9420,0x27,0x2c3947beea152b55ULL},
    {"local rotation",0x1dc9450,0x16,0x69f8a23e2bcce06bULL},
    {"world position",0x1dc9470,0x27,0x55cd0d404dcae528ULL},
    {"local position",0x1dc94a0,0x16,0xb7f1e03ba86134bbULL}
};
inline constexpr Pin Pins[]{
    {"playable locator changed",0xdb7fa0,0x77,0x3a42e2cd73dd2d80ULL},
    {"compute physical cache and actor BoundFrame",0xdb7fde,0x24,0x47823fe1803dd0b6ULL},
    {"playable cache calls stock copy",Call,5,0xd7f92c3d3c0f9113ULL},
    {"stock copy of all 80 bytes returning destination",Stock,0x23,0x47bd957bd9faa244ULL},
    {"ground translation calls collision position setter",0x1d356ed,0x13,0xc76673315fc31df9ULL},
    {"collision position calls world position writer",0x1d3787f,0x14,0xa4e2b04c91e049dfULL},
    {"ground rotation calls world rotation writer",0x1d35819,0x15,0x00c35076aa8d3393ULL}
};
struct Parent {std::uint32_t names[2];std::uint64_t handle;Body pose;};
// A byte-copy of the native frame. Only the original game addresses are passed to its SIMD copy.
struct Frame {Parent parent;Body local;};
static_assert(sizeof(Parent)==0x30&&sizeof(Frame)==0x50&&offsetof(Frame,local)==0x30);
struct Selection {std::uint64_t serial{};Frame frame{};std::uint32_t lowerSeq{},upperSeq{};};
struct PassEntry {std::uintptr_t actor{};std::uint32_t generation{};Selection accepted{};Frame entry{};};
enum class Divergence {None,BeforePass,InsidePass};
inline std::atomic<bool> copyPassReassert{false};
inline void ReadCopyPassOption(const wchar_t* path){
    copyPassReassert.store(GetPrivateProfileIntW(coop_profile::Section(path),L"CopyPassReassert",0,path)==1);
}
template<class Setter> bool ReassertPass(Setter&& setter){
    return copyPassReassert.load(std::memory_order_relaxed)&&setter();
}

using Select=bool(__fastcall*)(std::uintptr_t,std::uint32_t,Selection&) noexcept;
using Copy=void*(__fastcall*)(void*,const void*);
inline std::uintptr_t image{};
inline Select admitted{};
inline const std::atomic<bool>* replicasAllowed{};
inline Copy copy{};
inline SRWLOCK admissionLock=SRWLOCK_INIT;
inline thread_local unsigned networkSetDepth{};
struct NetworkSetScope {
    NetworkSetScope(){++networkSetDepth;}
    ~NetworkSetScope(){--networkSetDepth;}
    NetworkSetScope(const NetworkSetScope&)=delete;
    NetworkSetScope& operator=(const NetworkSetScope&)=delete;
};
template<class Fn> inline void Change(Fn&& fn){
    AcquireSRWLockExclusive(&admissionLock);
    struct Unlock {~Unlock(){ReleaseSRWLockExclusive(&admissionLock);}} unlock;
    fn();
}
inline std::atomic<std::uint64_t> corrected{},repairedInvalid{},same{},foreignParent{},stale{},ownSet{},busy{};
inline std::atomic<std::uint64_t> blockedCacheBinding{},blockedCacheRead{},blockedCacheParent{},blockedCacheLocal{};

inline bool Unparented(const Parent& p){
    const auto& v=p.pose.v;
    return !p.handle&&v[0]==0&&v[1]==0&&v[2]==0&&v[3]==0&&
           v[4]==0&&v[5]==0&&v[6]==0&&v[7]==1.f;
}
inline bool SameParent(const Parent& a,const Parent& b){return std::memcmp(&a,&b,sizeof a)==0;}
inline bool SameLocal(const Body& a,const Body& b){return a.v==b.v;}
inline bool SameOutput(const Body& a,const Body& b){
    // A retail identity-parent composition can change signs of zeros and negate an equivalent quaternion.
    // Keep the accepted native bits, including their original quaternion sign, for subsequent writes.
    if(!native_join::ValidBody(a)||!native_join::ValidBody(b)||a.v[3]!=1.f||b.v[3]!=1.f)return false;
    bool direct=true,inverse=true;
    for(unsigned i=0;i<3;++i)if(std::abs(a.v[i]-b.v[i])>0.0001f)return false;
    for(unsigned i=4;i<8;++i){
        direct&=std::abs(a.v[i]-b.v[i])<=0.00001f;
        inverse&=std::abs(a.v[i]+b.v[i])<=0.00001f;
    }
    return direct||inverse;
}
inline Divergence PassDrift(const PassEntry& p,const Frame& after,const Selection& latest){
    if(!p.actor||!p.generation||!p.accepted.serial||latest.serial!=p.accepted.serial||
       std::memcmp(&latest.frame,&p.accepted.frame,sizeof(Frame))||
       !Unparented(p.entry.parent)||!Unparented(after.parent)||!Unparented(latest.frame.parent)||
       !SameParent(p.entry.parent,after.parent)||!SameParent(after.parent,latest.frame.parent)||
       !native_join::ValidBody(after.local)||!native_join::ValidBody(p.entry.local)||
       !native_join::ValidBody(latest.frame.local)||SameOutput(after.local,latest.frame.local))return Divergence::None;
    return SameOutput(p.entry.local,latest.frame.local)?Divergence::InsidePass:Divergence::BeforePass;
}
// The native setter checks this before construction, before setting, and before completion.
inline bool StillPassFrame(const PassEntry& entry,const Frame& exit,const Frame& live,const Selection& selected){
    return entry.accepted.serial==selected.serial&&!std::memcmp(&entry.accepted.frame,&selected.frame,sizeof(Frame))&&
           Unparented(live.parent)&&SameParent(live.parent,entry.entry.parent)&&
           (SameLocal(live.local,exit.local)||SameOutput(live.local,selected.frame.local));
}
inline bool ReadAccepted(std::uintptr_t actor,const Body& world,Frame& out){
    Frame before{},after{};
    if(!actor||!mem::Read(actor+0x100,before)||!Unparented(before.parent)||!SameOutput(before.local,world)||
       !mem::Read(actor+0x100,after)||std::memcmp(&before,&after,sizeof before))return false;
    out=before;
    return true;
}
inline bool ActorGeneration(std::uintptr_t base,std::uintptr_t actor,std::uint32_t& generation){
    std::uintptr_t vt{};std::uint32_t seat{};std::uint8_t flags{};
    return mem::Read(actor,vt)&&vt==base+tw_player_locator::PlayerVtable&&
           mem::Read(actor+0x5528,seat)&&seat==1&&mem::Read(actor+0x94,generation)&&generation&&
           mem::Read(actor+0xc,flags)&&!(flags&1);
}
// Under the stock cache lock this path takes only a nonblocking shared lease.
// It invokes no game functions and never changes parent ownership or cosmetic rig data.
enum class CacheReason:unsigned {None,Binding,Generation,Selection,Read,Parent,Pose,Rebind,Regeneration,
    Reselect,Serial,ChangedFrame,Reread,ChangedSource,FinalBinding,Write,Busy,BlockBinding,BlockRead,BlockParent,BlockLocal};
inline thread_local unsigned selectionReason{};
inline unsigned Protect(std::uintptr_t base,Select select,std::uintptr_t source,motion_warning::Key key,CacheReason& reason){
    const auto actor=source-0x100;
    std::uint32_t generation{},again{};
    Selection wanted{},confirmed{};
    const auto handle=mem::Seat(1);
    const auto reject=[&](CacheReason why){reason=why;return motion_warning::CacheRejected;};
    if(!root_write::Current(root_write::Writer::PartnerCache,actor&&mem::Resolve(handle)==actor,actor))return reject(CacheReason::Binding);
    if(!ActorGeneration(base,actor,generation))return reject(CacheReason::Generation);
    if(!select(actor,generation,wanted)||!wanted.serial)return reject(CacheReason::Selection);
    Frame candidate{};
    if(!mem::Read(source,candidate)){++stale;return reject(CacheReason::Read);}
    if(!Unparented(candidate.parent)||!Unparented(wanted.frame.parent)||
       !SameParent(candidate.parent,wanted.frame.parent)){++foreignParent;return reject(CacheReason::Parent);}
    if(!root_write::Pose(root_write::Writer::PartnerCache,native_join::ValidBody(wanted.frame.local)&&wanted.frame.local.v[3]==1.f,actor)){++stale;return reject(CacheReason::Pose);}
    if(SameLocal(candidate.local,wanted.frame.local)){++same;return motion_warning::CacheSame;}
    Frame check{};
    const auto changed=[&](CacheReason why){++stale;return reject(why);};
    if(!root_write::Current(root_write::Writer::PartnerCache,mem::Resolve(handle)==actor,actor))return changed(CacheReason::Rebind);
    if(!ActorGeneration(base,actor,again)||again!=generation)return changed(CacheReason::Regeneration);
    if(!select(actor,again,confirmed))return changed(CacheReason::Reselect);
    if(confirmed.serial!=wanted.serial)return changed(CacheReason::Serial);
    if(std::memcmp(&confirmed.frame,&wanted.frame,sizeof(Frame)))return changed(CacheReason::ChangedFrame);
    if(!mem::Read(source,check))return changed(CacheReason::Reread);
    if(std::memcmp(&candidate,&check,sizeof(Frame)))return changed(CacheReason::ChangedSource);
    if(!root_write::Current(root_write::Writer::PartnerCache,mem::Resolve(handle)==actor,actor))return reject(CacheReason::FinalBinding);
    if(mem::Write(source+offsetof(Frame,local),wanted.frame.local)){
        motion_warning::Edit(key,[&](auto& r){
            r.cacheBefore=candidate.local.v;r.cacheAfter=wanted.frame.local.v;r.present|=motion_warning::Cache;
            r.cacheOrder=++motion_warning::serial;r.flags|=motion_warning::Corrected;
            if(!native_join::ValidBody(candidate.local))r.flags|=motion_warning::Repaired;
        });
        ++corrected;
        if(!native_join::ValidBody(candidate.local))++repairedInvalid;
        return motion_warning::CacheCorrected;
    }
    return changed(CacheReason::Write);
}
inline void* Dispatch(std::uintptr_t base,Select select,Copy original,void* destination,const void* source,std::uintptr_t caller=0) noexcept {
    const auto error=GetLastError();
    const auto from=reinterpret_cast<std::uintptr_t>(source);
    if(base&&select&&from>=0x10100&&reinterpret_cast<std::uintptr_t>(destination)==base+Cache+sizeof(Frame)){
        const auto actor=from-0x100;
        const auto handle=mem::Seat(1);
        const auto current=[&]{return root_write::Current(root_write::Writer::PartnerCache,handle.slot&&mem::Resolve(handle)==actor,actor);};
        const auto trace=motion_journal::Actor(actor);
        const auto key=partner_input::KeyFor(trace);
        namespace journal=motion_journal;
        journal::CallScope scope(trace.life.actor!=0);
        const auto site=caller-base;
        CacheReason reason{};
        selectionReason=0;
        const auto snapshot=[&](journal::Kind k,CacheReason why,unsigned outcome){
            if(!trace.life.actor)return;
            journal::Event e(trace,k,site,static_cast<unsigned>(why)|(std::uint64_t{selectionReason}<<8)|
                (std::uint64_t{outcome}<<32),from);
            e.Add(0,source,20);e.Add(20,destination,20);e.Send(why==CacheReason::None?journal::Rolling:journal::Cache);
        };
        snapshot(journal::CacheBefore,reason,0);
        const auto block=[&](auto& counter,CacheReason why){
            if(rescue_alignment::Watching()){
                rescue_alignment::Row row("cache blocked");row.detail=static_cast<unsigned>(why);
                row.sequence=selectionReason;row.age=motion_warning::CacheBlocked;
                rescue_alignment::journal.Add(row,actor,false,true);
            }
            snapshot(journal::CacheDestination,why,motion_warning::CacheBlocked);
            motion_warning::Edit(key,[](auto& r){r.cacheOutcome|=motion_warning::CacheBlocked;});
            ++counter;SetLastError(error);return destination;
        };
        if(!current()){
            return block(blockedCacheBinding,CacheReason::BlockBinding);
        }
        partner_input::Native(trace,partner_input::Stage::BoundLocal,reinterpret_cast<const void*>(from+offsetof(Frame,local)),8);
        partner_velocity::RootSpan observation(from-0x100,partner_velocity::Event::CommitBefore,Call,caller,0,0,0,0,
            networkSetDepth!=0,reinterpret_cast<const float*>(from+offsetof(Frame,local)));
        unsigned outcome{};
        if(networkSetDepth){++ownSet;outcome=motion_warning::CacheOwn;}
        else if(TryAcquireSRWLockShared(&admissionLock)){
            outcome=Protect(base,select,from,key,reason);
            ReleaseSRWLockShared(&admissionLock);
        }else {++busy;outcome=motion_warning::CacheBusy;reason=CacheReason::Busy;}
        if(rescue_alignment::Watching()){
            rescue_alignment::Row row("cache decision");row.detail=static_cast<unsigned>(reason);
            row.sequence=selectionReason;row.age=outcome;rescue_alignment::journal.Add(row,actor);
        }
        snapshot(journal::CacheAfter,reason,outcome);
        motion_warning::Edit(key,[&](auto& r){r.cacheOutcome|=outcome;});
        alignas(16) Frame outgoingFrame{};
        if(!current())return block(blockedCacheBinding,CacheReason::BlockBinding);
        if(!mem::Read(from,outgoingFrame))return block(blockedCacheRead,CacheReason::BlockRead);
        if(!current())return block(blockedCacheBinding,CacheReason::BlockBinding);
        if(!root_write::Pose(root_write::Writer::PartnerCache,native_join::ValidBody(outgoingFrame.parent.pose),actor))
            return block(blockedCacheParent,CacheReason::BlockParent);
        if(!root_write::Pose(root_write::Writer::PartnerCache,native_join::ValidBody(outgoingFrame.local),actor))
            return block(blockedCacheLocal,CacheReason::BlockLocal);
        rescue_alignment::Operation op(networkSetDepth?"network cache":"stock cache",actor,site);
        if(op.id){
            const auto space=Unparented(outgoingFrame.parent)?0u:rescue_alignment::Local;
            op.Raw("asked",outgoingFrame.local.v.data(),space);
            op.Raw("issued",outgoingFrame.local.v.data(),space);
        }
        SetLastError(error);auto* result=original(destination,&outgoingFrame);const auto outgoing=GetLastError();
        if(op.id){
            op.Emit("finished");
            Frame value{};
            if(mem::Read(reinterpret_cast<std::uintptr_t>(destination),value))
                op.Raw("readback",value.local.v.data(),Unparented(value.parent)?0u:rescue_alignment::Local);
        }
        partner_input::Native(trace,partner_input::Stage::RootOutput,reinterpret_cast<const void*>(reinterpret_cast<std::uintptr_t>(destination)+offsetof(Frame,local)),8,8);
        snapshot(journal::CacheDestination,CacheReason::None,outcome);
        if(observation.j)observation.Finish(partner_velocity::Event::CommitAfter,reinterpret_cast<std::uintptr_t>(destination)+offsetof(Frame,local));
        SetLastError(outgoing);return result;
    }
    SetLastError(error);
    return original(destination,source);
}
inline void* __fastcall Commit(void* destination,const void* source) noexcept {
    if(!networkSetDepth&&!replicasAllowed->load(std::memory_order_acquire))return copy(destination,source);
    return Dispatch(image,admitted,copy,destination,source,reinterpret_cast<std::uintptr_t>(_ReturnAddress()));
}
inline bool Verify(std::uintptr_t base){
    if(!base)return false;
    for(const auto& pin:Pins)if(!tw_player_inputs::detail::Matches(base,pin))return false;
    for(const auto& pin:Writers)if(!tw_player_inputs::detail::Matches(base,pin))return false;
    return true;
}
inline bool Prepare(std::uintptr_t base,Select select,const std::atomic<bool>& allowed){
    if(!select||!Verify(base))return false;
    if(MH_CreateCallHook(reinterpret_cast<void*>(base+Call),reinterpret_cast<void*>(base+Stock),
                         reinterpret_cast<void*>(&Commit))!=MH_OK)return false;
    image=base;admitted=select;replicasAllowed=&allowed;copy=reinterpret_cast<Copy>(base+Stock);
    return true;
}
} // namespace standalone::tw_player_root_commit
