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
    std::uint64_t retryAt{};
};
// Inventory body rows are admitted by their own names and rig identity.
// Outfit-specific ordering of unrelated joints does not identify a body.
inline partner_head::View BodyView(std::uintptr_t actor){
    partner_head::View v{};
    if(!San(actor))return {};
    v.generation=Rd<unsigned>(actor+0x94);v.look=Rd<std::uint64_t>(actor+0x180);
    v.fg=Rd<std::uintptr_t>(actor+0x1c0);
    if(!v.generation||!v.look||!San(v.fg))return {};
    v.rows=Rd<std::uintptr_t>(v.fg+0xe0);v.art=Rd<std::uintptr_t>(v.fg+0x28);
    if(!San(v.rows)||!San(v.art))return {};
    v.skeleton=Rd<unsigned>(v.art+0x34);v.names=Rd<std::uintptr_t>(v.art+0x68);v.hier=Rd<std::uintptr_t>(v.art+0x50);
    if(!v.skeleton||!San(v.names)||!San(v.hier)||Rd<std::uintptr_t>(v.fg+0xd8)!=v.hier)return {};
    v.hierarchy=Rd<unsigned>(v.hier+4);return v.hierarchy?v:partner_head::View{};
}
inline const Map* Indices(const partner_head::View& v){
    static thread_local std::array<Map,3> cache{};
    static thread_local unsigned next{};
    const unsigned named=Rd<unsigned>(v.art+0x44),raw=Rd<std::uint16_t>(v.hier+0x10);
    if(!v.rows||named<Bones.size()||named>4096||raw<Bones.size()||raw>4096)return nullptr;
    for(auto& entry:cache){
        if(entry.art!=v.art||entry.names!=v.names||entry.hier!=v.hier||entry.rig!=v.skeleton||
           entry.hierarchy!=v.hierarchy||entry.named!=named||entry.raw!=raw)continue;
        if(!entry.valid&&GetTickCount64()<entry.retryAt)return nullptr;
        if(entry.valid){
            bool same=true;
            for(unsigned i=0;i<Bones.size()&&same;++i)same=Rd<std::uint64_t>(v.names+16ull*entry.joints[i])==Bones[i];
            if(same)return &entry;
        }
        entry={};break;
    }
    auto& m=cache[next++%cache.size()];m={v.art,v.names,v.hier,v.skeleton,v.hierarchy,named,raw};
    m.retryAt=GetTickCount64()+250;
    for(unsigned i=0;i<Bones.size();++i){
        if(!effect_row_detail::JointIndex(v.names,named,Bones[i],m.joints[i])||m.joints[i]>=raw)return nullptr;
    }
    for(unsigned i=0;i<GripBones.size();++i)if(effect_row_detail::JointIndex(v.names,named,GripBones[i],m.grip[i])&&m.grip[i]<raw)
        m.gripMask|=static_cast<std::uint8_t>(1u<<i);
    m.valid=true;return &m;
}
inline Pose Capture(std::uintptr_t actor,bool inventory=false){
    const auto v=BodyView(actor);const auto* m=Indices(v);
    if(!m)return {};
    Pose p{v.skeleton,v.hierarchy};
    for(unsigned i=0;i<Bones.size();++i)
        if(!SafeRW(v.rows+48ull*m->joints[i]+16,p.rotation[i].data(),sizeof(Q),false))return {};
    if(inventory)for(unsigned i=0;i<GripBones.size();++i)if(m->gripMask&(1u<<i)){
        const auto idx=m->grip[i];auto& j=p.grip.joints[i];const auto row=v.rows+48ull*idx;
        if(Rd<std::uint64_t>(v.names+16ull*idx)==GripBones[i]&&SafeRW(row+16,j.rotation.data(),16,false)&&
           SafeRW(row+32,j.position.data(),12,false)&&JointValid(j))p.grip.mask|=static_cast<std::uint8_t>(1u<<i);
    }
    if(inventory){
        p.legs.present=true;
        for(unsigned i=0;i<p.legs.position.size();++i)
            if(!SafeRW(v.rows+48ull*m->joints[FirstLeg+i]+32,p.legs.position[i].data(),12,false))return {};
        if(!ValidLegs(p.legs))p.legs={};
    }
    if(!SafeRW(v.rows+48ull*m->joints[0]+32,p.pelvis.data(),12,false)||!Valid(p)||v!=BodyView(actor))return {};
    return p;
}
template<class Current> bool Apply(std::uintptr_t actor,const Pose& p,Current current){
    if(!Valid(p)||!current())return false;
    const auto v=BodyView(actor);const auto* m=Indices(v);
    if(!m||v.skeleton!=p.rig||v.hierarchy!=p.hierarchy||v!=BodyView(actor)||!current())return false;
    // The mesh consumes the local pose. Keep root/locomotion, scale, face,
    // neck, fingers and look-specific helper joints with their native owners.
    for(unsigned i=0;i<Bones.size();++i){
        auto q=p.rotation[i];if(!partner_input::JointWrite(actor,v.rows+48ull*m->joints[i]+16,q.data(),sizeof(q),SafeRW))return false;
    }
    auto pos=p.pelvis;
    if(!partner_input::JointWrite(actor,v.rows+48ull*m->joints[0]+32,pos.data(),12,SafeRW))return false;
    if(ValidLegs(p.legs)&&current()){
        for(unsigned i=0;i<p.legs.position.size();++i){
            auto position=p.legs.position[i];
            if(!partner_input::JointWrite(actor,v.rows+48ull*m->joints[FirstLeg+i]+32,position.data(),12,SafeRW))return false;
        }
    }
    if(GripValid(p.grip)&&current()){
        for(unsigned i=0;i<GripBones.size();++i)if((p.grip.mask&m->gripMask)&(1u<<i)){
            const auto idx=m->grip[i];const auto row=v.rows+48ull*idx;auto j=p.grip.joints[i];
            if(Rd<std::uint64_t>(v.names+16ull*idx)!=GripBones[i]||!partner_input::JointWrite(actor,row+16,j.rotation.data(),16,SafeRW)||
               !partner_input::JointWrite(actor,row+32,j.position.data(),12,SafeRW))return false;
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
