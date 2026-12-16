#pragma once
#include "partner_bench_capture.hpp"
#include "audio_identity.hpp"
#include "breakable_glass_native.hpp"
#include "equipment_native.hpp"
#include "partner_backpack.hpp"
#include "lib/enemy/native.hpp"

namespace standalone::bench {
namespace ident=r15_audio::identity;
namespace up=equipment::upgrade_native;
namespace inventory=equipment::owner_inventory;
using Object=ident::Body;
inline up::Item Item(Object body,Id weapon,std::uintptr_t ptr){
    return {weapon,{body.entry,body.generation,0},ptr,0};
}
inline bool Match(std::uintptr_t ptr,Id weapon){
    equipment::Reader read;Id actual{};
    return ptr&&equipment::IsWeapon(read,mem::game,ptr)&&mem::Read(ptr+0x840,actual)&&actual==weapon;
}
inline Sample Capture(bool hub,const native_join::Body& player,Id now){
    if(!hub){
        // A transient player-body read failure is not a bench exit. The
        // stock dictionary will only be populated once during this visit.
        if(owner.Busy()&&mem::CurrentScene()!=native_join::Scene::Hub)owner.Reset();
        return {};
    }
    const auto process=owner.process.load(),key=owner.weapon.load();
    if(!process||!key||!owner.dictionary.load())return {};
    const auto ptr=breakables::native::Lookup(process);
    const auto identity=ident::BodyOf(ptr);
    bool visible{};State state{key};
    if(!identity||identity.id!=process||!Match(ptr,key)||!equipment::PropVisible(ptr,visible)||!visible||
       !inventory::OwnerWord(Item(identity,key,ptr),state.upgrades)||
       (!partner_backpack::RenderWorld(ptr,state.pose)&&!partner_backpack::ReadBoundWorld(ptr,state.pose))||
       !state.Valid(player)||owner.process.load()!=process||ident::Resolve(identity)!=ptr)return {};
    Count(counts.samples);return {state,now};
}

struct alignas(16) Frame {
    std::uint32_t tag[2]{0x7fcccccc,0x7fcccccc};
    Id parent{};
    native_join::Body relative{{0,0,0,0,0,0,0,1}},world{};
    explicit Frame(const native_join::Body& pose):world(pose){}
};
static_assert(sizeof(Frame)==80&&offsetof(Frame,world)==48);

inline bool OutsideInventories(const up::Item& item){
    equipment::Reader read;
    for(unsigned seat=0;seat<2;++seat){
        const auto h=mem::Seat(seat);
        if(!h.slot)continue;
        const auto actor=mem::Resolve(h);
        std::uintptr_t inv{},again{};up::Head head{},after{};
        if(!actor||!read(actor+0x2ec8,inv)||!inv||!read(inv+0x10,head)||!up::SaneHead(head)||
           !up::Excludes(read,head,item)||!read(inv+0x10,after)||head!=after||
           !read(actor+0x2ec8,again)||again!=inv||mem::Seat(seat)!=h)return false;
    }
    return true;
}
struct Game {
    void* vm{};
    Id now{};
    inline static Id retry{};
    bool Invoke(const pin_match::Pin& fn,std::initializer_list<Id> args,Id& answer)const{
        Id result[8]{};
        if(!vm||!r15_context::OwnsIdleFrame()||
           !nr_enemy::GuardedNative(reinterpret_cast<nr_enemy::Native>(mem::game+fn.rva),
                                   result,args.size(),args.begin(),vm))return false;
        answer=result[0];return true;
    }
    // A temporarily unavailable name lookup must not orphan a live object.
    // Only an empty, retired or reused slot proves this lifetime has ended.
    bool Live(Object h,Id)const{
        std::uintptr_t object{},again{};unsigned generation{};std::uint8_t flags{};
        if(!mem::Read(h.entry+8,object))return true;
        if(!object)return false;
        if(!mem::Read(object+0x94,generation)||!mem::Read(object+0xc,flags)||
           !mem::Read(h.entry+8,again)||again!=object)return true;
        return generation==h.generation&&!(flags&1);
    }
    bool Verified(Object h,Id weapon)const{
        const auto p=ident::Resolve(h);
        return p&&Match(p,weapon)&&breakables::native::Lookup(h.id)==p;
    }
    bool Retire(Object h,Id weapon)const{
        if(!Live(h,weapon))return true;
        const auto p=ident::Resolve(h);
        if(!p||!Verified(h,weapon)||!OutsideInventories(Item(h,weapon,p))||!Verified(h,weapon))return false;
        Id result{};
        if(!Invoke(pin::Kill,{h.id},result)||(!result&&Live(h,weapon)))return false;
        up::displayObject.store(0,std::memory_order_release);
        retry=0;return true;
    }
    Object Spawn(const State& remote)const{
        if(now<retry||owner.Busy()||!equipment::VisibleModel(remote.weapon)||!equipment::AssetReady(remote.weapon))return {};
        Frame frame(remote.pose);Id id{};
        // Match the bench's standalone ProcessWeapon arguments. Only a local
        // constant can supply the diagnostic name. No player or inventory call.
        retry=now+300;
        if(!Invoke(pin::Spawn,{remote.weapon,reinterpret_cast<Id>(&frame),1,1,1,
            reinterpret_cast<Id>("coop-bench-display"),1,0,0,0,0,0},id)||!id)return {};
        const auto p=breakables::native::Lookup(id);
        const auto h=ident::BodyOf(p);
        if(!h||h.id!=id)return {};
        return h;
    }
    bool Show(Object h,const State& remote)const{
        const auto p=ident::Resolve(h);
        if(!p||owner.Busy()||!Verified(h,remote.weapon)||!OutsideInventories(Item(h,remote.weapon,p))||!Verified(h,remote.weapon))return false;
        up::displayProcess=h.id;up::displayGeneration=h.generation;
        up::displayObject.store(p,std::memory_order_release);
        // Only the visual instance word is needed. The stock purchase route
        // can select a profile, change resources, notify the HUD and save.
        Id raw{};
        const auto allowed=equipment::AllowedUpgradeMask(remote.weapon);
        if(!mem::Read(p+up::InstanceMask,raw)||(remote.upgrades&~allowed)||ident::Resolve(h)!=p||
           ((raw&allowed)!=remote.upgrades&&!inventory::CommitMask(p,raw,allowed,remote.upgrades)))return false;
        Frame frame(remote.pose);Id result{};
        if(!Verified(h,remote.weapon)||!Invoke(pin::Place,{h.id,reinterpret_cast<Id>(&frame)},result)||
           !Verified(h,remote.weapon)||ident::Resolve(h)!=p)return false;
        bool visible{};
        if(equipment::PropVisible(p,visible)&&!visible)return equipment::SetPropVisible(p,true);
        return true;
    }
};
inline void Present(bool paired,Id ticket,mem::Handle local,mem::Handle partner,
                    const native_join::Presence& peer,Id now,void* vm){
    static Display<Object> display;
    if(!display.handle&&!peer.bench.state.weapon)return;
    const auto& state=peer.bench.state;
    const bool allowed=paired&&peer.scene==native_join::Scene::Hub&&peer.inventory.Sane()&&
        peer.inventory.Find(state.weapon)&&state.Valid(peer.body)&&local!=partner&&
        mem::Seat(0)==local&&mem::Seat(1)==partner&&mem::Resolve(local)&&mem::Resolve(partner);
    const Scope scope{allowed?ticket:0,peer.place.sub,peer.fxIncarnation,local.generation,partner.generation};
    Game game{vm,now};
    display.Step(scope,owner.Busy(),state,peer.bench.at,now,game);
    if(!display.handle)up::displayObject.store(0,std::memory_order_release);
}
}
