#pragma once
#include "clicker_reaction.hpp"
#include "infected_archetype.hpp"
#include "lib/run-join/encounter-join/join_net.hpp"

namespace standalone::clicker_reaction {
using Packet=std::array<std::uint8_t,176>;
inline bool IsWire(std::span<const std::uint8_t> w){return w.size()==Packet{}.size()&&w[0]=='N'&&(w[1]=='G'||w[1]=='H')&&w[2]=='R'&&(w[3]>='1'&&w[3]<='6');}
inline bool HostWire(std::span<const std::uint8_t> w){return IsWire(w)&&w[1]=='H';}
inline Packet Encode(const encounter_join::Digest& key,const Key& k,const Witness& r,bool signedStun=false,Id now=0,bool supportsKnee=false,bool supportsLeg=false){
    Packet w{'N','G','R','1'};if(k.hostOrigin)w[1]='H';size_t pos=4;
    if(r.thrownImpact)w[3]='4';else if(r.firearmWitness)w[3]='3';else if(r.fromLayer)w[3]='2';
    const bool knee=supportsKnee&&signedStun&&r.knee&&!r.fromLayer&&!r.thrownImpact&&
        (r.endTick||(now>=r.firstTick&&r.window.Aged(now-r.firstTick).Valid()));
    const bool leg=supportsLeg&&signedStun&&r.leg&&!r.knee&&!r.fromLayer&&!r.thrownImpact&&
        r.nativeStun==2&&r.firstFrame&&r.firstPhase<1&&
        (r.endTick||(now>=r.firstTick&&r.window.Aged(now-r.firstTick).Valid()));
    if(knee)w[3]='5';
    else if(leg)w[3]='6';
    auto put=[&](Id v,unsigned n){for(unsigned i=0;i<n;++i)w[pos++]=static_cast<std::uint8_t>(v>>(8*i));};
    put(k.scope.hostBoot,8);put(k.scope.guestBoot,8);put(k.scope.run,4);put(k.scope.encounter,4);
    put(k.serial,8);put(k.target.spawner,8);put(k.target.occurrence,2);put(k.target.guestId,8);put(k.target.hostId,8);
    put(r.symbol,8);put(r.onset,8);put(r.firstTick,8);put(r.firstFrame,8);put(r.endTick,8);
    // The selector has 16 bits. Number every emission independently of
    // playback permissions, including a selection before script evaluation.
    if(!r.copyNumber||r.copyNumber>255||r.candidates>65535)return {};
    auto count=r.candidates|0xa0000000u|(r.copyNumber<<16);
    if(r.withdrawn&&!r.endTick)count|=0x01000000u;
    put(r.generation,4);put(r.index,4);put(count,4);
    // Impact contacts have no hit zone. Keep the age of this evaluation on retransmit
    // so both the visual phase and the native deadline advance on the observer.
    const auto age=r.firstTick&&now>=r.firstTick?(std::min)(now-r.firstTick,Id(NativeWindow::limit)):0;
    put((r.thrownImpact||knee||leg)?age:r.zone,4);put(std::bit_cast<unsigned>(r.firstPhase),4);put(r.nativeStun,1);put(r.hasImpact,1);
    for(float value:r.impactLocal)put(std::bit_cast<unsigned>(value),4);
    if(signedStun&&r.nativeStun==2&&r.firstTick&&!r.endTick&&now>=r.firstTick){
        const auto window=r.window.Aged(now-r.firstTick);
        put(window.flags,4);put(window.milliseconds,4);
    }
    const auto mac=encounter_join::Hmac(key,std::span(w).first(144));
    std::copy(mac.begin(),mac.end(),w.begin()+144);return w;
}
// Agreement governs grants only. A stop travels in either direction even
// while offers are missing. Apply this policy only after full validation.
struct WoundAgreement {
    bool reactions{},signedStun{},thrown{},knee{},leg{};
    bool Allows(const Witness& w)const{
        return w.StopsStun()||(reactions&&(!w.thrownImpact||thrown));
    }
    bool Admit(Witness& w)const{
        if(!Allows(w))return false;
        if(w.StopsStun())w.window={};
        else if(!signedStun){
            if(w.knee)w.deferred=std::exchange(w.window,{});
            else if(w.leg||w.thrownImpact||w.window.Valid())return false;
        }
        if(!signedStun||!knee)w.knee=false;
        if(w.leg&&(!signedStun||!leg)){w.leg=false;w.legFallback=true;}
        return true;
    }
};
inline bool Decode(const encounter_join::Digest& key,std::span<const std::uint8_t> w,Key& k,Witness& r,WoundAgreement agreement){
    if(w.size()!=Packet{}.size()||!IsWire(w))return false;
    const auto mac=encounter_join::Hmac(key,w.first(144));unsigned diff{};
    for(unsigned i=0;i<32;++i)diff|=mac[i]^w[144+i];if(diff)return false;
    size_t pos=4;auto get=[&](unsigned n){Id v{};for(unsigned i=0;i<n;++i)v|=Id(w[pos++])<<(8*i);return v;};
    Key candidate;candidate.hostOrigin=HostWire(w);Witness sample;
    sample.thrownImpact=w[3]=='4';
    sample.knee=w[3]=='5';
    sample.leg=w[3]=='6';
    sample.fromLayer=w[3]=='2';sample.firearmWitness=w[3]=='3';
    candidate.scope={get(8),get(8),static_cast<unsigned>(get(4)),static_cast<unsigned>(get(4))};
    candidate.serial=get(8);candidate.target={get(8),static_cast<std::uint16_t>(get(2)),get(8),get(8)};
    sample.symbol=get(8);sample.onset=get(8);sample.firstTick=get(8);sample.firstFrame=get(8);sample.endTick=get(8);
    sample.generation=static_cast<unsigned>(get(4));sample.index=static_cast<unsigned>(get(4));
    sample.candidates=static_cast<unsigned>(get(4));sample.zone=static_cast<unsigned>(get(4));
    if((sample.candidates&0xfe000000u)==0xa0000000u){
        sample.copyNumber=(sample.candidates>>16)&255;
        sample.withdrawn=(sample.candidates&0x01000000u)!=0;
        sample.candidates&=65535;
        if(!sample.copyNumber)return false;
    }
    if(sample.knee||sample.leg)sample.firearmWitness=!infected_archetype::Clicker(candidate.target.spawner);
    if(sample.thrownImpact||sample.knee||sample.leg){
        if(sample.zone>NativeWindow::limit||(!sample.firstTick&&sample.zone))return false;
        sample.hasSendAge=sample.firstTick!=0;sample.sendAgeMs=sample.zone;sample.zone=UINT32_MAX;
    }
    sample.firstPhase=std::bit_cast<float>(static_cast<unsigned>(get(4)));sample.nativeStun=static_cast<unsigned>(get(1));
    const auto hasImpact=get(1);if(hasImpact>1)return false;sample.hasImpact=hasImpact!=0;
    for(auto& value:sample.impactLocal){value=std::bit_cast<float>(static_cast<unsigned>(get(4)));
        if(!std::isfinite(value)||std::abs(value)>4.f||(!sample.hasImpact&&value!=0))return false;}
    sample.window={static_cast<unsigned>(get(4)),static_cast<unsigned>(get(4))};
    if((sample.window.flags||sample.window.milliseconds)&&
       (!sample.window.Valid()||sample.nativeStun!=2||!sample.firstTick||sample.endTick))return false;
    if((sample.knee||sample.leg)&&(!sample.firstTick||!sample.firstFrame||sample.firstPhase>=1||sample.nativeStun!=2||
       (!sample.endTick&&(!sample.window.Valid()||sample.sendAgeMs>NativeWindow::limit-sample.window.milliseconds))))return false;
    if(!candidate.scope||!candidate.target||!candidate.serial||!sample||sample.candidates>65535||sample.nativeStun>2||
       (sample.firstTick?(sample.firstTick<sample.onset||!std::isfinite(sample.firstPhase)||sample.firstPhase<=0||sample.firstPhase>1):
       (sample.firstPhase!=-1||sample.firstFrame||sample.endTick))||(sample.endTick&&sample.endTick<sample.firstTick))return false;
    if(sample.withdrawn&&(sample.knee||sample.leg||sample.thrownImpact||sample.fromLayer||
       !sample.firstTick||!sample.firstFrame||sample.firstPhase>=1||sample.nativeStun!=2||sample.endTick))return false;
    if(!agreement.Admit(sample))return false;
    k=candidate;r=sample;return true;
}
inline bool Decode(const encounter_join::Digest& key,std::span<const std::uint8_t> w,Key& k,Witness& r,bool signedStun=false,bool supportsKnee=false,bool supportsLeg=false){
    return Decode(key,w,k,r,{true,signedStun,signedStun,supportsKnee,supportsLeg});
}
}
