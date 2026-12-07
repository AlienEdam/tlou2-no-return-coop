#pragma once
#include "melee.hpp"
#include <algorithm>
#include <array>
#include <locale>
#include <vector>
#include <mutex>
#include <sstream>

namespace standalone::swing_search {
using r97_melee::Id;
using r97_melee::Move;

inline bool Tracked(const Move& m){
    return !m.ended&&r97_melee::InfectedSwingStage(m);
}

// One row per attempt at the stock observer search. Missing reads stay unknown.
struct Sample {
    Id tick{},scope{},hostBoot{},guestBoot{},episode{},wire{},move{},submittedMove{},spawner{},hostId{},guestId{};
    unsigned run{},encounter{},occurrence{},phase{},infectedGeneration{},defenderGeneration{};
    bool observerHost{},entered{},usedInputs{};
    Id returnedMove{};
    std::optional<bool> selected{};
    const char* gate{};
    std::optional<nr_enemy::Pose> infected{},defender{},argument{},attackerRow{},defenderRow{};
    std::optional<infected_melee_frame::ContactFrames> inputs{};
};
inline void PoseJson(std::ostream& out,const std::optional<nr_enemy::Pose>& pose){
    if(!pose){out<<"null";return;}
    out<<'[';
    for(float x:pose->position)out<<x<<',';
    for(std::size_t i=0;i<pose->rotation.size();++i){if(i)out<<',';out<<pose->rotation[i];}
    out<<']';
}
class History {
    std::mutex lock_;
    std::array<Sample,128> rows_{};
    Id count_{};
public:
    void Add(const Sample& sample){
        std::lock_guard guard(lock_);
        rows_[count_++%rows_.size()]=sample;
    }
    std::string Json(){
        std::vector<Sample> rows;rows.reserve(rows_.size());Id dropped{};
        {
            std::lock_guard guard(lock_);
            dropped=count_-(std::min)(count_,static_cast<Id>(rows_.size()));
            for(Id i=dropped;i<count_;++i)rows.push_back(rows_[i%rows_.size()]);
        }
        std::ostringstream out;out.imbue(std::locale::classic());out.precision(9);
        out<<"{\"dropped\":"<<dropped<<",\"attempts\":[";
        bool first=true;
        for(const auto& r:rows){
            if(!first)out<<',';
            first=false;
            out<<"{\"tick\":"<<r.tick<<",\"scope\":"<<r.scope<<",\"hostBoot\":"<<r.hostBoot
               <<",\"guestBoot\":"<<r.guestBoot<<",\"run\":"<<r.run<<",\"encounter\":"<<r.encounter
               <<",\"spawner\":"<<r.spawner<<",\"occurrence\":"<<r.occurrence<<",\"hostId\":"<<r.hostId
               <<",\"guestId\":"<<r.guestId<<",\"observerHost\":"<<(r.observerHost?"true":"false")
               <<",\"episode\":"<<r.episode<<",\"wire\":"<<r.wire<<",\"phase\":"<<r.phase<<",\"move\":"<<r.move
               <<",\"submittedMove\":"<<r.submittedMove<<",\"infectedGeneration\":"<<r.infectedGeneration
               <<",\"defenderGeneration\":"<<r.defenderGeneration<<",\"infectedBody\":";PoseJson(out,r.infected);
            out<<",\"displayedDefender\":";PoseJson(out,r.defender);
            out<<",\"signedPrimary\":";if(r.inputs)PoseJson(out,r.inputs->primary);else out<<"null";
            out<<",\"signedSecondary\":";if(r.inputs)PoseJson(out,r.inputs->secondary);else out<<"null";
            out<<",\"scriptLocator\":";PoseJson(out,r.argument);
            out<<",\"preparedAttacker\":";PoseJson(out,r.attackerRow);
            out<<",\"preparedDefender\":";PoseJson(out,r.defenderRow);
            out<<",\"stockSelected\":"<<(r.selected?(*r.selected?"true":"false"):"null")
               <<",\"commitEntered\":"<<(r.entered?"true":"false")<<",\"returnedMove\":"<<r.returnedMove
               <<",\"usedSignedInputs\":"<<(r.usedInputs?"true":"false")<<",\"gate\":\""<<r.gate<<"\"}";
        }
        out<<"]}";return out.str();
    }
};
inline History history;
}
