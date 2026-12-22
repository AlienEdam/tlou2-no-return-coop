#pragma once
#include "enemy_ping_wire.hpp"
#include "grab_replay.hpp"
#include <limits>

namespace standalone::coop_revive {
using Id=std::uint64_t;
using Bytes=std::span<const std::uint8_t>;
using Room=enemy_ping::Room;
constexpr unsigned HoldMs=5000,InitialBleedMs=30000;
inline constexpr std::array<unsigned,3> BleedWindows{InitialBleedMs,20000,10000};
constexpr float StartMetres=2.1213f,KeepMetres=3.f,RestoreHealth=40.f;
// A gesture is opaque and echoed verbatim in the existing authenticated NDR2 packet.
// The physical helper signs its approach heading or prone posture once per attempt.
// Both screens use that same heading for the paired body-relative root motion.
inline constexpr Id AuthoredAttempt=Id{1}<<63,MaxAttemptSequence=(AuthoredAttempt-1)>>16;
inline constexpr Id MakeAttempt(Id sequence,std::uint16_t choice){
    return choice?(AuthoredAttempt|(sequence<<16)|choice):sequence;
}
inline constexpr std::uint16_t AttemptChoice(Id attempt){
    return attempt&AuthoredAttempt?static_cast<std::uint16_t>(attempt):0;
}
constexpr unsigned BleedWindow(unsigned rescues){
    return rescues<BleedWindows.size()?BleedWindows[rescues]:BleedWindows.back();
}
enum class Phase:std::uint8_t { Standing, Down, Restoring, Exhausted };
enum class HelpReply:std::uint8_t { None, Accepted, Cancelled };
enum class Vote:std::uint8_t { None, Offer, Accept, Commit, Receipt };
enum class Cause:std::uint8_t { None, BothDown, HostOut, GuestOut };
struct Verdict {
    Cause cause{};
    std::array<Id,2> episodes{};
    bool operator==(const Verdict&)const=default;
};
struct Packet {
    bool host{},ready{};
    Id hostBoot{},guestBoot{};
    std::uint32_t run{},encounter{};
    std::array<Id,2> bodies{};
    Id binding{},echoBinding{},serial{},echoSerial{};
    Phase phase{};
    Id episode{},rescued{},helpTarget{},gesture{};
    unsigned heldMs{},progressMs{},bleedMs{};
    Vote vote{};
    Verdict verdict{};
    bool offer{};
    HelpReply reply{};
    Id replyGesture{};
    grab_replay::Cue visual{};
};
constexpr size_t MacSize=32,Payload=4+2+16+8+16+32+1+32+6+2+16+2+8,WireSize=Payload+MacSize;
using Buffer=std::array<std::uint8_t,WireSize>;
// NRV1 is the existing victim-pose stream for paired melee.
// An NDR1 peer cannot acknowledge the patient's decision. Neither version
// arms injury interception from a heartbeat it cannot fully understand.
inline constexpr std::array<std::uint8_t,4> Magic{'N','D','R','2'};
inline constexpr std::array<std::uint8_t,4> BiteMagic{'N','D','B','1'};
inline bool BiteMarker(Bytes b){return b.size()>=4&&std::equal(BiteMagic.begin(),BiteMagic.end(),b.begin());}
inline bool Marker(Bytes b){return b.size()>=4&&(std::equal(Magic.begin(),Magic.end(),b.begin())||BiteMarker(b));}
inline bool Valid(const Packet& p){
    if(!p.hostBoot||!p.guestBoot||p.hostBoot==p.guestBoot||!p.run||!p.encounter||!p.bodies[0]||!p.bodies[1]||
       !p.binding||!p.serial||bool(p.echoBinding)!=bool(p.echoSerial)||p.phase>Phase::Exhausted||
       (p.phase!=Phase::Standing&&(!p.episode||p.rescued>=p.episode))||p.rescued>p.episode||
       (p.phase==Phase::Standing&&p.episode!=p.rescued)||bool(p.helpTarget)!=bool(p.gesture)||
       (p.helpTarget&&p.phase!=Phase::Standing)||(!p.helpTarget&&p.heldMs)||p.heldMs>HoldMs||
       p.progressMs>HoldMs||p.bleedMs>InitialBleedMs||(p.phase==Phase::Standing&&(p.bleedMs||p.progressMs))||
       p.vote>Vote::Receipt||p.verdict.cause>Cause::GuestOut||p.reply>HelpReply::Cancelled||
       (p.offer&&(p.phase!=Phase::Down||!p.ready))||
       (p.reply==HelpReply::None)!=(!p.replyGesture)||
       (p.replyGesture&&p.phase!=Phase::Down))return false;
    if(p.vote==Vote::None)return p.verdict==Verdict{};
    if(!p.echoBinding||p.verdict.cause==Cause::None||
       p.host!=(p.vote==Vote::Offer||p.vote==Vote::Commit))return false;
    const auto& e=p.verdict.episodes;
    return (p.verdict.cause==Cause::GuestOut||e[0])&&(p.verdict.cause==Cause::HostOut||e[1]);
}
inline Buffer Encode(const Packet& d){
    Buffer b{};std::copy(Magic.begin(),Magic.end(),b.begin());size_t p=Magic.size();
    auto put=[&](Id v,unsigned n){for(unsigned i=0;i<n;++i)b[p++]=static_cast<std::uint8_t>(v>>(8*i));};
    put(d.host,1);put(d.ready,1);put(d.hostBoot,8);put(d.guestBoot,8);put(d.run,4);put(d.encounter,4);
    for(auto v:d.bodies)put(v,8);
    put(d.binding,8);put(d.echoBinding,8);put(d.serial,8);put(d.echoSerial,8);put(static_cast<unsigned>(d.phase),1);
    put(d.episode,8);put(d.rescued,8);put(d.helpTarget,8);put(d.gesture,8);
    put(d.heldMs,2);put(d.progressMs,2);put(d.bleedMs,2);
    put(static_cast<unsigned>(d.vote),1);put(static_cast<unsigned>(d.verdict.cause),1);
    for(auto v:d.verdict.episodes)put(v,8);
    put(d.offer,1);put(static_cast<unsigned>(d.reply),1);put(d.replyGesture,8);
    return b;
}
inline bool Decode(Bytes b,Packet& result){
    if(b.size()!=WireSize||!std::equal(Magic.begin(),Magic.end(),b.begin())||b[4]>1||b[5]>1)return false;
    size_t p=4;
    auto get=[&](unsigned n){Id v{};for(unsigned i=0;i<n;++i)v|=Id{b[p++]}<<(8*i);return v;};
    Packet d;
    d.host=get(1)!=0;d.ready=get(1)!=0;d.hostBoot=get(8);d.guestBoot=get(8);
    d.run=static_cast<std::uint32_t>(get(4));d.encounter=static_cast<std::uint32_t>(get(4));
    d.bodies={get(8),get(8)};d.binding=get(8);d.echoBinding=get(8);d.serial=get(8);d.echoSerial=get(8);
    d.phase=static_cast<Phase>(get(1));d.episode=get(8);d.rescued=get(8);d.helpTarget=get(8);d.gesture=get(8);
    d.heldMs=static_cast<unsigned>(get(2));d.progressMs=static_cast<unsigned>(get(2));d.bleedMs=static_cast<unsigned>(get(2));
    d.vote=static_cast<Vote>(get(1));d.verdict.cause=static_cast<Cause>(get(1));d.verdict.episodes={get(8),get(8)};
    const auto offer=get(1);if(offer>1)return false;
    d.offer=offer!=0;d.reply=static_cast<HelpReply>(get(1));d.replyGesture=get(8);
    if(p!=Payload||!Valid(d))return false;
    result=d;return true;
}
inline bool FromPartner(const Packet& p,const Room& r){
    return p.host!=r.link.host&&p.hostBoot==r.link.hostBoot&&p.guestBoot==r.link.joinBoot&&
           p.run==r.link.run&&p.encounter==r.link.encounter&&p.bodies==r.bodies;
}
}
