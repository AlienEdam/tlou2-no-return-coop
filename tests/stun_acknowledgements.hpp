// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "../src/clicker_reaction_wire.hpp"
#include "../src/clicker_wound_playback.hpp"
#include "../src/melee.hpp"
#include <iostream>
#include <stdexcept>

namespace stun_ack_tests {
using namespace standalone;
namespace cr=clicker_reaction;
using Id=std::uint64_t;
using Bytes=std::span<const std::uint8_t>;
inline void Require(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}

struct Exchange {
    r97_melee::Messages tx{true},rx{true};
    nr_enemy::Link a{11,22,3,4,1000,true,false,true},b=a;
    explicit Exchange(bool host){a.host=host;b.host=!host;}
    static auto Sign(Bytes bytes){return encounter_join::Hmac({},bytes);}
    static bool Verify(Bytes bytes,Bytes tag){
        const auto mac=Sign(bytes);
        return std::equal(mac.begin(),mac.end(),tag.begin(),tag.end());
    }
};

// Generate the prior signed layout only in the receiver fixture. Production
// never emits it. The old sender had no way to flag a withdrawal.
inline cr::Packet Legacy(cr::Packet wire){
    wire[112]=wire[113]=0;
    const auto mac=encounter_join::Hmac({},std::span(wire).first(144));
    std::copy(mac.begin(),mac.end(),wire.begin()+144);
    return wire;
}

struct Layer {
    std::optional<float> CurrentPhase(Id,Id)const{return 0.f;}
    float Seconds(Id,Id)const{return 2.f;}
    void Fade(Id,Id,float)const{}
    template<class Check> bool PlayLayer(Id,Id,std::nullptr_t,float,float,Check check)const{return check();}
};
inline void Validation(){
    const cr::Key key{{11,22,3,4},{77,1,9001,9002},6,false};
    cr::Witness source{};
    source.symbol=451;source.onset=990;source.firstTick=1000;source.firstFrame=17;source.firstPhase=.01f;
    source.generation=12;source.candidates=1;source.index=0;source.nativeStun=2;
    source.firearmWitness=source.leg=true;source.window={512,3921};
    Require(!cr::IsWire(cr::Encode({},key,source,true,1170,true,true)),"missing send number accepted");
    source.copyNumber=1;
    const auto packet=cr::Encode({},key,source,true,1170,true,true);
    cr::Key id;cr::Witness w;
    Require(!cr::Decode({},packet,id,w,false,false,false),"signed stun support required");
    auto corrupt=packet;corrupt[120]^=1;
    Require(!cr::Decode({},corrupt,id,w,true,false,false),"damaged signature");
    // Re-sign invalid fields so all format checks must run before fallback.
    const auto reject=[&](cr::Packet bad){
        const auto mac=encounter_join::Hmac({},std::span(bad).first(144));
        std::copy(mac.begin(),mac.end(),bad.begin()+144);
        for(bool agreed:{true,false})Require(!cr::Decode({},bad,id,w,true,agreed,agreed),"invalid leg packet accepted");
    };
    auto tagged=source;tagged.copyNumber=7;
    auto numbered=cr::Encode({},key,tagged,true,1170,true,true);
    Require(Legacy(numbered)==Legacy(packet)&&cr::Decode({},Legacy(packet),id,w,true,true,true)&&
            !w.copyNumber&&w.leg&&w.sendAgeMs==170,"legacy leg timed copy");
    tagged.copyNumber=256;
    Require(!cr::IsWire(cr::Encode({},key,tagged,true,1170,true,true)),"send number overflow");
    Require(cr::Decode({},numbered,id,w,true,true,true)&&w.copyNumber==7,"copy tag lost");
    auto zero=numbered;zero[112]=0;reject(zero);
    auto unknown=numbered;unknown[113]|=2;reject(unknown);
    auto conflict=numbered;conflict[113]|=1;reject(conflict);
    numbered[112]^=1;
    Require(!cr::Decode({},numbered,id,w,true,true,true),"unsigned sequence change");
    // Serial, clip, evaluation tick and frame, generation, count, age, phase,
    // native state, impact presence, flags and remaining time.
    for(unsigned pos:{28,62,78,86,102,110,114,118,122,123,136,140}){
        auto bad=packet;
        if(pos==114||pos==118||pos==140)std::fill_n(bad.begin()+pos,4,std::uint8_t{0xff});
        else if(pos==123)bad[pos]=2;
        else std::fill_n(bad.begin()+pos,pos==122?1:4,std::uint8_t{});
        reject(bad);
    }
    auto excess=packet;
    excess[114]=0x30;excess[115]=0x75; // 30,000 ms plus a still-positive remaining time.
    reject(excess);
    auto ended=source;ended.endTick=999;
    reject(cr::Encode({},key,ended,true,1170,true,true));
    Require(cr::Decode({},packet,id,w,true,false,false)&&id==key&&w.legFallback&&!w.leg&&!w.knee&&
            w.sendAgeMs==170&&w.window.milliseconds==3751,"aged fallback");
    auto book=std::make_unique<cr::Ledger>();
    book->Wound(key,true,46,10,12,{},0,1179,true,true);
    book->Settled(key,true,0,false,{4,10,46,64});
    book->Peer(id,w,1180,10);
    const auto original=w;
    ++source.copyNumber;source.window.milliseconds=2600;
    Require(cr::Decode({},cr::Encode({},key,source,true,1190,true,true),id,w,true,false,false),"tighter repeat");
    book->Peer(id,w,1200,10);book->Peer(id,original,1201,10);
    unsigned visits{};
    book->Present(key.scope,1202,[&](const cr::Row& r){
        ++visits;
        Require(!r.OwnerStun()&&r.peerAt==1180&&r.ownerThrough==3600&&
                cr::OrdinaryStun(r,r.playback,1202,10).milliseconds==2398,"repeat reset age or deadline");
        auto free=[](){return cr::ControlRead{cr::Control::Free};};
        auto yes=[](){return true;};
        auto play=cr::PresentLayer(r,9002,1202,10,Layer{},yes,free,yes,[]{return 18;});
        Require(std::abs(play.submittedPhase-.111f)<.00001f,"fallback lost sender age");
        return play;
    });
    ++source.copyNumber;source.endTick=1200;
    Require(cr::Decode({},cr::Encode({},key,source,true,1200,true,true),id,w,true,false,false)&&
            w.endTick==1200&&w.legFallback,"lost signed end");
    book->Peer(id,w,1210,10);book->Peer(id,original,1211,10);
    book->Present(key.scope,1212,[&](const cr::Row& r){
        ++visits;
        Require(r.peer.endTick==1200&&!r.OwnerStun()&&!cr::OrdinaryStun(r,r.playback,1212,10).Valid(),"end reopened");
        return r.playback;
    });
    Require(visits==2,"missing fallback observation");
}
}
