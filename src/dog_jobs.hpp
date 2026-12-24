// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <array>
#include <atomic>
#include <cstdint>

// Shared animation code also builds with the older Method6 roster.
// Only immutable registration data crosses into the animation worker.
namespace standalone::dog {
constexpr std::uint64_t FrameAgeUs=150000;
using Id=std::uint64_t;
constexpr Id Armored=0x539142d677506133ULL, Plain=0x61664ab030180e34ULL;
// A dog placed by a fight script has no spawner recipe. Its roster key is a
// hash with this fixed upper part, the same on both PCs.
constexpr Id NamedTag=0xd06b055ULL<<36,NamedBits=(1ULL<<36)-1;
constexpr bool Named(Id key){return (key&~NamedBits)==NamedTag&&(key&NamedBits);}
constexpr Id NamedKey(Id sub,Id id){
    if(!sub||!id)return 0;
    Id hash=14695981039346656037ULL;
    for(const auto word:{sub,id})for(unsigned i=0;i<8;++i)
        hash=(hash^static_cast<std::uint8_t>(word>>(i*8)))*1099511628211ULL;
    hash=(hash^(hash>>36))&NamedBits;
    return NamedTag|(hash?hash:1);
}
constexpr bool Recipe(Id spawner){return spawner==Armored||spawner==Plain||Named(spawner);}
struct Rig {
    unsigned skeleton{},hierarchy{},joints{};
    explicit operator bool()const{return skeleton&&hierarchy&&joints;}
    bool operator==(const Rig&)const=default;
};
template<class R> Rig Of(const R& r){return {r.skeleton,r.hierarchy,r.joints};}
struct Token {
    unsigned slot{},serial{};
    explicit operator bool()const{return serial!=0;}
    bool operator==(const Token&)const=default;
};
struct Job {Id scope{},handle{},move{};unsigned generation{},owner{};Rig rig{};bool accepted{};};
inline std::array<std::atomic<Job>,128> jobs{};
inline std::atomic<Id> captures{},sent{},received{},stored{},selected{},applied{},fallback{},followed{},refused{},roots{},visible{},rejectedJobs{};
struct Registration {Id binding{};Token token{};Rig rig{};Id scope{},handle{};unsigned generation{};};
inline std::array<std::atomic<Registration>,34> registrations{};
inline Registration ForJob(unsigned slot,Id binding){
    if(!binding||slot>=registrations.size())return {};
    const auto r=registrations[slot].load();
    return r.binding==binding?r:Registration{};
}
using Validate=bool(*)(Token,Id);
using Clock=unsigned(*)(Token,Id,Id);
inline std::atomic<Clock> clock{};
using Place=bool(*)(Token,Id,unsigned,Id,Id);
inline std::atomic<Validate> validate{};
inline std::atomic<Place> place{};
inline bool Live(Token t,Id actor){
    const auto check=validate.load();
    return t&&check&&check(t,actor);
}

inline Token Registered(unsigned slot,Id binding){return ForJob(slot,binding).token;}
inline void ObserveJob(const Registration& e,Rig rig){
    if(!e.token||e.token.slot>=jobs.size()||!rig)return;
    auto firstJob=jobs[e.token.slot].load();
    if(firstJob.scope!=e.scope||firstJob.handle!=e.handle||firstJob.generation!=e.generation||firstJob.rig)return;
    auto measured=firstJob;
    measured.rig=rig;
    jobs[e.token.slot].compare_exchange_strong(firstJob,measured);
}
}
