// Included in the player animation host, after the retail-safe memory accessors.
#pragma once
#include "partner_input_trace.hpp"
#include "partner_head_pose.hpp"
#include "lib/join-run/menu_document.hpp"
#include "third_party/twelve_weeks_anim/anim-effect-rows.hpp"
#include <mutex>

namespace standalone::partner_head {
struct View {
    std::uintptr_t fg{},rows{},art{},names{},hier{};
    std::uint32_t skeleton{},hierarchy{},generation{};
    std::uint64_t look{};
    std::array<unsigned,3> joint{};
    bool operator==(const View&) const=default;
};
struct RigKey {
    std::uintptr_t art{},names{},hier{};
    unsigned skeleton{},hierarchy{},named{},raw{};
    bool operator==(const RigKey&) const=default;
};
inline bool FindJointRows(const RigKey& key,std::array<unsigned,3>& indices){
    using native_join::menu::Sid;
    constexpr std::array<std::uint64_t,4> spine={Sid("spinea"),Sid("spineb"),Sid("spinec"),Sid("spined")};
    std::array<std::array<std::uint64_t,2>,4> prefix{};
    if(!SafeRW(key.names+16,prefix.data(),sizeof prefix,false))return false;
    for(unsigned i=0;i<spine.size();++i)if(prefix[i][0]!=spine[i])return false;
    constexpr std::array<std::uint64_t,3> target={Sid("neck"),Sid("heada"),Sid("headb")};
    for(unsigned i=0;i<target.size();++i){
        auto& row=indices[i];
        if(!effect_row_detail::JointIndex(key.names,key.named,target[i],row)||row<5||row>=key.raw)return false;
    }
    return true;
}
inline bool JointRows(const RigKey& key,std::array<unsigned,3>& indices){
    using native_join::menu::Sid;
    struct Map {RigKey key{};std::array<unsigned,3> rows{};std::uint64_t retry{};bool valid{};};
    static thread_local std::array<Map,4> cache{};
    static thread_local unsigned next{};
    auto it=std::find_if(cache.begin(),cache.end(),[&](const Map& item){return item.key==key;});
    if(it==cache.end()||(!it->valid&&GetTickCount64()>=it->retry)){
        if(it==cache.end())it=cache.begin()+(next++%cache.size());
        auto& slot=*it;slot={key};slot.retry=GetTickCount64()+500;
        if(!FindJointRows(key,slot.rows))return false;
        slot.valid=true;
    }
    if(!it->valid)return false;
    indices=it->rows;
    // Also catch a rebuilt name table reusing the same resource address.
    constexpr std::array<std::uint64_t,3> check={Sid("neck"),Sid("heada"),Sid("headb")};
    for(unsigned i=0;i<indices.size();++i)if(Rd<std::uint64_t>(key.names+16ull*indices[i])!=check[i]){it->key={};return false;}
    return true;
}
template<auto Resolve=JointRows> inline View Inspect(std::uintptr_t actor,Pose* identity=nullptr){
    if(!San(actor))return {};
    View v;
    v.generation=Rd<std::uint32_t>(actor+0x94);v.look=Rd<std::uint64_t>(actor+0x180);
    v.fg=Rd<std::uintptr_t>(actor+0x1c0);
    if(!v.generation||!v.look||!San(v.fg))return {};
    v.rows=Rd<std::uintptr_t>(v.fg+0xe0);v.art=Rd<std::uintptr_t>(v.fg+0x28);
    if(!San(v.rows)||!San(v.art))return {};
    v.skeleton=Rd<std::uint32_t>(v.art+0x34);v.names=Rd<std::uintptr_t>(v.art+0x68);
    v.hier=Rd<std::uintptr_t>(v.art+0x50);
    if(!v.skeleton||!San(v.names)||!San(v.hier)||Rd<std::uintptr_t>(v.fg+0xd8)!=v.hier)return {};
    v.hierarchy=Rd<std::uint32_t>(v.hier+4);
    if(identity){identity->skeleton=v.skeleton;identity->hierarchy=v.hierarchy;}
    const auto named=Rd<std::uint32_t>(v.art+0x44);
    const auto raw=Rd<std::uint16_t>(v.hier+0x10);
    if(!v.hierarchy||named<8||named>4096||raw<8||raw>4096)return {};
    if(!Resolve({v.art,v.names,v.hier,v.skeleton,v.hierarchy,named,raw},v.joint))return {};
    return v;
}
struct Snapshot {
    std::uintptr_t actor{};
    std::uint32_t generation{};
    std::uint64_t epoch{},look{},at{};
    Pose pose{};
    tw_movement::Vectors spine{};
    SampleKey sample{};
    Selection target{};
};
class Latest {
    std::mutex mutex_;
    Snapshot value_{};
    std::atomic<std::uint64_t> revision_{};
    std::uint64_t storedRevision_{};
public:
    void Retire(){revision_.fetch_add(1,std::memory_order_acq_rel);}
    bool Set(const Snapshot& v){
        const auto rev=revision_.load(std::memory_order_acquire);
        std::unique_lock lock(mutex_,std::try_to_lock);
        if(lock&&(!v.at||v.epoch!=value_.epoch||v.at>=value_.at)){value_=v;storedRevision_=rev;return true;}
        return false;
    }
    Snapshot Get(std::uintptr_t actor,std::uint32_t generation,std::uint64_t look,std::uint64_t epoch,std::uint64_t now,
                 Snapshot* expired=nullptr,bool* busy=nullptr){
        std::unique_lock lock(mutex_,std::try_to_lock);
        if(busy)*busy=!lock;
        if(lock&&storedRevision_==revision_.load(std::memory_order_acquire)&&value_.actor==actor&&value_.generation==generation&&value_.look==look&&value_.epoch==epoch&&
           now>=value_.at){
            if(now-value_.at<=100)return value_;
            if(expired)*expired=value_;
        }
        return {};
    }
};
inline Latest completed,display;
inline std::atomic<std::uint64_t> captured{},accepted{},refusedRig{},physicalRig{},lastOwnerRig{},lastDisplayRig{};
inline std::uint64_t Packed(const Pose& p){return (std::uint64_t{p.skeleton}<<32)|p.hierarchy;}
inline Snapshot ReadSolved(std::uintptr_t actor,std::uint64_t epoch,std::uint64_t now){
    Pose identity{};
    const auto v=Inspect(actor,&identity);
    physicalRig.store(Packed(identity),std::memory_order_relaxed);
    if(!v.rows)return {};
    // Preserve the original five raw rows for legacy peers. The authored
    // neck and head are resolved separately from this actor's own name table.
    std::array<float,4*12+4> rows;
    if(!SafeRW(v.rows+48+16,rows.data(),sizeof rows,false))return {};
    Snapshot result{actor,v.generation,epoch,v.look,now,{v.skeleton,v.hierarchy}};
    for(unsigned i=0;i<5;++i)std::copy_n(rows.data()+i*12,4,result.spine.data()+i*4);
    for(unsigned i=0;i<v.joint.size();++i)
        if(!SafeRW(v.rows+48ull*v.joint[i]+16,result.pose.rotation[i].data(),16,false))return {};
    if(v!=Inspect(actor))return {};
    if(!Valid(result.pose)||!SpineValid(result.spine.data(),4))return {};
    captured.fetch_add(1,std::memory_order_relaxed);return result;
}
template<class Current> bool WriteSolved(std::uintptr_t actor,const Snapshot& v,Current current){
    if(v.actor!=actor||!Valid(v.pose))return false;
    Pose identity{};
    const auto target=Inspect(actor,&identity);
    lastOwnerRig.store(Packed(v.pose),std::memory_order_relaxed);
    lastDisplayRig.store(Packed(identity),std::memory_order_relaxed);
    if(!target.rows||!SameRig(identity,v.pose)){refusedRig.fetch_add(1,std::memory_order_relaxed);return false;}
    if(target.generation!=v.generation||target.look!=v.look||!current())return false;
    // The preceding animation callback and this actor still own these rows.
    // Leave position, scale and every eye, jaw, hair and expression row alone.
    auto q=v.pose.rotation;
    for(unsigned i=0;i<target.joint.size();++i)
        if(!partner_input::JointWrite(actor,target.rows+48ull*target.joint[i]+16,q[i].data(),sizeof q[i],SafeRW))return false;
    accepted.fetch_add(1,std::memory_order_relaxed);
    return true;
}
}
