// Included after the existing head pose accessors in the player animation host.
#pragma once
#include "partner_hideout_pose.hpp"

namespace standalone::partner_hideout {
struct Map {
    std::uintptr_t art{},names{},hier{};
    unsigned rig{},hierarchy{},named{},raw{};
    std::array<unsigned,Bones.size()> joints{};
    bool valid{};
    std::uint8_t gripMask{};std::array<unsigned,GripBones.size()> grip{};
};
inline const Map* Indices(const partner_head::View& v){
    static thread_local std::array<Map,3> cache{};
    static thread_local unsigned next{};
    const unsigned named=Rd<unsigned>(v.art+0x44),raw=Rd<std::uint16_t>(v.hier+0x10);
    if(!v.rows||named<Bones.size()||named>4096||raw<Bones.size()||raw>4096)return nullptr;
    for(auto& entry:cache){
        if(entry.art!=v.art||entry.names!=v.names||entry.hier!=v.hier||entry.rig!=v.skeleton||
           entry.hierarchy!=v.hierarchy||entry.named!=named||entry.raw!=raw)continue;
        if(!entry.valid)return nullptr;
        for(unsigned i=0;i<Bones.size();++i)if(Rd<std::uint64_t>(v.names+16ull*entry.joints[i])!=Bones[i]){
            entry={};return nullptr;
        }
        return &entry;
    }
    auto& m=cache[next++%cache.size()];m={v.art,v.names,v.hier,v.skeleton,v.hierarchy,named,raw};
    for(unsigned i=0;i<Bones.size();++i){
        if(!effect_row_detail::JointIndex(v.names,named,Bones[i],m.joints[i])||m.joints[i]>=raw)return nullptr;
    }
    for(unsigned i=0;i<GripBones.size();++i)if(effect_row_detail::JointIndex(v.names,named,GripBones[i],m.grip[i])&&m.grip[i]<raw)
        m.gripMask|=static_cast<std::uint8_t>(1u<<i);
    m.valid=true;return &m;
}
inline Pose Capture(std::uintptr_t actor,bool inventory=false){
    const auto v=partner_head::Inspect(actor);const auto* m=Indices(v);
    if(!m)return {};
    Pose p{v.skeleton,v.hierarchy};
    for(unsigned i=0;i<Bones.size();++i)
        if(!SafeRW(v.rows+48ull*m->joints[i]+16,p.rotation[i].data(),sizeof(Q),false))return {};
    if(inventory)for(unsigned i=0;i<GripBones.size();++i)if(m->gripMask&(1u<<i)){
        const auto idx=m->grip[i];auto& j=p.grip.joints[i];const auto row=v.rows+48ull*idx;
        if(Rd<std::uint64_t>(v.names+16ull*idx)==GripBones[i]&&SafeRW(row+16,j.rotation.data(),16,false)&&
           SafeRW(row+32,j.position.data(),12,false)&&JointValid(j))p.grip.mask|=static_cast<std::uint8_t>(1u<<i);
    }
    if(!SafeRW(v.rows+48ull*m->joints[0]+32,p.pelvis.data(),12,false)||!Valid(p)||v!=partner_head::Inspect(actor))return {};
    return p;
}
template<class Current> bool Apply(std::uintptr_t actor,const Pose& p,Current current){
    if(!Valid(p)||!current())return false;
    const auto v=partner_head::Inspect(actor);const auto* m=Indices(v);
    if(!m||v.skeleton!=p.rig||v.hierarchy!=p.hierarchy||v!=partner_head::Inspect(actor)||!current())return false;
    // The mesh consumes the local pose. Keep root/locomotion, scale, face,
    // neck, fingers and look-specific helper joints with their native owners.
    for(unsigned i=0;i<Bones.size();++i){
        auto q=p.rotation[i];if(!SafeRW(v.rows+48ull*m->joints[i]+16,q.data(),sizeof(q),true))return false;
    }
    auto pos=p.pelvis;
    if(!SafeRW(v.rows+48ull*m->joints[0]+32,pos.data(),12,true))return false;
    if(GripValid(p.grip)&&current()){
        for(unsigned i=0;i<GripBones.size();++i)if((p.grip.mask&m->gripMask)&(1u<<i)){
            const auto idx=m->grip[i];const auto row=v.rows+48ull*idx;auto j=p.grip.joints[i];
            if(Rd<std::uint64_t>(v.names+16ull*idx)!=GripBones[i]||!SafeRW(row+16,j.rotation.data(),16,true)||
               !SafeRW(row+32,j.position.data(),12,true))return false;
        }
    }
    return true;
}
struct Bound {
    std::uintptr_t actor{};
    unsigned generation{};
    std::uint64_t look{},epoch{},at{};
    Pose pose{};
};
class Buffer {
    std::mutex guard_;
    Bound value_{};
    std::atomic<std::uint64_t> revision_{};std::uint64_t written_{};
public:
    void Clear(){revision_.fetch_add(1,std::memory_order_release);}
    void Put(const Bound& v){
        const auto revision=revision_.load(std::memory_order_acquire);
        std::unique_lock lock(guard_,std::try_to_lock);
        if(lock){value_=v;written_=revision;}
    }
    Pose Get(std::uintptr_t actor,unsigned generation,std::uint64_t look,std::uint64_t epoch,std::uint64_t now){
        std::unique_lock lock(guard_,std::try_to_lock);
        if(lock&&written_==revision_.load(std::memory_order_acquire)&&value_.actor==actor&&value_.generation==generation&&
           value_.look==look&&value_.epoch==epoch&&now>=value_.at&&now-value_.at<=100)return value_.pose;
        return {};
    }
};
inline Buffer owner,observer;
inline std::atomic<std::uintptr_t> collectFor{};
inline std::atomic<std::uintptr_t> inventoryActor{};
inline std::atomic<std::uint64_t> samples{},writes{};
}
