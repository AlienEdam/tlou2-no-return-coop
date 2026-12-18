#pragma once
#include "partner_bench_object.hpp"
#include "extra_bench.hpp"
#include "breakable_glass_native.hpp"
#include "equipment_native.hpp"
#include "partner_backpack.hpp"
#include "lib/enemy/native.hpp"

namespace standalone::bench {
namespace inventory=equipment::owner_inventory;
inline up::Item Item(Object body,Id weapon,std::uintptr_t ptr){
    return {weapon,{body.entry,body.generation,0},ptr,0};
}
inline bool Match(std::uintptr_t ptr,Id weapon){
    equipment::Reader read;Id actual{};
    return ptr&&equipment::IsWeapon(read,mem::game,ptr)&&mem::Read(ptr+0x840,actual)&&actual==weapon;
}
inline Sample Capture(SceneState scene,const native_join::Body& player,Id now){
    if(!owner.Observe(scene.scene,scene.place,scene.ready,scene.outsideRun))return {};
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

struct Game {
    void* vm{};
    Id now{};
    Id base=mem::game;
    equipment::Reader read{};
    inline static Id retry{};
    bool Invoke(const pin_match::Pin& fn,std::initializer_list<Id> args,Id& answer)const{
        Id result[8]{};
        if(!vm||!r15_context::OwnsIdleFrame()||
           !nr_enemy::GuardedNative(reinterpret_cast<nr_enemy::Native>(mem::game+fn.rva),
                                   result,args.size(),args.begin(),vm))return false;
        answer=result[0];return true;
    }
    Id Lookup(Id process)const{return breakables::native::Lookup(process);}
    bool Match(Id ptr,Id weapon)const{return bench::Match(ptr,weapon);}
    bool Ready(Id weapon)const{
        return now>=retry&&equipment::VisibleModel(weapon)&&equipment::AssetReady(weapon);
    }
    Id Create(const State& remote)const{
        Frame frame(remote.pose);Id id{};
        Invoke(pin::Spawn,{remote.weapon,reinterpret_cast<Id>(&frame),1,1,1,
            reinterpret_cast<Id>("coop-bench-display"),1,0,0,0,0,0},id);
        retry=id?0:now+RetryInterval;
        return id;
    }
    bool Mask(Id ptr,Object h,const State& remote)const{
        Id raw{};
        const auto allowed=equipment::AllowedUpgradeMask(remote.weapon);
        return mem::Read(ptr+up::InstanceMask,raw)&&!(remote.upgrades&~allowed)&&ident::Resolve(h)==ptr&&
            ((raw&allowed)==remote.upgrades||inventory::CommitMask(ptr,raw,allowed,remote.upgrades));
    }
    bool Place(Id id,const native_join::Body& pose)const{
        Frame frame(pose);Id answer{};
        return Invoke(pin::Place,{id,reinterpret_cast<Id>(&frame)},answer);
    }
    bool Visible(Id ptr,bool& visible)const{return equipment::PropVisible(ptr,visible);}
    bool Reveal(Id ptr)const{return equipment::SetPropVisible(ptr,true);}
};
namespace extra {
bool Displayable(const native_join::Presence&,bool,Id,bool&,Game&);
void Light(bool,Lamp,Game&);
}
inline void Present(bool paired,Id ticket,mem::Handle local,mem::Handle partner,
                    const native_join::Presence& peer,Id now,void* vm){
    static Display<Copy> display;
    Game stock{vm,now};
    if(!display.handle&&!peer.bench.state.weapon){extra::Light(false,Lamp::Unknown,stock);return;}
    const auto& state=peer.bench.state;
    const bool allowed=paired&&peer.scene==native_join::Scene::Hub&&peer.inventory.Sane()&&
        peer.inventory.Find(state.weapon)&&state.Valid(peer.body)&&local!=partner&&
        mem::Seat(0)==local&&mem::Seat(1)==partner&&mem::Resolve(local)&&mem::Resolve(partner);

    const bool busy=owner.Busy();
    bool separate{};
    const bool displayable=allowed&&(!extra::enabled||
        (state.weapon&&now<peer.bench.at&&extra::Displayable(peer,busy,now,separate,stock)));
    extra::Light(displayable&&ticket&&!busy,peer.bench.lamp,stock);
    const Scope scope{displayable?ticket:0,peer.place.sub,peer.fxIncarnation,local.generation,partner.generation};
    Renderer<Game> game{stock,separate};
    display.Step(scope,busy&&!separate,state,peer.bench.at,now,game);
}
}
