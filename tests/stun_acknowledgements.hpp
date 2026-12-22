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

struct Agreement {
    bool sendKnee{},receiveKnee{},sendLeg{},receiveLeg{};
    bool operator==(const Agreement&)const=default;
};

// Each exchange sends both ways before either reply arrives. The four bits
// are the shooter's knee and leg offers, then the observer's knee and leg.
// Only a knee seen in exchange one can be acknowledged in exchange two.
inline Agreement Expected(unsigned first,unsigned second){
    const bool shooter=(first&1)&&(first&4)&&(second&4);
    const bool observer=(first&4)&&(second&1);
    return {shooter,observer,shooter&&((first|second)&8),observer&&(first&1)&&((first|second)&2)};
}
struct Exchange {
    r97_melee::Messages tx{true},rx{true};
    nr_enemy::Link a{11,22,3,4,1000,true,false,true},b=a;
    std::array<std::vector<std::uint8_t>,6> packets;
    explicit Exchange(bool host){a.host=host;b.host=!host;}
    static auto Sign(Bytes bytes){return encounter_join::Hmac({},bytes);}
    static bool Verify(Bytes bytes,Bytes tag){
        const auto mac=Sign(bytes);
        return std::equal(mac.begin(),mac.end(),tag.begin(),tag.end());
    }
    void Deliver(bool forward,Bytes packet,Id now){
        a.at=b.at=now;
        Require((forward?rx:tx).Receive(packet,forward?b:a,forward?38:31,now,Verify),"offer refused");
    }
    void Send(Id now){
        for(auto& p:packets)p.clear();
        for(bool forward:{true,false}){
            a.at=b.at=now;
            auto capture=[&](Bytes p){
                if(p[6]==0xfc||p[6]==0xfa||p[6]==0xf9){
                    auto& out=packets[p[6]==0xf9?(forward?4:5):(forward?0:2)+(p[6]==0xfa)];
                    Require(out.empty(),"duplicate generated offer");
                    out.assign(p.begin(),p.end());
                }else if(p[6]==17)Deliver(forward,p,now); // Signed stun support stays available.
                return true;
            };
            (forward?tx:rx).Send(forward?a:b,forward?31:38,now,Sign,capture,true,true,true,true,true,true,true,true,true,true);
        }
        for(const auto& p:packets)Require(!p.empty(),"missing offer");
    }
    void Arrive(unsigned mask,Id now){
        for(unsigned i=0;i<packets.size();++i)if(mask&(1u<<i))Deliver(i<2||i==4,packets[i],now);
    }
    Agreement Read(){
        Require(tx.SupportsSignedStun(31)&&rx.SupportsSignedStun(38),"missing signed stun support");
        return {tx.SupportsKnee(31),rx.SupportsKnee(38,false),tx.SupportsLeg(31),rx.SupportsLeg(38)};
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

struct Wounds {
    std::unique_ptr<cr::Ledger> sender=std::make_unique<cr::Ledger>(),receiver=std::make_unique<cr::Ledger>();
    unsigned cases{},fallback{},lateAgreement{},leg{},knee{},ordinary{};
    void Check(bool host,bool human,bool early,bool positive,Agreement initial,Agreement later){
        // The reply arrives at 3010. The first send can cross that boundary.
        const Id first=early?3006:3014;
        const cr::Key key{{11,22,3,++cases},{human?77ULL:8410816843716098218ULL,1,9001,9002},6,host};
        wd::Input input{};input.joint=encounter_start::Sid("r_knee");
        cr::Sample s{8,7,6,451,first-10,1,0,true};
        sender->Wound(key,host,32,12,8,s,0,first-10,true,true,false,input);
        const bool evaluatedKnee=positive&&!early&&initial.sendKnee;
        sender->Evaluate(key.scope,first,17,[&](const cr::Row&,bool&,unsigned& stun,cr::NativeWindow& window,bool& found){
            stun=2;window={512,3921};found=evaluatedKnee;return std::optional<float>(.01f);
        });
        receiver->Wound(key,!host,46,10,12,{},0,first-1,true,true);
        receiver->Settled(key,true,0,false,{4,10,46,64});
        const bool markedLeg=!evaluatedKnee&&initial.sendLeg;
        const bool plain=markedLeg&&!initial.receiveLeg;
        const bool followLeg=markedLeg&&initial.receiveLeg;
        const bool followKnee=evaluatedKnee&&initial.receiveKnee;
        unsigned sends{},calls{};
        for(unsigned i=0;i<9;++i){
            const auto state=i?later:initial;
            const Id now=first+4+i*85;
            sender->Pending(key.scope,now,[&](const cr::Key& id,const cr::Witness& witness){
                const auto wire=cr::Encode({},id,witness,true,now,state.sendKnee,state.sendLeg);
                Require(wire[3]==(evaluatedKnee?'5':state.sendLeg?'6':'3'),"wrong negotiated format");
                cr::Key decoded;cr::Witness w;
                Require(cr::Decode({},wire,decoded,w,true,state.receiveKnee,state.receiveLeg)&&decoded==key,"lost wound");
                Require(w.window.milliseconds==3921-(now-first)&&w.firstTick==first,"wound clock shifted");
                if(wire[3]=='6')Require(w.sendAgeMs==now-first&&w.leg==state.receiveLeg&&
                    w.legFallback!=w.leg&&!w.knee,"leg gate or age");
                receiver->Peer(decoded,w,now+10,w.Timed()?10:0);
                ++sends;return true;
            },host);
            receiver->Present(key.scope,now+10,[&](const cr::Row& row){
                Require(row.key==key&&row.peerAt==first+14&&row.peer.firstTick==first&&
                        row.peer.leg==followLeg&&row.peer.knee==followKnee&&row.peer.legFallback==plain&&
                        row.OwnerStun()==(followLeg||followKnee),"repeat changed initial playback");
                if(plain)Require(row.ownerThrough==first+3921&&row.peer.sendAgeMs==4,"fallback deadline changed");
                auto play=row.playback;
                cr::ApplyNativeStun(row,play,now+10,10.f,[]{return cr::ControlRead{cr::Control::Free};},[&](auto w){
                    Require(!i&&!calls&&w.milliseconds==3907&&receiver->ReserveNative(row),"late or repeated request");
                    ++calls;play.nativeRequested=true;
                });
                return play;
            });
            Require(calls==1,"first eligible request missed");
        }
        Require(sends==8,"wrong repeat count");
        fallback+=plain;lateAgreement+=plain&&later.receiveLeg;
        leg+=followLeg;knee+=followKnee;ordinary+=!followLeg&&!followKnee;
    }
};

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
inline void Run(){
    Validation();
    Wounds test;
    for(bool host:{false,true})for(bool human:{false,true})
    for(unsigned first=0;first<16;++first)for(unsigned code=0;code<256;++code){
        // Each second-exchange packet independently arrives on time, late,
        // twice (on time and late), or never. Late copies land after send 1.
        unsigned onTime{},late{};
        for(unsigned i=0;i<4;++i){
            const unsigned route=(code>>(2*i))&3;
            if(route&1)onTime|=1u<<i;
            if(route&2)late|=1u<<i;
        }
        Exchange exchange(host);
        exchange.Send(1000);exchange.Arrive(first,1010);
        exchange.Send(3000);
        Require(exchange.Read()==Agreement{},"agreement before reply");
        exchange.Arrive(onTime,3010);
        const auto initial=exchange.Read();
        exchange.Arrive(late,3050);
        const auto later=exchange.Read();
        Require(initial==Expected(first,onTime)&&later==Expected(first,onTime|late),"unexpected acknowledgement state");
        test.Check(host,human,true,true,initial,later);
        test.Check(host,human,false,true,initial,later);
        test.Check(host,human,false,false,initial,later);
    }
    Require(test.cases==49152&&test.fallback&&test.lateAgreement&&test.leg&&test.knee,"incomplete agreement coverage");
    std::cout<<"PASS r746 "<<test.cases<<" acknowledgement schedules, "<<test.ordinary<<" ordinary, "
             <<test.leg<<" leg, "<<test.knee<<" knee, "<<test.fallback<<" leg fallbacks, "
             <<test.lateAgreement<<" late agreements, one immediate request each\n";
    std::cout<<"PASS r746 signed leg validation, age, tighter repeat, phase and end on ordinary playback\n";
}
}
