#pragma once
#include "breakable_glass_geometry.hpp"
#include "breakable_glass_room.hpp"
#include "retail_pins.hpp"
#include <MinHook.h>

namespace standalone::breakables::native {
using geometry::Ptr;
using geometry::Read;
using geometry::NativeImpact;
namespace identity=r15_audio::identity;
inline Ptr image{};
using namespace retail::breakable;
template<class Fn> Fn Stock(Ptr rva){return reinterpret_cast<Fn>(image+rva);}
inline Ptr Lookup(Id sid){
    __try{return Stock<Ptr(*)(Id)>(Object)(sid);}
    __except(EXCEPTION_EXECUTE_HANDLER){return 0;}
}
inline bool Bone(Ptr rigid,Id& sid){
    __try{Stock<Id*(*)(Ptr,Id*)>(Joint)(rigid,&sid);return true;}
    __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
inline bool Capture(const NativeImpact* data,Impact& hit){
    __try{
        hit.point=data->point;hit.direction=data->direction;hit.magnitude=data->magnitude;hit.flags=data->flags;
        std::copy_n(data->response.begin(),4,hit.response.begin());
        // +40 is the originating physics world's clock when a class was provided.
        if(data->tag!=0xff){
            Stock<Id*(*)(const std::uint8_t*,Id*)>(ClassSymbol)(&data->tag,&hit.sourceClass);
            if(!hit.sourceClass)return false;
        }
        return true;
    }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
inline bool Restore(const Impact& hit,NativeImpact& data){
    data.point=hit.point;data.direction=hit.direction;data.magnitude=hit.magnitude;data.flags=hit.flags;data.response=hit.response;
    if(!hit.sourceClass)return true;
    __try{
        Stock<std::uint8_t*(*)(Ptr,std::uint8_t*,Id)>(ClassIndex)(image+0x93a08f0,&data.tag,hit.sourceClass);
        data.response[4]=Stock<float(*)()>(0x1a76580)();
        return data.tag!=0xff;
    }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
struct Source {Seat seat{};identity::Body player{};Cause cause{};};
inline Source Physical(identity::Body who,Cause cause){
    if(!who)return {};
    const auto now=GetTickCount64();const auto seat=channel.Current(now);
    if(!seat.room)return {};
    const auto bodies=player_shots::channel.BoundBodies();
    if(BoundSeat(bodies,now)!=seat||who!=bodies.bodies.local)return {};
    return {seat,who,cause};
}
inline bool Current(const Source& src){
    const auto now=GetTickCount64();const auto bodies=player_shots::channel.BoundBodies();
    return src.seat.room&&src.seat==channel.Current(now)&&src.seat==BoundSeat(bodies,now)&&
        src.player==bodies.bodies.local&&identity::Resolve(src.player);
}
struct Queuing {const Id* handle{};const NativeImpact* data{};Source source{};};
inline thread_local const Queuing* queuing{};
struct Attempt {Ptr rigid{};const NativeImpact* data{};Source source{};};
inline thread_local const Attempt* attempting{};
template<class T> class During {
    const T*& current_;
    const T* prior_;
public:
    During(const T*& current,const T* next):current_(current),prior_(current){current_=next;}
    ~During(){current_=prior_;}
};
// A skipped or retired native queue entry can be overwritten by a different
// producer. Compare only the semantic bytes copied by the two retail producers.
struct QueueImpulse {
    std::array<std::uint32_t,10> frame{};
    std::array<std::uint32_t,5> response{};
    std::uint8_t tag{};
    bool operator==(const QueueImpulse&)const=default;
};
inline QueueImpulse Stamp(const NativeImpact* data){
    QueueImpulse stamp;
    std::memcpy(stamp.frame.data(),data,0x28);stamp.tag=data->tag;
    std::memcpy(stamp.response.data(),data->response.data(),stamp.tag==0xff?0x10:0x14);
    return stamp;
}
struct Slot {Id handle{};Source source{};QueueImpulse impulse{};};
inline std::array<Slot,128> slots{};
inline std::mutex slotMutex;
inline std::array<std::atomic_bool,128> marked{};
extern "C" {void NrBreakAttackSite();void NrBreakSwingSite();void NrBreakReservedSlot();
    extern void *NrBreakSlotResume,*NrBreakOnSlot,*NrBreakOnAttack,*NrBreakOnSwing;}
inline void Attack(const Id* handle,const NativeImpact* data,Ptr attack){
    Queuing q{handle,data,{}};
    unsigned type{};
    if(channel.Enabled()&&attack&&Read(attack+0x18,type)&&type<=1)
        q.source=Physical(identity::Handle(attack+8),type?Cause::Melee:Cause::Shot);
    During scope(queuing,&q);
    Stock<void(*)(const Id*,const NativeImpact*)>(Queue)(handle,data);
}
inline void Reserved(size_t index,const NativeImpact* data,const Id* handle){
    if(index>=slots.size())return;
    if((!queuing||!queuing->source.seat.room)&&!marked[index].load(std::memory_order_acquire))return;
    Slot entry;
    if(queuing&&queuing->source.seat.room&&queuing->data==data&&queuing->handle==handle){
        entry.handle=*handle;entry.source=queuing->source;entry.impulse=Stamp(data);
    }
    std::lock_guard lock(slotMutex);slots[index]=entry;marked[index].store(static_cast<bool>(entry.source.seat.room),std::memory_order_release);
}
inline Source TakeSlot(Ptr rigid,const NativeImpact* impulse){
    Ptr first{};const Ptr at=reinterpret_cast<Ptr>(impulse);
    if(!Read(image+0x92a3618,first)||!first||at<first+0x10)return {};
    const auto delta=at-first-0x10;
    if(delta%0x60||delta/0x60>=slots.size())return {};
    const auto indexInQueue=delta/0x60;
    if(!marked[indexInQueue].load(std::memory_order_acquire))return {};
    Slot entry;
    {std::lock_guard lock(slotMutex);auto& slot=slots[indexInQueue];entry=slot;slot={};marked[indexInQueue].store(false,std::memory_order_release);}
    if(!entry.source.seat.room||entry.impulse!=Stamp(impulse))return {};
    std::uint32_t generation{};std::uint16_t index{};
    if(!Read(rigid+0x40,generation)||!Read(rigid+0x44,index)||!generation||
       entry.handle!=(Id(generation)<<32|index))return {};
    return entry.source;
}
using ApplyFn=bool(*)(Ptr,const NativeImpact*);
inline bool TryStock(Ptr rigid,const NativeImpact* data,Source src){
    Attempt attempt{rigid,data,src};During scope(attempting,&attempt);
    return Stock<ApplyFn>(Apply)(rigid,data);
}
inline bool Queued(Ptr rigid,const NativeImpact* data){
    if(!channel.Enabled())return Stock<ApplyFn>(Apply)(rigid,data);
    return TryStock(rigid,data,TakeSlot(rigid,data));
}
inline bool Overflow(Ptr rigid,const NativeImpact* data){
    return TryStock(rigid,data,queuing&&queuing->data==data?queuing->source:Source{});
}
inline bool Swing(Ptr rigid,const NativeImpact* data,Ptr performer){
    Source source;
    if(channel.Enabled())source=Physical(identity::BodyOf(performer),Cause::Melee);
    return TryStock(rigid,data,source);
}
inline bool Core(Ptr context,const NativeImpact* data){
    const auto* a=attempting;Ptr rigid{};Break e;
    const bool observe=a&&a->data==data&&a->source.seat.room&&Current(a->source)&&Read(context,rigid)&&rigid==a->rigid&&
        geometry::Identify(rigid,e.key,Bone)&&Capture(data,e.impact);
    std::vector<std::uint16_t> before,after;
    if(observe){
        e.cause=a->source.cause;
        try{e.before=geometry::Snapshot(rigid,&before);}catch(...){e.before=0;}
    }
    // Both snapshots are inside the same stock physics lock.
    const bool broke=Stock<ApplyFn>(Destruct)(context,data);
    if(broke&&observe&&(e.before&StateBit)){
        try{
            e.after=geometry::Snapshot(rigid,&after);
            if(e.before!=e.after&&e.after){
                e.detached=Detached(before,after);channel.Publish(a->source.seat,e,GetTickCount64());
            }
        }catch(...){}
    }
    return broke;
}
inline bool ApplyPeer(Ptr rigid,const Impact& hit){
    NativeImpact data;
    if(!Restore(hit,data))return false;
    __try{return Stock<ApplyFn>(Apply)(rigid,&data);}
    __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
inline void DrainAndRelease(){
    if(!channel.Pending()){Stock<void(*)()>(Release)();return;}
    const auto now=GetTickCount64();
    try{
        channel.Drain(now,[now](Seat expected,const Break& e){
            if(BoundSeat(player_shots::channel.BoundBodies(),now)!=expected)return Result::Wait;
            return Reconcile(e,[](const Key& key){return geometry::Resolve(key,Lookup,Bone);},geometry::State,ApplyPeer,
                [&](Id state){return channel.Known(expected,e.key,state);},geometry::Attached);
        });
    }catch(...){}
    Stock<void(*)()>(Release)();
}
inline bool Install(Ptr base){
    if(!Verify(base))return false;
    struct Call {Ptr site,target;void* observer;};
    const Call calls[]={
        {0x36142c,Queue,reinterpret_cast<void*>(&NrBreakAttackSite)},
        {0x1cd0451,Apply,reinterpret_cast<void*>(&Queued)},
        {0x1e7c848,Apply,reinterpret_cast<void*>(&Overflow)},
        {0x20566c6,Apply,reinterpret_cast<void*>(&NrBreakSwingSite)},
        {0x1e7ad34,Destruct,reinterpret_cast<void*>(&Core)},
        {0x1cd047c,Release,reinterpret_cast<void*>(&DrainAndRelease)},
    };
    for(auto c:calls)if(MH_CreateCallHook(reinterpret_cast<void*>(base+c.site),reinterpret_cast<void*>(base+c.target),c.observer)!=MH_OK)return false;
    if(MH_CreateHook(reinterpret_cast<void*>(base+0x1e7c7d3),reinterpret_cast<void*>(&NrBreakReservedSlot),&NrBreakSlotResume)!=MH_OK)return false;
    NrBreakOnSlot=reinterpret_cast<void*>(&Reserved);NrBreakOnAttack=reinterpret_cast<void*>(&Attack);NrBreakOnSwing=reinterpret_cast<void*>(&Swing);
    image=base;return true;
}
}
