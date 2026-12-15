#pragma once
#include "types.hpp"
#include "../../infected_matcher.hpp"
#include "../run-join/encounter-join/join_net.hpp"
namespace nr_enemy {
constexpr std::size_t PayloadBytes=224,WireBytes=PayloadBytes+32;
static_assert(WireBytes!=encounter_join::WireBytes&&WireBytes!=encounter_join::EnemyWireBytes&&WireBytes!=encounter_join::FriendWireBytes&&WireBytes!=encounter_join::RulesWireBytes);
// NEC3 (dev4): an offer carries the sender's capabilities, and P1 sends hits. NEC2 peers fail authentication.
enum class Kind:unsigned {Offer=1,Observation=2,Hit=3,RootInterest=4,BoundMotion=5,HumanRootInterest=6,HumanMotion=7,MatcherInterest=8,MatcherMotion=9,MatcherStateInterest=10};
inline bool MatcherRequest(Kind k){return k==Kind::MatcherInterest||k==Kind::MatcherStateInterest;}
inline bool Bound(Kind k){return k==Kind::BoundMotion||k==Kind::HumanMotion||k==Kind::MatcherMotion;}
inline bool Motion(Kind k){return k==Kind::Observation||Bound(k);}
struct Packet {Kind kind{Kind::Offer};bool host{};std::uint64_t hostBoot{},joinBoot{},serial{};std::uint32_t run{},encounter{};Sample sample{};unsigned capabilities{};Hit hit{};standalone::infected_matcher::Intent matcher{};};
using Payload=std::array<std::uint8_t,PayloadBytes>;using Wire=std::array<std::uint8_t,WireBytes>;
inline constexpr std::uint32_t WireMagic=0x3743454e; // NEC7 carries the attacker and contact timing alongside the hit.
inline constexpr unsigned WireVersion=7;
inline Payload Encode(const Packet& p){
    Payload out{};std::size_t at=0;
    auto put=[&](std::uint64_t n,unsigned count){for(unsigned i=0;i<count;++i)out[at++]=static_cast<std::uint8_t>(n>>(8*i));};
    auto real=[&](float f){put(std::bit_cast<std::uint32_t>(f),4);};
    put(WireMagic,4);put(WireVersion,2);put(static_cast<unsigned>(p.kind),1);put(p.host?1:2,1);
    put(p.hostBoot,8);put(p.joinBoot,8);put(p.run,4);put(p.encounter,4);put(p.serial,8);
    put(p.kind==Kind::Offer?p.capabilities:0,4);
    if(Motion(p.kind)){const auto& s=p.sample;put(s.sequence,8);put(s.spawner,8);put(s.occurrence,2);put(s.look,8);put(s.age,4);put(s.poseReady,1);
        for(float f:s.pose.position)real(f);for(float f:s.pose.rotation)real(f);for(float f:s.velocity)real(f);put(s.capturedUs,4);
        const auto& a=s.attack;put(a.episode,8);
        if(a.episode){put(a.name,8);put(a.hostId,8);put(a.guestId,8);put(a.generation,4);put(a.capturedUs,4);
            for(float f:a.relative.position)real(f);for(float f:a.relative.rotation)real(f);}
        if(Bound(p.kind)){put(s.sourceId,8);put(s.targetId,8);put(s.sourceGeneration,4);put(s.sourceSkeleton,4);}
        if(p.kind==Kind::HumanMotion)put(static_cast<unsigned>(s.humanStance),1);
        if(p.kind==Kind::MatcherMotion&&!a.episode){
            const auto& m=p.matcher;
            for(auto v:m.desired)real(v);
            for(auto v:m.facing)real(v);
            real(m.scale);put(m.set,8);put(m.posture,8);put(m.captured,4);put(m.faceValid,1);put(static_cast<unsigned>(m.gait),1);
            if(m.gait==standalone::infected_matcher::Gait::Selected){put(m.selectedClip,8);real(m.selectedPhase);}
        }
    }
    else if(p.kind==Kind::Hit){const auto& h=p.hit;put(h.serial,8);put(h.spawner,8);put(h.occurrence,2);real(h.amount);put(h.age,4);put((h.grab?1u:0u)|(h.ranged?2u:0u),1);
        const auto& a=h.attack;put(a.hostId,8);put(a.guestId,8);put(a.episode,8);put(a.move,8);put(a.capturedUs,4);put(static_cast<unsigned>(a.cause),1);}
    return out;
}
inline bool Decode(std::span<const std::uint8_t> bytes,Packet& out){
    if(bytes.size()!=PayloadBytes)return false;std::size_t at=0;
    auto get=[&](unsigned count){std::uint64_t n=0;for(unsigned i=0;i<count;++i)n|=std::uint64_t(bytes[at++])<<(8*i);return n;};
    auto real=[&](){return std::bit_cast<float>(static_cast<std::uint32_t>(get(4)));};
    if(get(4)!=WireMagic||get(2)!=WireVersion)return false;Packet p;
    p.kind=static_cast<Kind>(get(1));const auto role=get(1);if(role!=1&&role!=2)return false;p.host=role==1;
    p.hostBoot=get(8);p.joinBoot=get(8);p.run=static_cast<unsigned>(get(4));p.encounter=static_cast<unsigned>(get(4));p.serial=get(8);
    if(!p.hostBoot||!p.joinBoot||p.hostBoot==p.joinBoot||!p.run||!p.encounter||!p.serial)return false;
    const auto capabilities=get(4);
    if(p.kind==Kind::Offer){if(capabilities&~std::uint64_t{CapKnown})return false;p.capabilities=static_cast<unsigned>(capabilities);}
    else if(capabilities)return false;
    if(Motion(p.kind)){
        if(!p.host)return false;auto& s=p.sample;s.hostBoot=p.hostBoot;s.joinBoot=p.joinBoot;s.run=p.run;s.encounter=p.encounter;
        s.sequence=get(8);s.spawner=get(8);s.occurrence=static_cast<std::uint16_t>(get(2));s.look=get(8);s.age=static_cast<unsigned>(get(4));const auto ordinary=get(1);
        if(ordinary>1)return false;s.poseReady=ordinary==1;for(auto& f:s.pose.position)f=real();for(auto& f:s.pose.rotation)f=real();for(auto& f:s.velocity)f=real();s.capturedUs=static_cast<std::uint32_t>(get(4));
        auto& a=s.attack;a.episode=get(8);
        if(a.episode){a.name=get(8);a.hostId=get(8);a.guestId=get(8);a.generation=static_cast<std::uint32_t>(get(4));
            a.capturedUs=static_cast<std::uint32_t>(get(4));for(auto& f:a.relative.position)f=real();for(auto& f:a.relative.rotation)f=real();}
        if(Bound(p.kind)){
            s.sourceId=get(8);s.targetId=get(8);s.sourceGeneration=static_cast<unsigned>(get(4));s.sourceSkeleton=static_cast<unsigned>(get(4));
            if(!s.sourceId||!s.targetId||!s.sourceGeneration||!s.poseReady)return false;
        }
        if(p.kind==Kind::HumanMotion){
            const auto stance=get(1);
            if(stance>static_cast<unsigned>(HumanStance::Cover))return false;
            s.humanStance=static_cast<HumanStance>(stance);
        }
        if(p.kind==Kind::MatcherMotion){
            if(a.episode||!s.sourceSkeleton)return false;
            auto& m=p.matcher;
            for(auto& v:m.desired)v=real();
            for(auto& v:m.facing)v=real();
            m.scale=real();m.set=get(8);m.posture=get(8);m.captured=static_cast<std::uint32_t>(get(4));
            const auto face=get(1);m.faceValid=face==1;
            const auto gait=get(1);m.gait=static_cast<standalone::infected_matcher::Gait>(gait);
            if(m.gait==standalone::infected_matcher::Gait::Selected){
                m.selectedClip=get(8);m.selectedPhase=real();
                if(!m.selectedClip||!std::isfinite(m.selectedPhase)||m.selectedPhase<0.f||m.selectedPhase>65534.f)return false;
            }
            if(!gait||gait>static_cast<unsigned>(standalone::infected_matcher::Gait::Selected)||face>1||!standalone::infected_matcher::Valid(m)||
               !standalone::infected_matcher::Within(s.capturedUs,m.captured,standalone::infected_matcher::CaptureAgeUs))return false;
        }
        if(!Valid(s))return false;
    }else if(p.kind==Kind::Hit){
        // Only P1 runs the enemies, so only P1 reports their hits.
        if(!p.host)return false;auto& h=p.hit;h.serial=get(8);h.spawner=get(8);h.occurrence=static_cast<std::uint16_t>(get(2));h.amount=real();h.age=static_cast<unsigned>(get(4));const auto cause=get(1);if(cause>2)return false;h.grab=cause==1;h.ranged=cause==2;
        auto& a=h.attack;a.hostId=get(8);a.guestId=get(8);a.episode=get(8);a.move=get(8);
        a.capturedUs=static_cast<std::uint32_t>(get(4));a.cause=static_cast<HitCause>(get(1));
        if(!Valid(h))return false;
    }else if((p.kind==Kind::RootInterest||p.kind==Kind::HumanRootInterest||MatcherRequest(p.kind))){if(p.host)return false;}
    else if(p.kind!=Kind::Offer)return false;
    for(;at<bytes.size();++at)if(bytes[at])return false;out=p;return true;
}
class Signer {
    encounter_join::Digest key_{};
public:
    explicit Signer(const encounter_join::Digest& pairing){static constexpr char domain[]="NoReturnEnemyGroupMotion-v7";
        key_=encounter_join::Hmac(pairing,std::span(reinterpret_cast<const std::uint8_t*>(domain),sizeof(domain)-1));}
    ~Signer(){SecureZeroMemory(key_.data(),key_.size());}
    Signer(const Signer&)=delete;Signer& operator=(const Signer&)=delete;
    Wire Sign(const Packet& packet)const{
        const auto payload=Encode(packet);Packet checked;if(!Decode(payload,checked))throw std::runtime_error("Invalid enemy trial packet");
        const auto mac=encounter_join::Hmac(key_,payload);Wire wire{};std::copy(payload.begin(),payload.end(),wire.begin());std::copy(mac.begin(),mac.end(),wire.begin()+PayloadBytes);return wire;
    }
    // dev10: the MAC of an enemy pose datagram ("NEP1" header and chunk), with the same pairing key as NEC3.
    encounter_join::Digest Mac(std::span<const std::uint8_t> data)const{return encounter_join::Hmac(key_,data);}
    bool Read(std::span<const std::uint8_t> wire,Packet& out,bool* authenticated=nullptr)const{
        if(authenticated)*authenticated=false;
        if(wire.size()!=WireBytes)return false;const auto mac=encounter_join::Hmac(key_,wire.first(PayloadBytes));unsigned diff=0;
        for(unsigned i=0;i<32;++i)diff|=wire[PayloadBytes+i]^mac[i];if(authenticated)*authenticated=!diff;
        return !diff&&Decode(wire.first(PayloadBytes),out);
    }
};
#include "group_channel.hpp"
}
