// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// Force-include this file (/FItests/limb_read_probe.hpp /DNR_LIMB_READ_TEST)
// in the offline test build, including its linked C++ units. Never in the ASI.
// Compare ordered identity and byte helper calls on this thread. Direct loads,
// assembly (including the finder stack operands), native callees and other
// threads are outside the counter. Check actual hook registration in offline_pe.
// Addresses can change between two fixture allocations. Width and reader
// must match at every position, including failed reads and handle walks.
#include <array>
#include <cstdint>
#include <cstdio>
#include <stdexcept>
#include "../src/combat_notes.hpp"
#include "../src/combat_observation.hpp"
#include "../src/continuous_fire_trace.hpp"

namespace standalone::partner_backpack::orientation {extern std::atomic<bool> enabled;}
namespace standalone::continuity {extern std::atomic<bool> enabled;}
namespace standalone::camera_history {extern bool enabled;}
namespace limb_read_tests {
inline bool together{};
struct CombatMode {
    bool camera=standalone::camera_history::enabled;
    bool fire=standalone::continuous_fire::enabled.load();
    bool saved=standalone::interactions::enabled,pack=standalone::obs::enabled.load();
    std::atomic<bool>& bag=standalone::partner_backpack::orientation::enabled;
    std::atomic<bool>& human=standalone::continuity::enabled;
    bool wasBag=bag.load(),wasHuman=human.load(),wasHistory=standalone::combat_history::archive.load();
    explicit CombatMode(bool on){
        if(together){
            standalone::camera_history::enabled=on;
            standalone::continuous_fire::enabled=on;
        }
        if(together){standalone::interactions::enabled=on;standalone::obs::enabled=on;bag=on;human=on;standalone::combat_history::archive=on;}
    }
    ~CombatMode(){
        standalone::camera_history::enabled=camera;
        standalone::continuous_fire::enabled=fire;
        standalone::interactions::enabled=saved;standalone::obs::enabled=pack;
        bag=wasBag;human=wasHuman;standalone::combat_history::archive=wasHistory;
    }
};
enum class Site {
    Commands,Roster,Transport,Selector,Dispatch,Journal,Delivery,Visual,HostIssue,
    GuestDebit,Producer,Builder,Replay,Display,Socket,Script,Gunshot,Count
};
inline constexpr std::array names{
    "commands.cpp","enemies.hpp","enemy_transport.hpp","enemy_wound_native.hpp",
    "guest_combat.hpp","gunshot_trace.hpp","hit_visual_channel.hpp","hit_visual_native.hpp",
    "host_hit_native.inl","host_wounds_native.inl","infected_matcher_native.inl",
    "anim_census.hpp","anim_replay.hpp","rendered_stage_native.hpp","session.inl","standalone.cpp",
    "weapon_melee_native.inl"};
static_assert(names.size()==unsigned(Site::Count));
#ifdef NR_LIMB_READ_TEST
enum class Reader {Identity,Bytes,Argument};
struct Tape {
    std::array<unsigned,4096> events;
    unsigned count{};
    void Append(Reader reader,std::size_t width){
        if(count<events.size())events[count]=unsigned(width)*3+unsigned(reader);
        ++count;
    }
};
inline thread_local Tape* current{};
inline void Attempt(Reader reader,std::size_t width){if(current)current->Append(reader,width);}
#define NR_TEST_ARGUMENT_READ(address,width) ::limb_read_tests::Attempt(::limb_read_tests::Reader::Argument,width)
#define NR_TEST_NATIVE_READ(reader,address,width) ::limb_read_tests::Attempt(::limb_read_tests::Reader::reader,width)
struct Coverage {unsigned windows{},reads{};};
inline std::array<Coverage,names.size()> coverage{};
struct Pair {
    Tape off,on;
    void Begin(bool record){
        if(current)throw std::runtime_error("overlapping read measurements");
        current=record?&on:&off;current->count=0;
    }
    void End(Site site){
        auto* tape=current;current=nullptr;
        if(!tape||tape->count>tape->events.size())throw std::runtime_error("invalid native read window");
        if(tape==&off)return;
        unsigned matched{};
        while(matched<off.count&&matched<on.count&&off.events[matched]==on.events[matched])++matched;
        if(matched!=on.count||matched!=off.count){
            std::printf("%s read mismatch at %u, off %u on %u\n",names[unsigned(site)],matched,off.count,on.count);
            throw std::runtime_error("recorder changed native reads during a decision");
        }
        auto& total=coverage[unsigned(site)];
        ++total.windows;total.reads+=matched;
    }
    ~Pair(){if(current==&off||current==&on)current=nullptr;}
};
inline void Report(){
    std::puts("Counter scope: identity, byte and melee argument helper attempts by width, current thread only. Excludes addresses, direct and assembly loads and native callees.");
    for(unsigned i=0;i<coverage.size();++i){
        const auto s=coverage[i];
        if(!s.windows)throw std::runtime_error(names[i]);
        std::printf("decision %s windows %u gameplay reads %u extra 0\n",names[i],s.windows,s.reads);
    }
    std::puts("PASS r709 zero additional native reads during decisions on all 17 limb recorder paths");
}
#else
struct Pair {void Begin(bool){}void End(Site){}};
inline void Report(){}
#endif
}
