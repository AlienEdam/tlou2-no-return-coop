#pragma once
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include "run-join/native-encounter-join/join_core.hpp"

namespace standalone::r16_difficulty {
struct Pin {std::uintptr_t rva;std::size_t length;std::uint64_t hash;};
inline constexpr std::uintptr_t ManagerRva=0x1270a80,ActivePreset=0x40c4;
inline constexpr std::uintptr_t EventRva=0x1a4d8c0,EventOwner=0x91daa60,EventName=0x2b55ef8;
inline constexpr std::array<Pin,6> Pins{{
    {0x424240,0xb0,0xcb433a30f0264f57ULL},   // registered set-difficulty
    {ManagerRva,0xe,0xa5a5ddf8cfb071fcULL},
    {0xfe1e79,0x33,0x5a4e2d53e8a0faacULL}, // stock menu selects Very Light and sends the same event
    {EventRva,0x118,0x133b4d8db9be9ddfULL},
    {EventName,0x13,0x8e21a338da7e5cffULL},  // "difficulty-changed", including the terminator
    {0x12144d9,0x53,0x19bfd24f9e3173daULL} // pending-to-active preset and five axes
}};
template<class Matches> bool Verify(Matches matches){
    for(const auto& pin:Pins)if(!matches(pin))return false;
    return true;
}

inline std::atomic<std::uint64_t> changes{},refusals{};
inline std::atomic<std::int32_t> previous{-1},requested{-1},observed{-1};

// Both retail entry points write the active manager's field BEFORE posting the
// native difficulty-changed event. A signed preset of zero is a normal change.
template<class Native> bool Commit(Native& native,std::int32_t wanted){
    requested.store(wanted,std::memory_order_relaxed);
    previous.store(-1,std::memory_order_relaxed);observed.store(-1,std::memory_order_relaxed);
    auto refuse=[](){refusals.fetch_add(1,std::memory_order_relaxed);return false;};
    if(wanted<0||wanted>6)return refuse();
    const auto owner=native.Owner();
    std::int32_t before{};
    if(!owner||!native.ReadPreset(owner,before)||before<0||before>6)return refuse();
    previous.store(before,std::memory_order_relaxed);
    if(before!=wanted){
        if(native.Owner()!=owner)return refuse();
        if(native.ReplacePreset(owner,before,wanted)){
            // Once committed, that write owns its notification even if an
            // asynchronous disconnect arrives before the final readback.
            native.Notify(wanted);
            changes.fetch_add(1,std::memory_order_relaxed);
        }
    }
    std::int32_t actual{};
    if(native.Owner()!=owner||!native.ReadPreset(owner,actual))return refuse();
    observed.store(actual,std::memory_order_relaxed);
    if(actual!=wanted)return refuse();
    return true;
}

struct SeedChoice {std::uint32_t value{};bool forced{};};

// The ordinary rules adapter handles choices, filters, preset and axes. A
// second pass disables all setters so every applicable signed value must
// already match. The terminal callback fences the same admitted attempt.
template<class Memory,class Finish>
SeedChoice ChooseSeed(std::uint32_t original,const encounter_join::HostRules& rules,std::uint32_t mode,
                      Memory& memory,Finish finish){
    encounter_join::RulesOutcome outcome{encounter_join::ApplyReason::Unreadable};
    if(memory.Owner()){
        outcome=encounter_join::ApplyRules(rules,mode,memory);
        if(outcome.Applied()){
            memory.verifyOnly=true;
            const auto verified=encounter_join::ApplyRules(rules,mode,memory);
            if(outcome.missing||!verified.Applied()||verified.missing||!memory.Owner())
                outcome.reason=encounter_join::ApplyReason::Readback;
        }
    }
    const bool sameAttempt=finish(outcome);
    if(!sameAttempt||!outcome.Applied())return {original,false};
    return {rules.seed,true};
}

// The game's physical slots put stealth before resources; the signed-rules
// array uses player, enemies, allies, resources, stealth.
inline constexpr std::array<std::uintptr_t,5> AxisOffsets{0x4810,0x4814,0x4818,0x4820,0x481c};
template<class Native> bool CommitAxes(Native& native,const std::array<std::int32_t,5>& wanted){
    for(const auto value:wanted)if(value<0||value>5)return false;
    const auto owner=native.Owner();
    std::int32_t preset{};std::array<std::int32_t,5> before{},after{};
    if(!owner||!native.ReadPreset(owner,preset)||preset!=6||!native.Axes(before)||native.Owner()!=owner)return false;
    std::size_t i=0;
    for(;i<wanted.size();++i){
        if(native.Owner()!=owner||!native.ReplaceAxis(owner,i,before[i],wanted[i]))break;
    }
    if(i==wanted.size()&&native.Owner()==owner&&native.Axes(after)&&after==wanted)return true;
    while(i&&native.Owner()==owner){
        --i;
        native.ReplaceAxis(owner,i,wanted[i],before[i]);
    }
    return false;
}
}
