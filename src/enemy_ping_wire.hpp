#pragma once
#include "enemy_ping_timing.hpp"
#include "lib/enemy/types.hpp"
#include <algorithm>
#include <array>
#include <span>
#include <string_view>

namespace standalone::enemy_ping {
using Id=std::uint64_t;
using Bytes=std::span<const std::uint8_t>;
constexpr unsigned Capacity=128;
// A one-line prototype and a full bank must never advertise the same take set.
inline constexpr Id EnglishBankId=[]{
    constexpr std::string_view names=
#define ELLIE_MARK(direction,event,phrase,name,text) #event ":" name ":" text "\n"
#include "ellie_mark_lines.inc"
#undef ELLIE_MARK
    ;
    Id hash=0xcbf29ce484222325ULL;
    for(char c:names)hash=(hash^static_cast<unsigned char>(c))*0x100000001b3ULL;
    return hash;
}();

// An occurrence is assigned to the same enemy on both machines, starting at zero.
struct Target {
    Id spawner{};
    std::uint16_t occurrence{};
    explicit operator bool()const{return spawner&&occurrence<Capacity;}
    bool operator==(const Target&)const=default;
};
struct Room {
    nr_enemy::Link link{};
    Id generation{};
    std::array<Id,2> bodies{}; // host and guest incarnations from signed presence, never actor handles
    bool directionalMarks{}; // Local knowledge from the peer's signed Hello.
    bool ellieMarks{}; // Both current seats have reported the English bank.
    bool Ready(Id now)const{return generation&&bodies[0]&&bodies[1]&&link.hostBoot!=link.joinBoot&&link.Fresh(now);}
    bool SameEncounter(const Room& b)const{return generation==b.generation&&link.host==b.link.host&&link.Same(b.link);}
    bool Same(const Room& b)const{return SameEncounter(b)&&bodies==b.bodies;}
};
enum class Kind:std::uint8_t { Offer=1, Probe, Confirm };
struct Datagram {
    Kind kind{};
    bool host{};
    Id hostBoot{},guestBoot{};
    std::uint32_t run{},encounter{};
    std::array<Id,2> bodies{};
    Id serial{};
    Target target{};
    Id cue{},challenge{};
    unsigned age{};
};
constexpr unsigned Payload=4+2+8+8+4+4+16+8+8+2+8+8+2, WireSize=Payload+32;
using Buffer=std::array<std::uint8_t,WireSize>;
inline bool Marker(Bytes b){return b.size()>=4&&b[0]=='N'&&b[1]=='E'&&b[2]=='M'&&b[3]=='1';}
inline bool VoiceBankMarker(Bytes b){
    return b.size()>=4&&b[0]=='N'&&b[1]=='E'&&b[2]=='V'&&b[3]=='1';
}
inline Buffer Encode(const Datagram& d){
    Buffer out{'N','E','M','1'};
    size_t p=4;
    auto put=[&](Id v,unsigned n){for(unsigned i=0;i<n;++i)out[p++]=static_cast<std::uint8_t>(v>>(i*8));};
    put(static_cast<unsigned>(d.kind),1);put(d.host,1);
    put(d.hostBoot,8);put(d.guestBoot,8);put(d.run,4);put(d.encounter,4);
    put(d.bodies[0],8);put(d.bodies[1],8);put(d.serial,8);
    put(d.target.spawner,8);put(d.target.occurrence,2);put(d.cue,8);put(d.challenge,8);put(d.age,2);
    return out;
}
inline bool Decode(Bytes b,Datagram& d){
    if(b.size()!=WireSize||!Marker(b)||b[4]<1||b[4]>3||b[5]>1)return false;
    size_t p=4;
    auto get=[&](unsigned n){Id v{};for(unsigned i=0;i<n;++i)v|=Id{b[p++]}<<(i*8);return v;};
    Datagram v;
    v.kind=static_cast<Kind>(get(1));v.host=get(1)!=0;
    v.hostBoot=get(8);v.guestBoot=get(8);v.run=static_cast<std::uint32_t>(get(4));v.encounter=static_cast<std::uint32_t>(get(4));
    v.bodies={get(8),get(8)};v.serial=get(8);
    v.target.spawner=get(8);v.target.occurrence=static_cast<std::uint16_t>(get(2));v.cue=get(8);v.challenge=get(8);
    v.age=static_cast<unsigned>(get(2));
    if(p!=Payload||!v.target||!v.serial||!v.hostBoot||!v.guestBoot||v.hostBoot==v.guestBoot||!v.run||!v.encounter||
       !v.bodies[0]||!v.bodies[1]||v.age>=LifetimeMs||(v.kind==Kind::Offer)!=(v.challenge==0)||
       (v.kind==Kind::Probe&&v.age))return false;
    d=v;return true;
}
inline bool FromPartner(const Datagram& d,const Room& r){
    return d.host!=r.link.host&&d.hostBoot==r.link.hostBoot&&d.guestBoot==r.link.joinBoot&&
        d.run==r.link.run&&d.encounter==r.link.encounter&&d.bodies==r.bodies;
}

enum class Availability { Pending, Live, UnverifiedFaction, Terminal };
struct Resolved {Availability state{};Id id{};std::uint32_t book{};unsigned slot{};};
inline Resolved ResolveView(const nr_enemy::View& v,const nr_enemy::Link& link,Target target){
    if(!target||!v.key||!v.following||v.key.run!=link.run||v.key.encounter!=link.encounter||
       v.key.spawner!=target.spawner||v.key.occurrence!=target.occurrence)return {};
    if(v.killed||v.peerKilled||v.guestDeathReported)return {Availability::Terminal};
    if(v.friendly)return {Availability::UnverifiedFaction};
    if(!v.alive||!v.paired||!v.peerAlive||!v.peerId)return {};
    return {Availability::Live,v.key.id,v.key.book,v.slot};
}
template<class Book> Resolved Resolve(const Book& book,const nr_enemy::Link& link,Target target){
    if(!target)return {};
    return ResolveView(book.TrialView(target.spawner,target.occurrence),link,target);
}
template<class Book> Target FromLocal(const Book& book,const nr_enemy::Link& link,Id localSid,nr_enemy::Key* observed=nullptr,bool* waitForPair=nullptr){
    if(observed)*observed={};if(waitForPair)*waitForPair=false;
    if(!localSid)return {};
    const auto v=book.Local(localSid);
    const Target target{v.key.spawner,v.key.occurrence};
    // The local cast has already hit this exact live, known hostile. The partner may still be pairing it.
    // Presentation on either PC still resolves the complete occurrence and its current generation.
    if(!target||!v.key||v.key.id!=localSid||!v.following||v.key.run!=link.run||v.key.encounter!=link.encounter||
       v.friendly||!v.alive||v.killed||v.guestDeathReported||v.peerKilled||(v.paired&&(!v.peerId||!v.peerAlive)))return {};
    if(observed)*observed=v.key;
    if(waitForPair)*waitForPair=!v.paired;
    return target;
}
}
