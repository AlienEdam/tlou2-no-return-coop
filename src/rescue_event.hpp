#pragma once
#include <array>
#include <cstdint>
#include <optional>
#include <ostream>

namespace standalone::rescue_event {
using W=std::uint64_t;
using Value=std::optional<W>;

// A worker may use a refreshed result only for this exact signed grab and target.
struct OwnerOffer {
    W scope{},sequence{},kind{};
    std::array<W,5> identity{};
    bool (*current)(const OwnerOffer&){};
    bool Active(W event) const {return current&&sequence&&event==kind&&current(*this);}
};

// One physical victim, one row sample. Counts cover other rows of the same kind.
struct Sample {
    bool asked{},bound{};
    W victim{},generation{},queries{},helperGeneration{};
    bool usedPhysicalVictim{},partnerVictim{},usedPartnerVictim{};
    Value partner;
    Value actor,mask,event,filter,returned,lookup,character,physical,actorId,actorGeneration;
    Value action,actionGeneration,finalGeneration,firstTrack,secondTrack,definition,move;
    Value rows,kindRows,scanResult,firstRow,firstWindow,firstTimingFlags;
    unsigned timed{},inWindow{},eligibleCalls{},eligibleYes{};
    std::array<std::uint32_t,3> clockBits{};
    bool usedOwnerEvent{};
    bool StockQuery() const {
        return bound&&asked&&queries==1&&filter==0&&((mask==1&&event==218)||(mask==2&&event==215));
    }
    bool VictimArgument(W helper) const {
        return actor==victim||(partnerVictim&&helper&&actor==helper&&helper!=victim);
    }
    bool ResolvedHelper(W helper,W converted,W helperBody,W victimBody,Value victimId,Value victimGeneration) const {
        return StockQuery()&&VictimArgument(helper)&&
            helper&&victim&&helper!=victim&&generation&&helperGeneration&&
            converted&&converted==helperBody&&victimBody&&victimBody!=helperBody&&
            actorId==helper&&actorGeneration==helperGeneration&&victimId==victim&&victimGeneration==generation;
    }
    bool MissingPartnerAction(W kind) const {
        return StockQuery()&&partnerVictim&&event==kind&&lookup&&*lookup&&partner&&*partner&&
            character==partner&&physical&&*physical&&physical!=partner&&actorId==victim&&victim&&
            generation&&actorGeneration==generation&&!action&&!scanResult;
    }
    const char* Reason() const {
        if(usedOwnerEvent)return "stock event active on grabbed owner";
        if(!bound)return "struggle program unverified";
        if(queries!=1||!returned)return "event result unavailable or ambiguous";
        if(!lookup)return "native actor lookup unobserved";
        if(!*lookup)return "victim symbol unresolved";
        if(!character)return "character conversion unobserved";
        if(!*character)return "resolved process is not a character";
        if(!physical||!*physical||!actorId||!actorGeneration)return "physical identity unreadable";
        if((partnerVictim?partner:physical)!=character||*actorId!=victim||*actorGeneration!=generation)return "different victim identity";
        if(!action)return "character has no current melee action";
        if(!actionGeneration||!finalGeneration||actionGeneration!=finalGeneration)return "action changed or unreadable during search";
        if(!scanResult)return "event scan interrupted";
        if(*returned)return "stock event active";
        if(firstTrack==0||secondTrack==0)return "action track unavailable";
        if(definition==0)return "current definition unavailable";
        if(!rows||!kindRows)return "event list unmeasured";
        if(!*kindRows)return "event absent from current action";
        if(!timed)return "matching row did not reach time check";
        if(!inWindow)return "outside stock event window";
        if(!eligibleCalls)return "row filtered before eligibility";
        if(!eligibleYes)return "stock eligibility declined";
        return "event result differs after eligibility";
    }
    void Json(std::ostream& out) const {
        const auto field=[&](const char* key,Value val){
            out<<",\""<<key<<"\":";if(val)out<<*val;else out<<"null";
        };
        out<<"{\"reason\":\""<<Reason()<<'"';
        field("expectedVictim",victim);field("expectedGeneration",generation);
        field("actor",actor);field("mask",mask);field("queries",queries);
        field("event",event);field("filter",filter);field("returned",returned);
        if(partnerVictim){field("partnerVictimBody",partner);field("usedPartnerVictim",usedPartnerVictim);field("usedOwnerEvent",usedOwnerEvent);}
        field("lookup",lookup);field("usedPhysicalVictim",usedPhysicalVictim);field("character",character);field("physical",physical);
        field("actorId",actorId);field("actorGeneration",actorGeneration);
        field("action",action);field("actionGeneration",actionGeneration);field("finalGeneration",finalGeneration);
        field("firstTrack",firstTrack);field("secondTrack",secondTrack);field("definition",definition);
        field("move",move);field("rows",rows);field("matchingRows",kindRows);field("scannedResult",scanResult);
        field("matchingRowsTimed",timed);field("inWindow",inWindow);field("eligibilityCalls",eligibleCalls);
        field("eligible",eligibleYes);field("firstRow",firstRow);field("firstWindow",firstWindow);
        field("firstTimingFlags",firstTimingFlags);
        if(timed)out<<",\"stockClockFloatBits\":["<<clockBits[0]<<','<<clockBits[1]<<','<<clockBits[2]<<']';
        out<<'}';
    }
};
}
