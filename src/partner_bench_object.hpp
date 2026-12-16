#pragma once
#include "partner_bench_capture.hpp"
#include "equipment_upgrade_hook.hpp"
#include "audio_identity.hpp"

namespace standalone::bench {
namespace ident=r15_audio::identity;
namespace up=equipment::upgrade_native;
using Object=ident::Body;

// Stock keeps only the process ID for teardown. A visual handle is optional
// and is acquired later, only when the viewer can resolve the model.
struct Copy {
    Id id{};
    Object visual{};
    bool killing{},teardown{},showPending{};
    explicit operator bool()const{return id!=0;}
};

template<class Read> bool ExcludesCopy(Read& read,const up::Head& head,Object h){
    if(h)return up::Excludes(read,head,{0,{h.entry,h.generation,0},0,0});
    // Even before the first successful presentation, protect both inventories.
    for(unsigned i=0;i<head.count;++i){
        mem::Handle item{};
        if(!read(head.entries+0x38*i+0x28,item))return false;
        if(!item.slot&&!item.generation)continue;
        const auto ptr=equipment::Live(read,item.slot,item.generation);
        Id process{};
        if(!ptr||!read(ptr+0xc0,process)||process==h.id||equipment::Live(read,item.slot,item.generation)!=ptr)return false;
    }
    return true;
}

// Seat() collapses an unreadable handle into an empty one. Read and recheck
// the raw slots here. Only cleanup may proceed with a confirmed absent seat.
template<class Read> bool OutsideInventories(Read& read,Id base,Object h,bool cleanup){
    mem::Handle seats[2]{};
    for(unsigned i=0;i<2;++i){
        auto& seat=seats[i];
        if(!read(base+0x41227b0+16*i,seat))return false;
        if(!seat.slot&&!seat.generation&&cleanup)continue;
        const auto actor=equipment::Live(read,seat.slot,seat.generation);
        Id inventory{},again{},table{};up::Head head{},after{};std::uint8_t flags{};
        if(!actor||!read(actor+0xc,flags)||(flags&1)||!read(actor+0x2ec8,inventory)||!inventory||
           !read(inventory,table)||table!=base+0x2cb9600||!read(inventory+0x10,head)||!up::SaneHead(head)||
           !ExcludesCopy(read,head,h)||!read(inventory+0x10,after)||head!=after||
           !read(actor+0x2ec8,again)||again!=inventory||equipment::Live(read,seat.slot,seat.generation)!=actor)return false;
    }
    for(unsigned i=0;i<2;++i){
        mem::Handle again{};
        if(!read(base+0x41227b0+16*i,again)||!up::SameHandle(again,seats[i]))return false;
    }
    return true;
}

template<class Stock> struct Renderer {
    Stock& game;
    Copy Spawn(const State& state){
        if(!Eligible(state.weapon)||owner.Busy()||!game.Ready(state.weapon))return {};
        return {game.Create(state)};
    }
    bool Live(Copy& copy,Id)const{
        copy.teardown|=game.departed;
        const auto h=copy.visual;
        Id ptr{},again{};unsigned generation{};std::uint8_t flags{};
        if(!h||!game.read(h.entry+8,ptr))return true;
        if(!ptr){
            // A registry miss alone proves nothing. An empty slot after a
            // removal request or confirmed scene teardown also needs rechecking.
            if((!copy.killing&&!copy.teardown)||!game.read(h.entry+8,again)||again)return true;
        }else{
            if(!game.read(ptr+0x94,generation)||!generation||!game.read(ptr+0xc,flags)||
               !game.read(h.entry+8,again)||again!=ptr)return true;
            if(generation==h.generation&&!(flags&1))return true;
            Id self{};unsigned check{};
            if(!game.read(ptr+0x80,self)||self!=h.entry||!game.read(ptr+0x94,check)||check!=generation||
               !game.read(h.entry+8,again)||again!=ptr)return true;
        }
        up::displayRoute.Set();
        return false;
    }
    Id Verified(Object h,Id weapon)const{
        const auto ptr=game.Lookup(h.id);
        return ptr&&h&&up::displayRoute.Matches(game.read,ptr)&&game.Match(ptr,weapon)&&
            ident::Resolve(h)==ptr?ptr:0;
    }
    bool Retire(Copy& copy,Id weapon){
        if(!Live(copy,weapon))return true;
        if(copy.killing)return false;
        const auto h=copy.visual;
        if(!OutsideInventories(game.read,game.base,h?h:Object{0,copy.id,0},true))return false;
        // Never target a replacement in a known slot. No name lookup or
        // constructor observation is required to submit the stock ID.
        if(h&&!ident::Resolve(h))return false;
        if(!game.Kill(copy.id))return false;
        copy.killing=true;
        return !h||!Live(copy,weapon);
    }
    bool Show(Copy& copy,const State& state){
        if(!copy.visual){
            const auto ptr=game.Lookup(copy.id);
            const auto body=ident::BodyOf(ptr);
            if(!body||body.id!=copy.id||!game.Match(ptr,state.weapon)||
               !OutsideInventories(game.read,game.base,body,false)||ident::Resolve(body)!=ptr)return false;
            copy.visual=body;
            up::displayRoute.Set(body.entry,body.generation,body.id);
        }
        const auto h=copy.visual;
        const auto ptr=Verified(h,state.weapon);
        if(!ptr||owner.Busy()||!OutsideInventories(game.read,game.base,h,false)||Verified(h,state.weapon)!=ptr)return false;
        if(!game.Mask(ptr,h,state)||Verified(h,state.weapon)!=ptr||!game.Place(h.id,state.pose))return false;
        const auto at=Verified(h,state.weapon);
        if(!at||at!=ptr)return false; // retry the same lifetime after a move
        bool visible{};
        if(!game.Visible(at,visible)){Count(counts.visibilityReadFailed);return false;}
        if(!visible){
            if(!copy.showPending&&Verified(h,state.weapon)==at){
                copy.showPending=true;game.Reveal(at);
            }
            return false; // asynchronous event, wait for readback
        }
        if(Verified(h,state.weapon)!=at)return false;
        copy.showPending=false;return true;
    }
};
}
