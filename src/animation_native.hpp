#pragma once
#include "partner_input_trace.hpp"
#include "partner_motion_guard.hpp"
#include "partner_health.hpp"
#include "melee_trace.hpp"
#include "replica_job_handles.hpp"
#include "finisher_release.hpp"
#include "player_playback.hpp"
#include "partner_backpack.hpp"
#include "players.hpp"
#include "tw_player_state.hpp"
#include "tw_player_trace.hpp"
#include "tw_player_root_owner.hpp"
#include "commands.hpp"
#include "audio.hpp"
#include "player_shot_events.hpp"
#include "body_read.hpp"
#include "lib/join-run/native_memory.hpp"
#include "lib/join-run/shared.hpp"
#include "retail_pins.hpp"
#include <sstream>

namespace standalone::animation {
namespace mem=native_join::native;
inline partner_health::Pools ReadPools(std::uintptr_t body){
    partner_health::Pools pools{};
    const auto read=[&](std::uintptr_t offset,std::uintptr_t& component,int& hp){
        std::uintptr_t table{};
        if(!body||!mem::Read(body+offset,component))return;
        if(!component){if(offset==0x2010)hp=0;return;}
        int value{};
        if(mem::Read(component,table)&&table==mem::game+tw_player_root_owner::HealthTable&&
           mem::Read(component+0x40,value))hp=value;
    };
    read(0x610,pools.primary,pools.hp);
    read(0x2010,pools.secondary,pools.down);
    return pools;
}
struct Binding {
    mem::Handle local{},partner{};
    Place place{};
    std::uint64_t ticket{};
    std::uint64_t look{},presenceAt{};
    Body presence{};
    std::uint64_t displayedLook{};
    std::uint64_t ActorLook()const{return displayedLook?displayedLook:look;}
};
struct Heartbeats {Body prior{},current{};std::uint64_t priorAt{},at{};};
struct Lease:Binding {
    explicit Lease(const Binding& b):Binding(b),presenceFrames(std::make_shared<const Heartbeats>(Heartbeats{{},b.presence,0,b.presenceAt})){}
    inline static std::atomic<std::uint64_t> nextTraceId{};
    const std::uint64_t traceId=nextTraceId.fetch_add(1,std::memory_order_relaxed)+1;
    mutable std::atomic<std::uint64_t> verified{};
    mutable std::atomic<std::shared_ptr<const Heartbeats>> presenceFrames;
};
using LeasePtr=std::shared_ptr<const Lease>;
inline std::atomic<LeasePtr> publishedBinding{};
// The render lease owns storage. Fire observations only need the two handles,
// encounter and displayed appearance, never a reference to that storage.
struct PlayerIdentity {
    mem::Handle local{},partner{};
    std::uint64_t start{},look{};
    bool Matches(mem::Handle expected,std::uintptr_t actor,std::uint32_t run)const;
};
inline MotionSnapshot<PlayerIdentity> playerIdentity;
// Actor lifetime is longer than a render lease. Only the serialized actor
// manager publishes or retires this identity. Never cache a body address.
struct Ownership {
    mem::Handle local{},partner{};
    Place place{};
    std::uint64_t ticket{},serial{};
    mutable bool terminal{}; // Serialized VM only. Never rearm this signed life.
    Ownership(mem::Handle mine,mem::Handle other,Place room,std::uint64_t attempt,std::uint64_t life)
        :local(mine),partner(other),place(room),ticket(attempt),serial(life){}
};
using OwnershipPtr=std::shared_ptr<const Ownership>;
inline std::atomic<OwnershipPtr> retained{};
inline void Retain(mem::Handle local={},mem::Handle partner={},Place place={},std::uint64_t ticket=0){
    const auto old=retained.load();
    const bool active=ticket&&place.start&&local.slot&&partner.slot&&local!=partner;
    if(active&&old&&old->local==local&&old->partner==partner&&old->place==place&&old->ticket==ticket)return;
    if(!old&&!active)return;
    static std::uint64_t serial{};
    const auto next=active?std::make_shared<const Ownership>(local,partner,place,ticket,++serial):OwnershipPtr{};
    retained.store(next);
    if(old)partner_health::journal.Update([&](partner_health::Evidence& e){e.Retire(old->serial);});
}
inline void TraceBinding(const LeasePtr& lease,std::uintptr_t actor){
    if(!partner_input::enabled)return;
    if(!lease||!actor){partner_input::Bind({});return;}
    std::uintptr_t controller{},rig{};std::uint64_t outfit{};
    mem::Read(actor+0x50c0,controller);mem::Read(actor+0x180,outfit);mem::Read(actor+0x1c0,rig);
    const partner_input::Life life{lease->ticket,lease->place.node,lease->place.sub,lease->place.start,
        lease->partner.slot,lease->partner.generation,actor,controller,lease->look,outfit,rig};
    if(life==partner_input::prior)return;
    partner_input::Bind(life);
    partner_input::Native(partner_input::Actor(actor),partner_input::Stage::Bind,reinterpret_cast<const void*>(actor+0x130),8);
}
inline void PublishJobBinding(LeasePtr lease){
    if(partner_input::enabled){
        const auto actor=lease?mem::Resolve(lease->partner):0,local=lease?mem::Resolve(lease->local):0;
        TraceBinding(lease,local&&local!=actor?actor:0);
    }
    const auto slot=lease?lease->partner.slot:0;
    motion_guard::binding.Store({});
    motion_guard::Forget();
    // Bind serializes publication and retirement. Mark the snapshot busy
    // before the shared pointer store, which can itself wait on a reader.
    const PlayerIdentity identity=lease?PlayerIdentity{lease->local,lease->partner,lease->place.start,lease->ActorLook()}:PlayerIdentity{};
    playerIdentity.StoreWith(identity,[&]{publishedBinding.store(lease,std::memory_order_release);});
    if(lease)motion_guard::binding.Store({lease->local,lease->partner,lease->ticket,lease->traceId,lease->look,
        {lease->place.node,lease->place.sub,lease->place.start}});
    replica_jobs::partner.store(slot,std::memory_order_release);
}
inline Binding binding; // guarded by renderLock, immutable for the life of its lease
inline std::mutex renderLock,ownerLock;
inline std::uint64_t nextCapture{},sequence{};
inline std::atomic<std::uint64_t> rootApplied{},rootRejected{},presenceApplied{},interpolated{},velocityStopped{},velocitySkipped{};
inline std::atomic<std::uint64_t> preBusy{},postDeferred{},postRecovered{},newerPoseRestored{},rigPostOverwrites{},rigRepairRetries{},noFreshVisual{};
inline std::atomic<std::uint64_t> captureModelsBuilt{},postIntact{},worldCallsSaved{};
inline bool SameBinding(const Binding& a,const Binding& b){
    return a.local==b.local&&a.partner==b.partner&&a.ticket==b.ticket&&a.place==b.place&&a.look==b.look&&a.ActorLook()==b.ActorLook();
}
inline void ResetPresentation();
inline void Bind(Binding next) {
    const auto prior=publishedBinding.load(std::memory_order_acquire);
    const auto local=next.local.slot?mem::Resolve(next.local):0,peer=next.partner.slot?mem::Resolve(next.partner):0;
    r97_players::Bind(local,peer,next.ticket,next.place.node,next.place.sub,next.place.start);
    r15_audio::Bodies(local,peer,GetTickCount64());
    if(player_shots::channel.Enabled()){
        player_shots::channel.SetBodies({r15_audio::identity::BodyOf(local),r15_audio::identity::BodyOf(peer)},GetTickCount64());
    }
    // Routine script frames publish only a new authenticated heartbeat. They never
    // interrupt the attachment callback that must restore the partner's final pose.
    if(prior&&SameBinding(*prior,next)){
        auto h=prior->presenceFrames.load();
        while(h&&next.presenceAt>h->at){
            auto sample=std::make_shared<const Heartbeats>(Heartbeats{h->current,next.presence,h->at,next.presenceAt});
            if(prior->presenceFrames.compare_exchange_weak(h,sample))break;
        }
        return;
    }
    std::scoped_lock lock(ownerLock,renderLock);
    const bool changed=!SameBinding(binding,next);
    if(changed){
        tw_player_dodge_world::Clear();
        tw_player_root_owner::Release();
        PublishJobBinding({});
        partner_backpack::ReleaseAuthority();
        tw_state::frames.Bind(next.ticket,next.place,next.look);
        outbound.store({});ClearPlayback();ResetPresentation();nextCapture=0;
    }
    binding=next;
    if(changed&&next.ticket&&next.local.slot&&next.partner.slot)
        PublishJobBinding(std::make_shared<const Lease>(next));
}
inline bool ReplicaReady(std::uintptr_t actor,std::uint64_t expectedLook);
inline bool VerifiedPartner(mem::Handle local,mem::Handle partner,Place place,std::uint64_t ticket,std::uint64_t now,
                            std::uint64_t* confirmedAt=nullptr){
    const auto lease=publishedBinding.load();
    const auto verified=lease?lease->verified.load():0;
    const bool valid=lease&&native_join::shared.actorAllowed.load()&&ticket&&local.slot&&partner.slot&&local!=partner&&lease->local==local&&lease->partner==partner&&
        lease->place==place&&lease->ticket==ticket&&verified&&now>=verified&&now-verified<=350&&
        mem::Seat(0)==local&&mem::Seat(1)==partner&&ReplicaReady(mem::Resolve(partner),lease->ActorLook())&&publishedBinding.load()==lease;
    if(confirmedAt)*confirmedAt=valid?verified:0;
    return valid;
}
inline bool Suspended() {
    std::lock_guard guard(renderLock);
    return !binding.local.slot&&!binding.partner.slot;
}
struct Layout {
    std::uintptr_t actor{},instance{},resource{},hier{},names{},locals{},models{},worlds{},worldMask{},modelMask{};
    Rig rig{};
    const std::array<std::int16_t,MaxBones>* coreParents{};
    bool operator==(const Layout&)const=default;
};
using Range=std::pair<std::uintptr_t,size_t>;
inline auto Storage(const Layout& b){
    const auto words=(b.rig.total+63u)/64u;
    return std::array<Range,6>{{{b.instance+0x40,sizeof(Matrix)},{b.locals,b.rig.core*sizeof(Bone)},
        {b.models,b.rig.total*sizeof(Matrix)},{b.worlds,b.rig.total*32ULL},{b.modelMask,words*8ULL},{b.worldMask,words*8ULL}}};
}
inline bool Overlap(Range a,Range b){return a.first<b.first+b.second&&b.first<a.first+a.second;}
inline bool SeparateStorage(const Layout& a,const Layout& b){
    if(a.instance==b.instance)return false;
    const auto other=Storage(b);
    for(const auto& r:Storage(a))for(const auto& s:other)if(Overlap(r,s))return false;
    return true;
}
struct RigCache {
    std::uintptr_t hier{},names{},resource{};
    std::uint32_t table{},skeleton{};std::uint16_t total{},core{};
    std::uint64_t hash{},at{};
    std::array<std::int16_t,MaxBones> coreParents{};
};
inline std::array<RigCache,2> cached{};
inline RigCache ownerCache;
inline bool Topology(Layout& b,RigCache& cache,std::uint64_t now){
    if(cache.hier==b.hier&&cache.names==b.names&&cache.resource==b.resource&&cache.table==b.rig.table&&
       cache.skeleton==b.rig.skeleton&&cache.total==b.rig.total&&cache.core==b.rig.core&&now>=cache.at&&now-cache.at<1000){
        b.rig.topology=cache.hash;b.coreParents=&cache.coreParents;return true;
    }
    std::uint32_t off{},nodes{};
    if(!mem::Read(b.hier+0x3c,off)||!off||off>=0x1000000||
       !mem::Read(b.hier+off+0x14,nodes)||!nodes||nodes>=0x1000000)return false;
    std::array<std::uint8_t,MaxBones*16> names{},tree{};
    const auto size=size_t(b.rig.total)*16;
    if(!mem::ReadBytes(b.names,names.data(),size)||!mem::ReadBytes(b.hier+off+nodes,tree.data(),size))return false;
    auto h=14695981039346656037ULL;
    std::array<unsigned,MaxBones> depth{};std::array<std::int16_t,MaxBones> parents{};
    for(unsigned i=0;i<b.rig.total;++i){
        std::int32_t parent{};std::memcpy(&parent,tree.data()+16*i+4,4);
        if(parent< -1||parent>=b.rig.total||(i<b.rig.core&&parent>=static_cast<int>(i)))return false;
        parents[i]=static_cast<std::int16_t>(parent);
        if(i<b.rig.core){depth[i]=parent<0?1:depth[static_cast<unsigned>(parent)]+1;if(depth[i]>128)return false;}
        for(unsigned j=0;j<8;++j)h=(h^names[16*i+j])*1099511628211ULL;
        for(unsigned j=4;j<8;++j)h=(h^tree[16*i+j])*1099511628211ULL;
    }
    b.rig.topology=h;cache={b.hier,b.names,b.resource,b.rig.table,b.rig.skeleton,b.rig.total,b.rig.core,h,now};
    cache.coreParents.fill(-1);
    for(unsigned i=b.rig.core;i<b.rig.total;++i){
        int p=parents[i];unsigned steps{};
        while(p>=b.rig.core&&steps++<b.rig.total)p=parents[static_cast<unsigned>(p)];
        if(p>=0&&p<b.rig.core)cache.coreParents[i]=static_cast<std::int16_t>(p);
    }
    b.coreParents=&cache.coreParents;return true;
}
inline bool ReadLayout(unsigned seat,mem::Handle expected,std::uintptr_t actor,std::uint64_t now,Layout& b,RigCache& cache){
    std::uintptr_t vtable{},hier{},nameMirror{};std::uint64_t pending{};std::uint8_t changing{};
    unsigned block{},count{};b.actor=actor;
    if(!actor||mem::Seat(seat)!=expected||mem::Resolve(expected)!=actor||!mem::Read(actor,vtable)||vtable!=mem::game+0x2cfc988||
       !mem::Read(actor+0x5230,pending)||pending||!mem::Read(actor+0x5239,changing)||changing||!mem::Read(actor+0x180,b.rig.look)||
       !mem::Read(actor+0x1c0,b.instance)||!b.instance||!mem::Read(b.instance+0x28,b.resource)||!b.resource||
       !mem::Read(b.resource+0x50,b.hier)||!b.hier||!mem::Read(b.instance+0xd8,hier)||hier!=b.hier||
       !mem::Read(b.resource+0x68,b.names)||!b.names||!mem::Read(b.instance+0x138,nameMirror)||nameMirror!=b.names||
       !mem::Read(b.resource+0x34,b.rig.skeleton)||!mem::Read(b.resource+0x48,count)||!count||count>MaxBones||
       !mem::Read(b.hier+4,b.rig.table)||!mem::Read(b.hier+0x2c,block)||!block||block>=0x1000000||
       !mem::Read(b.hier+block+0x10,b.rig.total)||b.rig.total!=count||
       !mem::Read(b.hier+block+0x12,b.rig.core)||!b.rig.core||b.rig.core>count||
       !mem::Read(b.instance+0xe0,b.locals)||!mem::Read(b.instance+0xe8,b.worlds)||!mem::Read(b.instance+0xf0,b.models)||
       !mem::Read(b.instance+0x80,b.modelMask)||!mem::Read(b.instance+0xa0,b.worldMask))return false;
    const auto spans=Storage(b);
    for(size_t i=0;i<spans.size();++i){
        const auto [addr,n]=spans[i];
        if(addr<65536||addr+n<addr||(addr&7))return false;
        for(size_t j=0;j<i;++j)if(Overlap(spans[i],spans[j]))return false;
    }
    return Topology(b,cache,now)&&Valid(b.rig);
}
using Getter=void*(__fastcall*)(void*,unsigned);
using NativeWorld=std::array<std::uint8_t,32>;
#include "player_secondary_native.inl"
#include "native_player_secondary.inl"
inline std::uint64_t CoreWord(unsigned core,unsigned word){
    const unsigned first=word*64;
    if(first>=core)return 0;
    const auto left=core-first;
    return left>=64?~0ULL:(1ULL<<left)-1;
}
inline bool ReadJoints(const Layout& b,Joint* joints,Getter get,unsigned* built=nullptr){
    if(!b.rig.core||b.rig.core>MaxBones)return false;
    std::array<std::uint64_t,(MaxBones+63)/64> active{};
    const unsigned words=(b.rig.core+63u)/64u;
    if(!mem::ReadBytes(b.modelMask,active.data(),words*sizeof(active[0])))return false;
    unsigned calls{};
    __try{
        for(unsigned i=0;i<b.rig.core;++i){
            if(!(active[i/64]&(1ULL<<(i%64)))){
                get(reinterpret_cast<void*>(b.instance+0x40),i);
                ++calls;
            }
            std::memcpy(joints[i].local.data(),reinterpret_cast<void*>(b.locals+i*sizeof(Bone)),sizeof(Bone));
            std::memcpy(joints[i].model.data(),reinterpret_cast<void*>(b.models+i*sizeof(Matrix)),sizeof(Matrix));
            joints[i].local[3]=0;joints[i].local[11]=1;
            if(!Valid(joints[i]))return false;
        }
        if(!mem::ReadBytes(b.modelMask,active.data(),words*sizeof(active[0])))return false;
        for(unsigned i=0;i<words;++i){const auto needed=CoreWord(b.rig.core,i);if((active[i]&needed)!=needed)return false;}
        if(built)*built=calls;
        return true;
    }__except(NR_FREEZE_FILTER(42, EXCEPTION_EXECUTE_HANDLER)){return false;}
}
// A completed body draw has valid locals even if stock has not requested
// every model joint. Copy locals once, and rebuild under the live root only
// on a hold. The normal path avoids evaluating additional joints.
struct DrawnLocals {
    std::array<Bone,MaxBones> bones{};
    unsigned count{};
    bool Capture(const Layout& b){
        count=0;
        if(!b.rig.core||b.rig.core>bones.size()||
           !mem::ReadBytes(b.locals,bones.data(),b.rig.core*sizeof(Bone)))return false;
        count=b.rig.core;return true;
    }
    bool Restore(const Layout& b,Getter world){
        if(!count||b.rig.core!=count||b.rig.total<count||b.rig.total>MaxBones)return false;
        for(unsigned i=0;i<count;++i){
            auto& bone=bones[i];bone[3]=0;bone[11]=1;
            Joint check{};check.local=bone;check.model[15]=1;
            if(!Valid(check))return false;
        }
        __try{
            std::memcpy(reinterpret_cast<void*>(b.locals),bones.data(),count*sizeof(Bone));
            const auto bytes=((b.rig.total+63u)/64u)*sizeof(std::uint64_t);
            std::memset(reinterpret_cast<void*>(b.modelMask),0,bytes);
            std::memset(reinterpret_cast<void*>(b.worldMask),0,bytes);
            for(unsigned i=0;i<count;++i)world(reinterpret_cast<void*>(b.instance+0x40),i);
            return true;
        }__except(NR_FREEZE_FILTER(43, EXCEPTION_EXECUTE_HANDLER)){return false;}
    }
};
inline bool WriteJoints(const Layout& b,const Joint* joints,Getter world,NativeWorld* produced=nullptr,bool* complete=nullptr){
    bool recorded=produced&&b.worlds;
    __try{
        auto* models=reinterpret_cast<std::uint64_t*>(b.modelMask);
        auto* worlds=reinterpret_cast<std::uint64_t*>(b.worldMask);
        for(unsigned i=0;i<b.rig.core;++i){
            std::memcpy(reinterpret_cast<void*>(b.locals+i*sizeof(Bone)),joints[i].local.data(),sizeof(Bone));
            std::memcpy(reinterpret_cast<void*>(b.models+i*sizeof(Matrix)),joints[i].model.data(),sizeof(Matrix));
        }
        for(unsigned i=0;i<(b.rig.total+63u)/64u;++i){
            models[i]=CoreWord(b.rig.core,i);
            worlds[i]=0;
        }
        for(unsigned i=0;i<b.rig.core;++i){
            const auto* result=world(reinterpret_cast<void*>(b.instance+0x40),i);
            if(recorded){
                const auto* slot=reinterpret_cast<const void*>(b.worlds+i*sizeof(NativeWorld));
                if(result!=slot)recorded=false;
                else std::memcpy(produced[i].data(),result,sizeof(NativeWorld));
            }
        }
        if(complete)*complete=recorded;
        return true;
    }__except(NR_FREEZE_FILTER(43, EXCEPTION_EXECUTE_HANDLER)){return false;}
}
#ifdef NR_HUMAN_MELEE_TIMING
inline void* (__fastcall* fixtureBoundPose)(void*,Body*){};
#endif
inline bool ReadBoundBody(void* bound,Body& out){
#ifdef NR_HUMAN_MELEE_TIMING
    if(fixtureBoundPose)return fixtureBoundPose(bound,&out)==&out;
#endif
    using GetRoot=void*(__fastcall*)(void*,Body*);
    __try {
        return reinterpret_cast<GetRoot>(mem::game+native_join::pin::GetPose.rva)(bound,&out)==&out;
    }__except(NR_FREEZE_FILTER(44, EXCEPTION_EXECUTE_HANDLER)){return false;}
}
inline bool ReadNativeBody(std::uintptr_t actor,Body& out){
    return ReadBoundBody(reinterpret_cast<void*>(actor+0x100),out);
}
inline bool ReadWorldBody(std::uintptr_t actor,Body& out){
    alignas(16) Body body{};
    if(!ReadNativeBody(actor,body))return false;
    body_read::FixLane(body);
    out=body;return true;
}
inline bool SeatsCurrent(std::uintptr_t local,std::uintptr_t remote){
    return native_join::shared.actorAllowed.load()&&local&&remote&&local!=remote&&mem::Seat(0)==binding.local&&mem::Seat(1)==binding.partner&&
        mem::Resolve(binding.local)==local&&mem::Resolve(binding.partner)==remote;
}
inline bool PlayerIdentity::Matches(mem::Handle expected,std::uintptr_t actor,std::uint32_t run)const{
    if(!native_join::shared.actorAllowed.load()||!run||!actor||start!=run||partner!=expected||local==expected)return false;
    const auto body=mem::Resolve(local);
    return body&&body!=actor&&mem::Seat(0)==local&&mem::Seat(1)==expected&&
        mem::Resolve(expected)==actor&&ReplicaReady(actor,look)&&native_join::shared.actorAllowed.load();
}
inline bool OwnedEncounterPartner(mem::Handle expected,std::uintptr_t actor,std::uint32_t start){
    // The retail presenter may synchronously dispatch damage while it holds
    // renderLock. Verify the published generation against the actual two seats.
    const auto proof=publishedBinding.load(std::memory_order_acquire);
    return proof&&PlayerIdentity{proof->local,proof->partner,proof->place.start,proof->ActorLook()}.Matches(expected,actor,start)&&
        publishedBinding.load(std::memory_order_acquire)==proof;
}
inline bool ReplicaReady(std::uintptr_t actor,std::uint64_t expectedLook){
    std::uint64_t look{},pending{};std::uint8_t changing{};std::uintptr_t vtable{};
    return mem::Read(actor,vtable)&&vtable==mem::game+0x2cfc988&&
        mem::Read(actor+0x180,look)&&look==expectedLook&&
        mem::Read(actor+0x5230,pending)&&!pending&&mem::Read(actor+0x5239,changing)&&!changing;
}
inline bool PartnerController(std::uintptr_t local,std::uintptr_t actor,std::uintptr_t& controller){
    std::uintptr_t localController{},table{},slot{},owner{};std::uint32_t generation{};
    return mem::Read(actor+0x50c0,controller)&&controller>=0x10000&&
       mem::Read(local+0x50c0,localController)&&controller!=localController&&
       mem::Read(controller,table)&&table==mem::game+0x2ca41e8&&
       mem::Read(controller+0xb0,slot)&&slot==binding.partner.slot&&
       mem::Read(controller+0xb8,generation)&&generation==binding.partner.generation&&
       mem::Read(slot+8,owner)&&owner==actor&&SeatsCurrent(local,actor);
}
inline bool StopVelocity(std::uintptr_t local,std::uintptr_t actor){
    std::uintptr_t controller{};
    if(!PartnerController(local,actor,controller))return false;
    using Velocity=void(__fastcall*)(void*,const void*);
    alignas(16) const std::array<float,4> stopped{};
    __try {
        reinterpret_cast<Velocity>(mem::game+retail::controllerVelocity)(reinterpret_cast<void*>(controller),stopped.data());
        return true;
    }__except(NR_FREEZE_FILTER(45, EXCEPTION_EXECUTE_HANDLER)){return false;}
}
inline bool PlaceRoot(std::uintptr_t local,std::uintptr_t actor,const Body& desired){
    alignas(16) Body actual{};
    constexpr auto writer=root_write::Writer::PartnerWorld;
    if(!root_write::Pose(writer,native_join::ValidBody(desired),actor)||
       !root_write::Current(writer,SeatsCurrent(local,actor),actor)||!ReadWorldBody(actor,actual))return false;
    if(StopVelocity(local,actor))++velocityStopped;else ++velocitySkipped;
    if(!root_write::Current(writer,SeatsCurrent(local,actor),actor))return false;
    if(actual.v==desired.v)return true;
    using SetRoot=void(__fastcall*)(void*,const Body*);
    alignas(16) const Body body=desired;
    __try {
        reinterpret_cast<SetRoot>(mem::game+retail::setRoot)(reinterpret_cast<void*>(actor),&body);
        return true;
    }__except(NR_FREEZE_FILTER(46, EXCEPTION_EXECUTE_HANDLER)){return false;}
}
inline void Capture(std::uintptr_t actor,std::uint64_t now,const Lease& owner){
    nextCapture=now+30;
    Layout b;auto sample=std::make_shared<Sample>();auto& f=sample->f;
    if(!ReadLayout(0,owner.local,actor,now,b,ownerCache)){++captureRefused;return;}
    f.jobUs=r97_players::Micros();f.nativeAction=r97_players::Body(4,actor,owner.local.generation,b.resource,0,0);
    f.rig=b.rig;f.place=owner.place;f.captured=now;f.sourceGeneration=owner.local.generation;f.joints.resize(b.rig.core);
    unsigned built{};
    if(!ReadWorldBody(actor,f.body)||!ReadJoints(b,f.joints.data(),reinterpret_cast<Getter>(mem::game+retail::modelJoint),&built)||
       !mem::Read(b.instance+0x40,f.skeletonRoot)||!ValidMotion(f)){++captureRefused;return;}
    CaptureSecondary(b,Transform(f.body),f.secondary);
    Layout confirmation;
    if((!f.secondary.empty()&&(!ReadLayout(0,owner.local,actor,now,confirmation,ownerCache)||confirmation!=b))||mem::Seat(0)!=owner.local||
       mem::Resolve(owner.local)!=actor){++captureRefused;return;}
    if(!f.place.start&&!f.secondary.empty())hubSecondaryCaptured+=f.secondary.size();
    sample->at=now;sample->ticket=owner.ticket;sample->sequence=++sequence;
    outbound.store(std::move(sample));captureModelsBuilt+=built;++captured;
}
struct Draw {
    LeasePtr lease;
    Selection sample;
    Frame blended;
    Body root{};
    std::uint64_t receivedAt{},pairWatch{};
    const Frame* Visual()const{return !sample.first?nullptr:sample.second?&blended:&sample.first->f;}
};
using DrawPtr=std::shared_ptr<const Draw>;
inline DrawPtr latestDraw,lastFit;
inline Layout fittedLayout{};
inline bool FreshDraw(const DrawPtr& d,const LeasePtr& lease,std::uint64_t now){
    return d&&d->lease==lease&&d->receivedAt&&now>=d->receivedAt&&now-d->receivedAt<=350;
}
inline DrawPtr CompletionDraw(const DrawPtr& callback,const DrawPtr& newest,const LeasePtr& lease,std::uint64_t now){
    return callback&&callback->lease==lease&&FreshDraw(newest,lease,now)?newest:DrawPtr{};
}
inline bool Prepare(Draw& draw,std::uint64_t now,const LeasePtr& lease){
    draw.lease=lease;
    draw.sample=SelectPeer(now,binding.ticket,binding.place,binding.look);
    if(!draw.sample.first){
        const auto h=lease->presenceFrames.load();
        draw.receivedAt=h->at;
        return PresenceBody(h->prior,h->priorAt,h->current,h->at,now,draw.root);
    }
    if(draw.sample.second&&!BlendFrame(draw.sample.first->f,draw.sample.second->f,draw.sample.fraction,draw.blended))
        draw.sample.second.reset();
    draw.receivedAt=(draw.sample.second?draw.sample.second:draw.sample.first)->at;
    draw.root=draw.Visual()->body;return draw.receivedAt&&now>=draw.receivedAt&&now-draw.receivedAt<=350;
}
inline bool MatchesBones(const Layout& b,const Frame& frame){
    if(frame.joints.size()!=b.rig.core)return false;
    __try{
        if(std::memcmp(reinterpret_cast<const void*>(b.instance+0x40),frame.skeletonRoot.data(),sizeof(Matrix)))return false;
        for(unsigned i=0;i<b.rig.core;++i){
            if(std::memcmp(reinterpret_cast<const void*>(b.locals+i*sizeof(Bone)),frame.joints[i].local.data(),sizeof(Bone))||
               std::memcmp(reinterpret_cast<const void*>(b.models+i*sizeof(Matrix)),frame.joints[i].model.data(),sizeof(Matrix)))return false;
        }
        return true;
    }__except(NR_FREEZE_FILTER(47, EXCEPTION_EXECUTE_HANDLER)){return false;}
}
struct LocalRigFixture {bool operator()()const{return true;}};
template<class Current=LocalRigFixture>
inline bool WriteRig(const Layout& b,const Frame& frame,Getter world,NativeWorld* produced=nullptr,bool* complete=nullptr,Current current={}){
    if(!root_write::Pose(root_write::Writer::PlayerRig,ValidRoot(frame.skeletonRoot)&&player_math::UsableRigRoot(frame.skeletonRoot),b.actor)||b.rig!=frame.rig||!b.rig.core||b.rig.core>MaxBones||frame.joints.size()!=b.rig.core)return false;
    auto& local=nativeSecondaryScratch;
    PrepareLocalSecondary(b,frame,local);
    if(!root_write::Current(root_write::Writer::PlayerRig,current(),b.actor)||!mem::Write(b.instance+0x40,frame.skeletonRoot)||
       !WriteJoints(b,frame.joints.data(),world,produced,complete))return false;
    ApplyLocalSecondary(b,local);
    OwnerSecondary(b,frame,true);
    return MatchesBones(b,frame);
}
// The engine owns the world-joint format. Keep the exact bytes produced by its
// getter for this draw and layout, so a post-native world-only change is visible.
// Secondary bones may legitimately be materialized while the attachment runs.
struct SolvedWorlds {
    DrawPtr draw;
    Layout layout{};
    std::array<NativeWorld,MaxBones> core{};
    static bool CoreActive(const Layout& b){
        if(!b.rig.core||b.rig.core>MaxBones)return false;
        __try{
            const auto* models=reinterpret_cast<const std::uint64_t*>(b.modelMask);
            const auto* worlds=reinterpret_cast<const std::uint64_t*>(b.worldMask);
            for(unsigned i=0;i<(b.rig.core+63u)/64u;++i){
                const auto required=CoreWord(b.rig.core,i);
                if((models[i]&worlds[i]&required)!=required)return false;
            }
            return true;
        }__except(NR_FREEZE_FILTER(48, EXCEPTION_EXECUTE_HANDLER)){return false;}
    }
    bool Matches(const Layout& b)const{
        __try{return CoreActive(b)&&!std::memcmp(reinterpret_cast<const void*>(b.worlds),core.data(),b.rig.core*sizeof(NativeWorld));}
        __except(NR_FREEZE_FILTER(49, EXCEPTION_EXECUTE_HANDLER)){return false;}
    }
};
enum class RigWork {Failed,Written,Intact,Repaired};
template<class Current=LocalRigFixture>
inline RigWork ApplyRig(SolvedWorlds& proof,const Layout& b,const Frame& frame,const DrawPtr& owner,bool after,Getter world,bool* secondaryVerified=nullptr,Current current={}){
    if(secondaryVerified)*secondaryVerified=false;
    const bool compareWorld=after&&owner&&proof.draw==owner&&proof.layout==b;
    const bool sameBones=after&&MatchesBones(b,frame);
    if(compareWorld&&sameBones&&proof.Matches(b)){
        bool exact=OwnerSecondary(b,frame,false);
        if(!exact){OwnerSecondary(b,frame,true);++secondaryRepairs;if(secondaryVerified)exact=OwnerSecondary(b,frame,false);}
        if(secondaryVerified)*secondaryVerified=exact;
        return RigWork::Intact;
    }
    proof.draw.reset();
    bool complete{};
    if(!WriteRig(b,frame,world,(owner||after)?proof.core.data():nullptr,&complete,current))return RigWork::Failed;
    // A competing native job can overwrite joint 0 while this getter is still
    // producing joint 81. Only remember the verified individual getter results.
    if(complete){
        const bool intact=proof.Matches(b);
        if(after&&!intact)return RigWork::Failed;
        if(owner&&intact){proof.layout=b;proof.draw=owner;}
    }
    if(secondaryVerified)*secondaryVerified=OwnerSecondary(b,frame,false);
    return after&&(!sameBones||compareWorld)?RigWork::Repaired:RigWork::Written;
}
template<class CheckSeats,class CheckLayout>
inline RigWork ApplyBoundRig(SolvedWorlds& proof,const Layout& b,const Frame& frame,const DrawPtr& owner,bool after,Getter world,
                             CheckSeats&& seats,CheckLayout&& sameLayout,bool& retried,bool* secondaryVerified=nullptr){
    retried=false;
    const auto apply=[&]{
        const auto current=[&]{return seats()&&sameLayout();};
        if(!root_write::Current(root_write::Writer::PlayerRig,current(),b.actor))return RigWork::Failed;
        const auto work=ApplyRig(proof,b,frame,owner,after,world,secondaryVerified,current);
        if(work!=RigWork::Failed&&seats())return work;
        proof.draw.reset();return RigWork::Failed;
    };
    const auto first=apply();
    if(first!=RigWork::Failed||!after||!sameLayout())return first;
    retried=true;proof.draw.reset();
    return apply();
}
inline SolvedWorlds solvedWorlds;
inline bool CanHold(const DrawPtr& previous,const DrawPtr& requested,const Layout& previousLayout,const Layout& current,
                    const LeasePtr& lease,std::uint64_t now,const SamplePtr& newest){
    if(!FreshDraw(previous,lease,now)||!previous->Visual()||previousLayout!=current||current.rig!=previous->Visual()->rig)return false;
    const auto gen=previous->Visual()->sourceGeneration;
    if(requested&&requested->Visual()&&(requested->Visual()->sourceGeneration!=gen||requested->Visual()->rig.look!=lease->look))return false;
    return !newest||(newest->ticket==lease->ticket&&newest->f.place==lease->place&&newest->f.rig.look==lease->look&&newest->f.sourceGeneration==gen);
}
inline bool HoldVisual(const Frame& prior,const Body& current,Frame& output){
    if(!native_join::ValidBody(prior.body)||!native_join::ValidBody(current)||!ValidRoot(prior.skeletonRoot)||
       Distance2(prior.body,current)>64.f)return false;
    auto a=Transform(prior.body).rotation,b=Transform(current).rotation;
    const auto unit=[](player_math::Quaternion& q){
        const auto n=std::sqrt(q[0]*q[0]+q[1]*q[1]+q[2]*q[2]+q[3]*q[3]);
        for(auto& v:q)v/=n;
    };
    unit(a);unit(b);
    const auto delta=player_math::Multiply(b,{-a[0],-a[1],-a[2],a[3]});
    auto out=prior.skeletonRoot;
    // Preserve scale, shear and the pelvis offset relative to the old actor.
    // Both native transforms are in world space, with basis vectors in columns.
    for(unsigned col=0;col<4;++col){
        player_math::Quaternion xyz{out[4*col],out[4*col+1],out[4*col+2],0};
        if(col==3)for(unsigned i=0;i<3;++i)xyz[i]-=prior.body.v[i];
        const auto rotated=player_math::Rotate(delta,xyz);
        for(unsigned i=0;i<3;++i)out[4*col+i]=rotated[i]+(col==3?current.v[i]:0.f);
    }
    if(!ValidRoot(out))return false;
    output=prior;output.body=current;output.skeletonRoot=out;return true;
}
inline std::atomic<std::uint64_t> heldVisual{};
inline bool PrivateRig(const Lease& lease,std::uintptr_t local,std::uintptr_t actor,std::uint64_t now,Layout& b){
    Layout primary;
    return ReadLayout(1,lease.partner,actor,now,b,cached[1])&&ReadLayout(0,lease.local,local,now,primary,cached[0])&&
        SeparateStorage(primary,b)&&SeatsCurrent(local,actor);
}
inline void Present(std::uintptr_t actor,bool after,DrawPtr& callback,const LeasePtr& lease,std::uint64_t now){
    if(publishedBinding.load()!=lease||!native_join::shared.actorAllowed.load())return;
    const auto local=mem::Resolve(lease->local);
    if(!SeatsCurrent(local,actor)||!ReplicaReady(actor,lease->ActorLook()))return;
    // Nested or parallel attachment work may finish in another order. Once
    // a newer draw has been prepared, the last completion must restore that draw.
    DrawPtr request=after?CompletionDraw(callback,latestDraw,lease,now):DrawPtr{};
    const auto newest=inbound.load();
    if(request&&request->Visual()&&newest&&newest->ticket==lease->ticket&&newest->f.place==lease->place&&
       newest->f.sourceGeneration!=request->Visual()->sourceGeneration)request.reset();
    if(request){
        if(callback&&callback!=request)++newerPoseRestored;
    }else{
        auto next=std::make_shared<Draw>();
        next->pairWatch=r97_commands::PlayerWatch(actor);
        if(Prepare(*next,now,lease)){request=std::move(next);latestDraw=request;}
    }
    callback=request;
    if(!request){if(after)++noFreshVisual;return;}
    const auto* frame=request->Visual();
    Frame heldFrame;
    bool held=false;
    if(FreshDraw(lastFit,lease,now)&&lastFit->Visual()&&
       (!frame||frame->rig!=lastFit->Visual()->rig)){
        Layout candidate;
        if(PrivateRig(*lease,local,actor,now,candidate)&&CanHold(lastFit,request,fittedLayout,candidate,lease,now,newest)&&
           HoldVisual(*lastFit->Visual(),request->root,heldFrame)){
            frame=&heldFrame;held=true;if(after)++heldVisual;
        }
    }
    if(r97_players::Held(actor,now))return;
    const auto& sample=request->sample;
    std::uint64_t stamp{};
    if(sample.first){
        const auto& first=sample.first->f;stamp=first.jobUs;
        if(sample.second&&stamp&&sample.second->f.jobUs>=stamp&&sample.second->f.jobUs-stamp<=150000)
            stamp+=static_cast<std::uint64_t>(static_cast<double>(sample.second->f.jobUs-stamp)*sample.fraction);
        r97_players::Clock(actor,stamp,now);
    }
    if(!PlaceRoot(local,actor,request->root)){if(after){lease->verified=0;++rootRejected;}return;}
    // SetRoot is a native call. Resolve the storage again after it returns.
    Layout b;
    const bool fitted=frame&&PrivateRig(*lease,local,actor,now,b)&&frame->rig==b.rig&&(!held||b==fittedLayout);
    if(fitted&&!held&&frame->nativeAction){
        const auto ticket=r97_players::Body(1,actor,lease->partner.generation,b.resource,0,frame->nativeAction);
        if(ticket){
            if(!after)return;
            Body actual{};
            if(SeatsCurrent(local,actor)&&ReadWorldBody(actor,actual)&&SameRoot(actual,request->root)&&
               r97_players::Body(2,actor,lease->partner.generation,b.resource,ticket,frame->nativeAction)){
                // A command-list echo authenticates the body job, including when
                // every clip package is loaded. Secondary joints need their own
                // proof against the owner's pose and this body's current parent.
                const auto current=[&]{
                    std::uintptr_t instance{},resource{},models{},worlds{},modelMask{},worldMask{};
                    return publishedBinding.load(std::memory_order_acquire)==lease&&SeatsCurrent(local,actor)&&
                        mem::Read(actor+0x1c0,instance)&&instance==b.instance&&mem::Read(instance+0x28,resource)&&resource==b.resource&&
                        mem::Read(instance+0xf0,models)&&models==b.models&&mem::Read(instance+0xe8,worlds)&&worlds==b.worlds&&
                        mem::Read(instance+0x80,modelMask)&&modelMask==b.modelMask&&mem::Read(instance+0xa0,worldMask)&&worldMask==b.worldMask&&
                        ReplicaReady(actor,lease->ActorLook());
                };
                const auto detail=native_secondary::Apply(b,*frame,current);
                auto& totals=frame->place.start?native_secondary::encounter:native_secondary::hideout;
                const auto& source=request->sample.second?request->sample.second:request->sample.first;
                totals.Add(detail,frame->secondary.empty(),source?source->sequence:0,frame->rig.look);
                if(detail.retired)return;
                if(request->pairWatch){
                    const auto root=Transform(actual);
                    r97_commands::PresentedPlayerRoot(request->pairWatch,actor,lease->partner.generation,stamp,now,{root.position,root.rotation});
                }
                lease->verified=now;++rootApplied;++applied;return;
            }
        }
    }
    const auto world=reinterpret_cast<Getter>(mem::game+retail::worldJoint);
    // A held pose is rebuilt against the newest independent body root. Its
    // frame can differ even when the immutable network draw is the same.
    const DrawPtr proofOwner=held?DrawPtr{}:request;
    bool retried{},secondaryVerified{};
    const auto work=fitted?ApplyBoundRig(solvedWorlds,b,*frame,proofOwner,after,world,
        [&]{return SeatsCurrent(local,actor);},
        [&]{Layout current;return PrivateRig(*lease,local,actor,now,current)&&current==b;},retried,
        after&&!lease->place.start&&!frame->secondary.empty()?&secondaryVerified:nullptr):RigWork::Failed;
    if(retried)++rigRepairRetries;
    if(work==RigWork::Repaired)++rigPostOverwrites;
    if(work==RigWork::Intact){++postIntact;worldCallsSaved+=b.rig.core;}
    const bool drawn=work!=RigWork::Failed;
    if(after){
        alignas(16) Body actual{};
        if(!SeatsCurrent(local,actor)||!ReadWorldBody(actor,actual)||!SameRoot(actual,request->root)){
            lease->verified=0;++rootRejected;return;
        }
        lease->verified=now;++rootApplied;
        if(!frame)++presenceApplied;
        else if(!drawn){++rigRejected;if(!lease->place.start)++hubSecondaryMismatch;}
        else {
            if(!lease->place.start){
                if(frame->secondary.empty())++hubSecondaryEmpty;
                else if(secondaryVerified){
                    const auto& source=held?lastFit:request;
                    hubSecondarySequence=source->sample.first?source->sample.first->sequence:0;
                    hubSecondarySecondSequence=source->sample.second?source->sample.second->sequence:0;
                    hubSecondaryLook=frame->rig.look;hubSecondaryCount=frame->secondary.size();++hubSecondaryVerified;
                }else ++hubSecondaryMismatch;
            }
            if(!held){
                if(request->pairWatch){
                    const auto root=Transform(actual);
                    r97_commands::PresentedPlayerRoot(request->pairWatch,actor,lease->partner.generation,stamp,now,{root.position,root.rotation});
                }
                lastFit=request;fittedLayout=b;if(request->sample.second)++interpolated;
            }
            ++applied;
        }
    }
}
struct Completion {LeasePtr lease;std::uintptr_t actor{};DrawPtr draw;};
// Only the replica writes these native buffers. If its attachment just finished
// while another replica callback was writing, that writer (or the publisher
// winning the unlock race) performs the post-native restore before leaving.
class PostQueue {
    std::atomic<std::shared_ptr<const Completion>> pending_{};
public:
    void Clear(){pending_.store({});}
    template<class Current> void Defer(const Completion& post,Current&& current){
        auto old=pending_.load();auto next=std::make_shared<const Completion>(post);
        while(current()==post.lease&&!pending_.compare_exchange_weak(old,next)){}
    }
    static constexpr unsigned MaxRestores=2;
    template<class Apply> void Drain(std::unique_lock<std::mutex>& guard,Apply&& apply){
        for(unsigned pass=0;pass<MaxRestores;++pass){
            if(auto pending=pending_.exchange({}))apply(*pending);
            guard.unlock();
            // A producer arriving during the final restore retains its work.
            // The competing post can take the lock, or the next attachment
            // drains it using the newest prepared pose for this exact lease.
            if(pass+1==MaxRestores||!pending_.load()||!guard.try_lock())return;
        }
    }
};
inline PostQueue posts;
inline void ResetPresentation(){posts.Clear();lastFit.reset();latestDraw.reset();solvedWorlds.draw.reset();fittedLayout={};}
inline thread_local bool presenting{};
enum class SeatRole {Other,Local,Partner};
inline SeatRole AttachmentRole(std::uintptr_t actor,const Binding& seats){
    // This only routes the callback. Capture and Present still re-resolve live
    // seats, generations and appearance before using any actor or rig storage.
    std::uintptr_t object{};
    if(!actor)return SeatRole::Other;
    if(seats.local.slot&&mem::Read(seats.local.slot+8,object)&&object==actor)return SeatRole::Local;
    if(seats.partner.slot&&mem::Read(seats.partner.slot+8,object)&&object==actor)return SeatRole::Partner;
    return SeatRole::Other;
}
inline std::uintptr_t CurrentSeat(unsigned seat){
    const auto lease=publishedBinding.load(std::memory_order_acquire);
    if(seat>1||!lease||!native_join::shared.actorAllowed.load(std::memory_order_acquire))return 0;
    const auto actor=mem::Resolve(seat?lease->partner:lease->local);
    if(!actor||publishedBinding.load(std::memory_order_acquire)!=lease)return 0;
    melee_trace::Track(seat,actor,0,(seat?lease->partner:lease->local).generation);
    return actor;
}
inline void AtBoundary(std::uintptr_t actor,SeatRole role,bool after,DrawPtr& draw,const LeasePtr& lease){
    if(role==SeatRole::Other||(role==SeatRole::Local&&!after)||!lease||publishedBinding.load()!=lease||!native_join::shared.actorAllowed.load())return;
    const bool localSeat=role==SeatRole::Local;
    melee_trace::Track(localSeat?0u:1u,actor,0,(localSeat?lease->local:lease->partner).generation);
    const auto now=GetTickCount64();
    if(role==SeatRole::Local){
        std::unique_lock owner(ownerLock,std::try_to_lock);
        if(owner&&lease==publishedBinding.load()&&now>=nextCapture)Capture(actor,now,*lease);
        return;
    }
    if(presenting)return;
    std::unique_lock guard(renderLock,std::try_to_lock);
    bool deferred=false;
    if(!guard){
        if(!after){++preBusy;return;}
        posts.Defer({lease,actor,draw},[]{return publishedBinding.load();});++postDeferred;
        if(!guard.try_lock())return;
        deferred=true;
    }
    struct Mark {Mark(){presenting=true;}~Mark(){presenting=false;}} mark;
    if(!deferred){try{Present(actor,after,draw,lease,now);}catch(...){++captureRefused;}}
    posts.Drain(guard,[](const Completion& post){
        if(publishedBinding.load()!=post.lease)return;
        auto saved=post.draw;
        try{Present(post.actor,true,saved,post.lease,GetTickCount64());++postRecovered;}catch(...){++captureRefused;}
    });
}
inline std::string MovementStatus(){
    return "{\"verifiedRoots\":"+std::to_string(rootApplied.load())+",\"rootReadbackFailures\":"+std::to_string(rootRejected.load())+
        ",\"pairedFramesBlended\":"+std::to_string(interpolated.load())+",\"presenceRoots\":"+std::to_string(presenceApplied.load())+
        ",\"controllerStops\":"+std::to_string(velocityStopped.load())+",\"controllerUnproven\":"+std::to_string(velocitySkipped.load())+
        ",\"busyPreAttachments\":"+std::to_string(preBusy.load())+",\"coalescedPostAttachments\":"+std::to_string(postDeferred.load())+
        ",\"postRestoresServiced\":"+std::to_string(postRecovered.load())+",\"newerPoseRestored\":"+std::to_string(newerPoseRestored.load())+
        ",\"nativePoseOverwrites\":"+std::to_string(rigPostOverwrites.load())+",\"failedReadbackRetries\":"+std::to_string(rigRepairRetries.load())+
        ",\"postPosesVerifiedIntact\":"+std::to_string(postIntact.load())+",\"worldJointCallsSaved\":"+std::to_string(worldCallsSaved.load())+
        ",\"capturedModelJointCalls\":"+std::to_string(captureModelsBuilt.load())+
        ",\"secondaryOwnerRowsCaptured\":"+std::to_string(secondaryCaptured.load())+
        ",\"secondaryOwnerRowsApplied\":"+std::to_string(secondaryApplied.load())+
        ",\"secondaryNativeRowsReanchored\":"+std::to_string(secondaryLocal.load())+
        ",\"secondaryPostRepairs\":"+std::to_string(secondaryRepairs.load())+
        ",\"secondarySamplesRefused\":"+std::to_string(secondaryInvalid.load())+
        ",\"secondaryWireSectionsRefused\":"+std::to_string(secondaryWireRefused.load())+
        ",\"secondaryIncompleteBodyFramesKept\":"+std::to_string(secondaryIncompleteFrames.load())+
        ",\"hideoutSecondaryOwnerRowsCaptured\":"+std::to_string(hubSecondaryCaptured.load())+
        ",\"hideoutSecondaryOwnerRowsWritten\":"+std::to_string(hubSecondaryApplied.load())+
        ",\"hideoutFallbackFramesWithoutOwnerRows\":"+std::to_string(hubSecondaryEmpty.load())+
        ",\"hideoutSecondaryMisses\":"+std::to_string(hubSecondaryMismatch.load())+
        ",\"hideoutLastVerifiedSourceSequence\":"+std::to_string(hubSecondarySequence.load())+
        ",\"hideoutLastVerifiedSecondSequence\":"+std::to_string(hubSecondarySecondSequence.load())+
        ",\"hideoutFallbackFramesWithVerifiedSecondary\":"+std::to_string(hubSecondaryVerified.load())+
        ",\"hideoutLastVerifiedLook\":\""+std::to_string(hubSecondaryLook.load())+
        "\",\"hideoutLastVerifiedSecondaryRows\":"+std::to_string(hubSecondaryCount.load())+
        ",\"compatiblePoseHeld\":"+std::to_string(heldVisual.load())+
        ",\"missingFreshPresentation\":"+std::to_string(noFreshVisual.load())+"}";
}
inline tw_movement::Locator BodyPose(const Body& body){
    const auto& v=body.v;
    return {{v[0],v[1],v[2]},{v[4],v[5],v[6],v[7]}};
}
inline bool TraceBody(std::uintptr_t actor,tw_movement::Locator& pose){
    // The getter updates its input's cached parent transform. Sample a private
    // aligned BoundFrame, keeping the actor's state untouched by the observer.
    using Bound=std::array<std::uint8_t,0x50>;
    alignas(16) Bound before{},working{},after{};
    alignas(16) Body value{};
    if(!mem::Read(actor+0x100,before))return false;
    working=before;
    if(!ReadBoundBody(working.data(),value)||!mem::Read(actor+0x100,after)||before!=after)return false;
    body_read::FixLane(value);
    if(!native_join::ValidBody(value))return false;
    pose=BodyPose(value);return true;
}
template<class Reader> inline bool TraceSkeletonWith(std::uintptr_t actor,tw_movement::Locator& pose,Reader read,Matrix* sampledMatrix=nullptr){
    std::uintptr_t instance{},resource{},current{},currentResource{};
    Matrix world{},confirmed{};
    player_math::Pose root{};
    if(!read(actor+0x1c0,instance)||!instance||!read(instance+0x28,resource)||!resource||
       !read(instance+0x40,world)||!ValidRoot(world)||!player_math::RigidRoot(world,root)||
       !read(instance+0x40,confirmed)||world!=confirmed||
       !read(actor+0x1c0,current)||current!=instance||!read(instance+0x28,currentResource)||currentResource!=resource)return false;
    pose={{root.position[0],root.position[1],root.position[2]},root.rotation};
    if(!tw_movement::detail::StockSane(pose))return false;
    if(sampledMatrix)*sampledMatrix=world;
    return true;
}
inline bool TraceSkeleton(std::uintptr_t actor,tw_movement::Locator& pose){
    return TraceSkeletonWith(actor,pose,[](auto address,auto& value){return mem::Read(address,value);});
}
enum class TracePurpose {Placement,Passive};
inline bool TraceSeat(const LeasePtr& lease,SeatRole role,std::uintptr_t actor,std::uint64_t look,TracePurpose purpose){
    if(!lease||role==SeatRole::Other||!actor||publishedBinding.load()!=lease||!native_join::shared.actorAllowed.load()||
       mem::Seat(0)!=lease->local||mem::Seat(1)!=lease->partner)return false;
    const auto local=mem::Resolve(lease->local),partner=mem::Resolve(lease->partner);
    if(!local||!partner||local==partner)return false;
    if(!look||!ReplicaReady(actor,role==SeatRole::Partner?lease->ActorLook():look))return false;
    if(role==SeatRole::Partner)return actor==partner&&look==lease->look&&
        (purpose==TracePurpose::Passive||tw_player_root_owner::Mode(partner,GetTickCount64())!=tw_player_root_owner::RootMode::Blocked);
    return actor==local;
}
inline bool TracePresentation(const LeasePtr& lease,SeatRole role,std::uintptr_t actor,std::uint64_t look,
                              tw_trace::Observation& out,TracePurpose purpose=TracePurpose::Placement){
    if(!TraceSeat(lease,role,actor,look,purpose))return false;
    // The logical body must remain identical while the independently produced rig is sampled.
    out=tw_trace::ReadPresentation([actor](auto& pose){return TraceBody(actor,pose);},
                                   [actor](auto& pose){return TraceSkeleton(actor,pose);});
    return TraceSeat(lease,role,actor,look,purpose);
}
#include "copy_evaluation.inl"
inline void (*stageAfterAttachment)(std::uintptr_t,bool,const tw_trace::Observation&){};
inline bool (*visibleTraversalRig)(std::uintptr_t){};
using ActorUpdate=std::uintptr_t(__fastcall*)(void*);
inline ActorUpdate original{};
inline std::uintptr_t __fastcall Attachments(void* actor){
    const auto before=GetLastError();
    const auto address=reinterpret_cast<std::uintptr_t>(actor);
    const auto lease=publishedBinding.load(std::memory_order_acquire);
    const auto role=lease&&native_join::shared.actorAllowed.load()?AttachmentRole(address,*lease):SeatRole::Other;
    const bool owner=role==SeatRole::Local;
    const auto entry=role==SeatRole::Other?tw_trace::Token{}:tw_trace::tape.Attachment(owner,lease->traceId);
    const auto height=role==SeatRole::Other?player_traversal::Token{}:
        player_traversal::journal.Attachment(owner?0u:1u,lease->traceId);
    const auto copyEntry=role==SeatRole::Partner?copy_evaluation::Begin(address):copy_evaluation::Entry{};
    // If an earlier native pass has already displaced the copy, let the stock attachment
    // evaluation consume its accepted locator on this frame. Also bracket the attachment itself.
    copy_evaluation::End(copyEntry,2);
    const auto attachmentEntry=copyEntry.actor?copy_evaluation::Begin(address):copyEntry;
    if(role==SeatRole::Partner&&lease==publishedBinding.load(std::memory_order_acquire)&&
       native_join::shared.actorAllowed.load()&&mem::Resolve(lease->partner)==address&&mem::Resolve(lease->local)!=address&&
       tw_player_root_owner::StillOrdinary(address,GetTickCount64()))
        r97_players::BeforeInventoryAttachments(address);
    SetLastError(before);const auto result=original(actor);const auto error=GetLastError();
    copy_evaluation::End(attachmentEntry,1);
    r97_players::RefreshInventoryProp(address);
    // Sample the owner's completed head and neck from one animation job.
    if(owner&&lease==publishedBinding.load(std::memory_order_acquire)&&native_join::shared.actorAllowed.load()&&
       mem::Resolve(lease->local)==address&&mem::Resolve(lease->partner)!=address){
        if(tw_player_root_owner::StillOrdinary(address,GetTickCount64())&&!r97_players::ExclusiveFrame(address))
            r97_players::OwnerPostFrame(address);
        else r97_players::RetirePostFrame(true);
    }
    if(role==SeatRole::Partner&&lease==publishedBinding.load(std::memory_order_acquire)&&
       native_join::shared.actorAllowed.load()&&mem::Resolve(lease->partner)==address&&
       mem::Resolve(lease->local)!=address){
        r97_players::TraceEvaluated(address,false);
        if(tw_player_root_owner::StillOrdinary(address,GetTickCount64()))r97_players::PostFrame(address);
        else r97_players::RetirePostFrame(false);
    }
    const auto token=entry?tw_trace::tape.ObservePost(entry):tw_trace::Token{};
    tw_trace::Observation postPose{};
    if(token){
        if(TracePresentation(lease,role,address,token.look,postPose))tw_trace::tape.Post(token,postPose.Body(),postPose.Rig());
        else postPose={};
    }
    if(role!=SeatRole::Other&&stageAfterAttachment&&lease==publishedBinding.load()&&native_join::shared.actorAllowed.load())
        stageAfterAttachment(address,owner,postPose);
    if(height){
        tw_trace::Observation pose{};
        const bool valid=TracePresentation(lease,role,address,height.look,pose,TracePurpose::Passive);
        const bool visible=valid&&pose.hasRig&&visibleTraversalRig&&visibleTraversalRig(address);
        if(visible&&role==SeatRole::Partner&&finisher_release::measurements.Wants(height.frame)){
            const auto& p=pose.rig.position;
            finisher_release::measurements.Post(height.lease,height.frame,address,lease->partner,{{p[0],p[1],p[2],1},pose.rig.rotation});
        }
        player_traversal::journal.Post(height,r97_players::Micros(),
            valid&&pose.hasBody?pose.body.position[1]:player_traversal::Missing,
            visible?pose.rig.position[1]:player_traversal::Missing);
    }
    SetLastError(error);
    return result;
}
}
