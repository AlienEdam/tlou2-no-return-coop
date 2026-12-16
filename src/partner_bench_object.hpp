#pragma once
#include "partner_bench_capture.hpp"
#include "equipment_upgrade_hook.hpp"
#include "audio_identity.hpp"

namespace standalone::bench {
namespace ident=r15_audio::identity;
namespace up=equipment::upgrade_native;
using Object=ident::Body;

// A nonzero return is outstanding even when the process registry is not
// ready. Only the direct constructor result can attest the original lifetime.
struct Creation {
    Object body{};
    Id killAt{};
    explicit operator bool()const{return body.id!=0;}
    template<class Read> void Witness(Read& read,Id ptr){
        if(!ptr)return;
        for(unsigned attempt=0;attempt<3;++attempt){
            Object h{};
            if(read(ptr+0xc0,h.id)&&h.id)body.id=h.id;
            if(read(ptr+0x80,h.entry)&&h.entry&&read(ptr+0x94,h.generation)&&h.generation){
                body.entry=h.entry;body.generation=h.generation;return;
            }
        }
    }
    void Returned(Id id){
        if(id&&body.id&&id!=body.id)body={};
        if(id)body.id=id;
    }
};

// Seat() collapses an unreadable handle into an empty one. Read and recheck
// the raw slots here. Only cleanup may proceed with a confirmed absent seat.
template<class Read> bool OutsideInventories(Read& read,Id base,Object h,bool cleanup){
    mem::Handle seats[2]{};
    const up::Item item{0,{h.entry,h.generation,0},0,0};
    for(unsigned i=0;i<2;++i){
        auto& seat=seats[i];
        if(!read(base+0x41227b0+16*i,seat))return false;
        if(!seat.slot&&!seat.generation&&cleanup)continue;
        const auto actor=equipment::Live(read,seat.slot,seat.generation);
        Id inventory{},again{},table{};up::Head head{},after{};std::uint8_t flags{};
        if(!actor||!read(actor+0xc,flags)||(flags&1)||!read(actor+0x2ec8,inventory)||!inventory||
           !read(inventory,table)||table!=base+0x2cb9600||!read(inventory+0x10,head)||!up::SaneHead(head)||
           !up::Excludes(read,head,item)||!read(inventory+0x10,after)||head!=after||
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
    Creation Spawn(const State& state){
        if(!Eligible(state.weapon)||owner.Busy()||!game.Ready(state.weapon))return {};
        Creation made{};
        game.Create(state,made);
        const auto h=made.body;
        if(h)up::displayRoute.Set(h.entry,h.generation,h.id);
        return made;
    }
    bool Live(const Creation& made,Id)const{
        const auto h=made.body;
        Id ptr{},again{};unsigned generation{};std::uint8_t flags{};
        if(!h||!game.read(h.entry+8,ptr))return true;
        if(!ptr){
            // A registry miss alone proves nothing. An empty slot after a
            // removal request or confirmed scene teardown also needs rechecking.
            if((!made.killAt&&!game.departed)||!game.read(h.entry+8,again)||again)return true;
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
    bool Retire(Creation& made,Id weapon){
        if(!Live(made,weapon))return true;
        const auto h=made.body;
        if(made.killAt&&game.now-made.killAt<300)return false;
        const auto ptr=Verified(h,weapon);
        if(!ptr||!OutsideInventories(game.read,game.base,h,true)||Verified(h,weapon)!=ptr)return false;
        if(game.Kill(h.id))made.killAt=game.now;
        // Stock may acknowledge the request before retiring the object.
        return !Live(made,weapon);
    }
    bool Show(Creation& made,const State& state){
        const auto h=made.body;
        const auto ptr=Verified(h,state.weapon);
        if(!ptr||owner.Busy()||!OutsideInventories(game.read,game.base,h,false)||Verified(h,state.weapon)!=ptr)return false;
        if(!game.Mask(ptr,h,state)||Verified(h,state.weapon)!=ptr||!game.Place(h.id,state.pose))return false;
        const auto at=Verified(h,state.weapon);
        if(!at||at!=ptr)return false; // retry the same lifetime after a move
        bool visible{};
        if(!game.Visible(at,visible)){Count(counts.visibilityReadFailed);return false;}
        if(!visible){
            if(Verified(h,state.weapon)==at)game.Reveal(at);
            return false; // asynchronous event, wait for readback
        }
        return Verified(h,state.weapon)==at;
    }
};
}
