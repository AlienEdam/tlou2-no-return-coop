#pragma once
#include "src/r16_active_difficulty.hpp"
#include <array>
#include <cstring>

namespace active_difficulty_fixture {
namespace sd=standalone::r16_difficulty;
namespace ej=encounter_join;
struct Native{
    bool current=true,verifyOnly{},declineWrite{},corruptVerification{},loseAfterNotify{};
    std::int32_t active=2,notified=-1;
    unsigned notifications{},writes{},ruleWrites{};
    int rejectAxis=-1;
    std::array<std::int32_t,5> axes{2,2,2,2,2};
    std::array<std::uint8_t,ej::ScalarBytes> scalars{};
    std::array<std::uint8_t,ej::FilterBytes> filters{};
    std::uintptr_t Owner()const{return current?0x10000:0;}
    bool ReadPreset(std::uintptr_t owner,std::int32_t& value)const{
        if(!owner||owner!=Owner())return false;
        value=corruptVerification&&verifyOnly?3:active;return true;
    }
    bool ReplacePreset(std::uintptr_t owner,std::int32_t expected,std::int32_t next){
        if(!current||owner!=Owner()||active!=expected||declineWrite)return false;
        active=next;++writes;return true;
    }
    void Notify(std::int32_t value){
        Check(active==value,"stock event observes the already committed preset");
        notified=value;++notifications;if(loseAfterNotify)current=false;
    }
    bool Preset(std::int32_t& value)const{return ReadPreset(Owner(),value);}
    bool SetPreset(std::int32_t value){return !verifyOnly&&sd::Commit(*this,value);}
    bool Axes(std::array<std::int32_t,5>& values)const{values=axes;return current;}
    bool ReplaceAxis(std::uintptr_t owner,std::size_t i,std::int32_t expected,std::int32_t next){
        if(!current||owner!=Owner()||i>=axes.size()||static_cast<int>(i)==rejectAxis||axes[i]!=expected)return false;
        axes[i]=next;return true;
    }
    bool SetAxes(const std::array<std::int32_t,5>& next){return !verifyOnly&&sd::CommitAxes(*this,next);}
    bool Read(std::uint64_t rva,void* out,std::size_t size)const{
        if(rva==ej::ScalarsRva&&size==scalars.size())std::memcpy(out,scalars.data(),size);
        else if(rva==ej::FiltersRva&&size==filters.size())std::memcpy(out,filters.data(),size);
        else return false;
        return current;
    }
    bool Write(std::uint64_t rva,const void* in,std::size_t size){
        if(verifyOnly||!current)return false;
        if(rva==ej::ScalarsRva&&size==scalars.size())std::memcpy(scalars.data(),in,size);
        else if(rva==ej::FiltersRva&&size==filters.size())std::memcpy(filters.data(),in,size);
        else return false;
        ++ruleWrites;return true;
    }
    bool ChoiceCount(std::uint32_t& count)const{count=0;return current;}
    bool ChoiceRead(std::uint32_t,std::uint64_t&,std::uint32_t&)const{return false;}
    bool ChoiceWrite(std::uint32_t,std::uint32_t)const{return false;}
};
}

static void R16ActiveDifficultyUnits(){
    namespace sd=standalone::r16_difficulty;
    namespace fx=active_difficulty_fixture;
    unsigned pins{};
    Check(sd::Verify([&](const sd::Pin& p){++pins;return p.length!=0;})&&pins==sd::Pins.size()&&
          !sd::Verify([](const sd::Pin& p){return p.rva!=sd::EventRva;}),"the real notification handler must match before activation");
    fx::Native native;
    Check(sd::Commit(native,0)&&native.active==0&&native.notified==0&&native.notifications==1,"Very Light writes zero and sends difficulty-changed with zero");
    Check(sd::Commit(native,0)&&native.notifications==1&&native.writes==1,"a repeated signed preset produces no duplicate event");
    Check(!sd::Commit(native,7)&&native.active==0,"a non-retail difficulty never reaches the settings manager");
    Check(sd::Commit(native,6)&&native.active==6&&native.notified==6,"signed Custom survives uniform pending menu axes");
    const std::array<std::int32_t,5> custom{5,4,3,2,1};
    Check(sd::CommitAxes(native,custom)&&native.axes==custom&&sd::AxisOffsets[3]==0x4820&&sd::AxisOffsets[4]==0x481c,
          "the active custom resource and stealth axes preserve host order");
    native.rejectAxis=3;
    Check(!sd::CommitAxes(native,{0,1,2,3,4})&&native.axes==custom,"a partial custom-axis change restores earlier axes owned by that write");
    fx::Native late;late.loseAfterNotify=true;
    Check(!sd::Commit(late,0)&&late.notifications==1,"a committed field keeps its event and a stale owner cannot certify readback");

    encounter_join::HostRules rules{};rules.seed=731;rules.preset=0;rules.runTemplate=23;
    constexpr std::uint32_t supplied=911;
    unsigned forced{},failures{};
    auto finish=[&](const encounter_join::RulesOutcome& result){if(result.Applied())++forced;else ++failures;return true;};
    fx::Native guest;
    auto seed=sd::ChooseSeed(supplied,rules,0,guest,finish);
    Check(seed.forced&&seed.value==731&&guest.active==0&&forced==1&&guest.notifications==1,"an exact signed Very Light readback authorizes its host seed");
    seed=sd::ChooseSeed(supplied,rules,0,guest,finish);
    Check(seed.forced&&seed.value==731&&forced==2&&guest.notifications==1,"a repeated seed callback is idempotent");
    fx::Native refused;refused.declineWrite=true;
    seed=sd::ChooseSeed(supplied,rules,0,refused,finish);
    Check(!seed.forced&&seed.value==supplied&&forced==2&&failures==1&&refused.active==2,"refused settings preserve the game's original seed");
    fx::Native drift;drift.corruptVerification=true;
    seed=sd::ChooseSeed(supplied,rules,0,drift,finish);
    Check(!seed.forced&&seed.value==supplied&&failures==2&&drift.notifications==1,"final readback is read-only and cannot silently repair drift");
    fx::Native cancelled;cancelled.current=false;
    seed=sd::ChooseSeed(supplied,rules,0,cancelled,[](const encounter_join::RulesOutcome&){return false;});
    Check(!seed.forced&&seed.value==supplied&&!cancelled.writes&&forced==2,"a revoked ticket leaves solo generation and its original seed alone");
    rules.mode=1;rules.choiceCount=1;rules.choices[0]={77,1};
    fx::Native unavailable;
    seed=sd::ChooseSeed(supplied,rules,1,unavailable,finish);
    Check(!seed.forced&&seed.value==supplied&&failures==3&&forced==2,"an unavailable enabled custom choice cannot certify the host seed");
}
