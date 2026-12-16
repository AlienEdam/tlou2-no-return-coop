#pragma once
#include "partner_bench_object.hpp"
#include <intrin.h>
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
inline Sample Capture(native_join::Scene scene,native_join::Place place,bool ready,const native_join::Body& player,Id now){
    if(!owner.Busy())return {};
    std::uint8_t noReturn{},active{};
    const bool outsideRun=scene==native_join::Scene::Menu&&mem::Read(mem::game+0x4169f98,noReturn)&&
        !noReturn&&mem::Read(mem::game+0x4162d50,active)&&!active;
    if(!owner.Observe(scene,place,ready,outsideRun))return {};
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

// The script wrapper discards the pointer and returns only its process ID.
// Observe the direct creator return inside our own call, before name lookup.
// Its Win64 arguments include ten stack slots. Other callers pass through.
using CreateFn=Id(__fastcall*)(Id,Id,Id,unsigned,Id,unsigned,Id,std::uint8_t,std::uint8_t,Id,
                               std::uint8_t,std::uint8_t,std::uint8_t,Id);
inline CreateFn originalCreate{};
inline thread_local Creation* pending{};
inline Id __fastcall ObserveCreate(Id a,Id b,Id c,unsigned d,Id e,unsigned f,Id g,std::uint8_t h,
                                 std::uint8_t i,Id j,std::uint8_t k,std::uint8_t l,std::uint8_t m,Id n){
    auto* const request=reinterpret_cast<Id>(_ReturnAddress())==mem::game+pin::CreateReturn?pending:nullptr;
    if(request)pending=nullptr;
    const auto ptr=originalCreate(a,b,c,d,e,f,g,h,i,j,k,l,m,n);
    if(request){
        const auto saved=GetLastError();
        equipment::Reader read;
        request->Witness(read,ptr);
        SetLastError(saved);
    }
    return ptr;
}
inline bool Install(Id base){
    return MH_CreateHook(reinterpret_cast<void*>(base+pin::Create.rva),reinterpret_cast<void*>(&ObserveCreate),
                         reinterpret_cast<void**>(&originalCreate))==MH_OK;
}
struct Game {
    void* vm{};
    Id now{};
    bool departed{};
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
        return now>=retry&&!pending&&equipment::VisibleModel(weapon)&&equipment::AssetReady(weapon);
    }
    void Create(const State& remote,Creation& made)const{
        Frame frame(remote.pose);Id id{};
        retry=now+300;
        pending=&made;
        Invoke(pin::Spawn,{remote.weapon,reinterpret_cast<Id>(&frame),1,1,1,
            reinterpret_cast<Id>("coop-bench-display"),1,0,0,0,0,0},id);
        pending=nullptr;
        made.Returned(id);
    }
    bool Kill(Id id)const{
        Id answer{};
        const bool ok=Invoke(pin::Kill,{id},answer);
        if(ok)retry=0;
        return ok;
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
    void Reveal(Id ptr)const{equipment::SetPropVisible(ptr,true);}
};
inline void Present(bool paired,bool departed,Id ticket,mem::Handle local,mem::Handle partner,
                    const native_join::Presence& peer,Id now,void* vm){
    static Display<Creation> display;
    if(!display.handle&&!peer.bench.state.weapon)return;
    const auto& state=peer.bench.state;
    const bool allowed=paired&&peer.scene==native_join::Scene::Hub&&peer.inventory.Sane()&&
        peer.inventory.Find(state.weapon)&&state.Valid(peer.body)&&local!=partner&&
        mem::Seat(0)==local&&mem::Seat(1)==partner&&mem::Resolve(local)&&mem::Resolve(partner);
    const Scope scope{allowed?ticket:0,peer.place.sub,peer.fxIncarnation,local.generation,partner.generation};
    Game stock{vm,now,departed};
    Renderer<Game> game{stock};
    display.Step(scope,owner.Busy(),state,peer.bench.at,now,game);
}
}
