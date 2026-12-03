#pragma once
#include "src/native-join-run/lobby_difficulty.hpp"

inline void R16LobbyDifficultyUnits() {
    namespace ld=native_join::lobby_difficulty;
    encounter_join::HostRules rules{};
    rules.seed=783;rules.mode=0;rules.runTemplate=0x7531;
    rules.axes={2,4,1,3,5};
    auto boardFor=[&]{
        std::array<std::uint32_t,5> axes{};
        std::copy(rules.axes.begin(),rules.axes.end(),axes.begin());
        return world_import::Effective(rules.mode,rules.seed,rules.runTemplate,static_cast<std::uint32_t>(rules.preset),axes);
    };
    constexpr std::uintptr_t manager=0x10000;
    std::array<std::int32_t,0x4838/4> memory{};
    auto slot=[&](std::uintptr_t offset)->std::int32_t& {return memory.at(offset/4);};
    auto read=[&](std::uintptr_t address,std::int32_t& value){value=slot(address-manager);return true;};
    std::uintptr_t failAt{};
    auto write=[&](std::uintptr_t address,std::int32_t value){
        if(address==failAt){failAt=0;return false;}
        slot(address-manager)=value;return true;
    };
    auto get=[&]{ld::Values fields{};for(std::size_t i=0;i<ld::Offsets.size();++i)fields[i]=slot(ld::Offsets[i]);return fields;};
    auto set=[&](const ld::Values& fields){for(std::size_t i=0;i<ld::Offsets.size();++i)slot(ld::Offsets[i])=fields[i];};

    // Retail page 8 derives the pending preset from the physical five axes.
    auto prepareSummary=[&]{
        auto preset=slot(0x4824);
        for(auto offset:{0x4828,0x482c,0x4830,0x4834})if(slot(offset)!=slot(0x4824))preset=6;
        slot(0x40c8)=preset;
    };
    const ld::Values moderate{2,2,2,2,2,2};set(moderate);
    ld::Pending pending;ld::Values wanted{};
    auto board=boardFor();
    Check(!ld::FromHost(0,nullptr,&board,wanted)&&!ld::FromHost(0,&rules,nullptr,wanted)&&
          get()==moderate&&!pending.manager,"an unauthenticated character selector keeps the guest's menu settings");
    Check(ld::FromHost(0,&rules,&board,wanted)&&wanted==ld::Values{}&&pending.Install(manager,wanted,read,write),
          "P1 Very Light (0) replaces P2 Moderate (2) before the stock character commit");
    prepareSummary();
    Check(pending.Install(manager,wanted,read,write)&&get()==ld::Values{}&&
          static_cast<std::uint32_t>(slot(0x40c8))==board.difficulty,"the stock summary commits signed Very Light including zero axes");
    Check(pending.Restore(manager,read,write)&&get()==moderate&&!pending.manager,"cancelling restores all six owned menu fields");

    for(std::int32_t preset=0;preset<=5;++preset){
        rules.preset=preset;board=boardFor();
        Check(ld::FromHost(0,&rules,&board,wanted)&&std::all_of(wanted.begin(),wanted.end(),[&](auto v){return v==preset;}),
              "ordinary preset ignores the host's dormant custom axes");
    }
    rules.mode=1;rules.preset=6;rules.axes={0,1,2,3,4};board=boardFor();
    Check(ld::FromHost(1,&rules,&board,wanted)&&pending.Install(manager,wanted,read,write)&&
          slot(0x40c8)==6&&slot(0x4824)==0&&slot(0x4828)==1&&slot(0x482c)==2&&slot(0x4834)==3&&slot(0x4830)==4,
          "custom host axes put resources and stealth in the physical retail slots");
    prepareSummary();Check(slot(0x40c8)==6,"mixed custom axes retain the stock Custom preset");
    slot(0x4830)=5;
    Check(pending.Restore(manager,read,write)&&slot(0x4830)==5&&slot(0x4834)==2&&slot(0x40c8)==2,
          "cancelling preserves a field changed independently and restores other values installed by the join");
    set(moderate);

    rules.axes.fill(1);board=boardFor();
    Check(ld::FromHost(1,&rules,&board,wanted)&&pending.Install(manager,wanted,read,write),"uniform signed Custom arrives at the selector");
    prepareSummary();
    Check(slot(0x40c8)==1&&pending.Install(manager,wanted,read,write)&&slot(0x40c8)==6,
          "summary OK reapplies Custom after retail collapses five equal axes to their ordinary preset");
    Check(pending.Restore(manager,read,write)&&get()==moderate,"both callbacks share the real pre-join cancellation snapshot");

    failAt=manager+0x4828;
    Check(!pending.Install(manager,wanted,read,write)&&get()==moderate&&!pending.manager,
          "a partial native menu write restores verified earlier writes");
    auto ignoredWrite=[&](std::uintptr_t address,std::int32_t value){return address==manager+0x482c||write(address,value);};
    Check(!pending.Install(manager,wanted,read,ignoredWrite)&&get()==moderate,
          "a setter success without native readback cannot start the run");
    auto invalid=board;invalid.seed++;
    Check(!ld::FromHost(1,&rules,&invalid,wanted),"wrong host seed cannot authorize guest menu settings");
    invalid=board;invalid.runTemplate++;
    Check(!ld::FromHost(1,&rules,&invalid,wanted)&&!ld::FromHost(0,&rules,&board,wanted),"wrong template or mode cannot authorize a menu commit");
    invalid=board;invalid.axes[3]=3;
    Check(!ld::FromHost(1,&rules,&invalid,wanted),"an authenticated board disagrees with its rules on a custom axis");
}
