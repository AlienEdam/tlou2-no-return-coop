#pragma once
#include "../src/search_capture.hpp"
#include <chrono>
#include <fstream>

namespace rescue_status_size_tests {
inline void Run(const char* filename){
    namespace sc=standalone::search_capture;
    namespace rc=standalone::rescue_condition;
    rc::Observation value{};value.factReadQpc=UINT64_MAX;value.move=value.ordinal=value.predicate=value.fiber=UINT64_MAX;
    value.failedPredicate=value.worker=value.rootMatched=value.argsRead=true;value.line=rc::Lines[0];
    value.source.fill('\\');value.source.back()=0;value.predicateArgs.fill(UINT64_MAX);value.failureArgs.fill(UINT64_MAX);
    value.bindRefusal="ticket actor differs";value.rootRefusal="unmatched scripted predicate";value.bindRole="defender";
    for(auto field:{&value.ratingResult,&value.scriptResult,&value.commonHelper,&value.helperArg,&value.branchPc,&value.branchOpcode,
        &value.branchRegister,&value.branchValue,&value.comparisonPc,&value.comparisonOpcode,&value.leftOperand,&value.rightOperand,
        &value.lastRootPc,&value.referenceMode,&value.attackType,&value.requiredAttackType,&value.referenceResult,&value.attackData,
        &value.defenderSymbol,&value.physicalDead})*field=UINT64_MAX;
    for(auto field:{&value.distance,&value.rangeMin,&value.rangeMax,&value.approach,&value.approachLimit,&value.facing,&value.facingLimit})
        *field=std::bit_cast<std::uint32_t>(-std::numeric_limits<float>::max());
    auto& event=value.struggle;event.asked=event.bound=true;event.victim=event.generation=UINT64_MAX;event.queries=1;
    for(auto field:{&event.actor,&event.mask,&event.event,&event.filter,&event.returned,&event.lookup,&event.character,
        &event.physical,&event.actorId,&event.actorGeneration,&event.action,&event.actionGeneration,&event.finalGeneration,
        &event.firstTrack,&event.secondTrack,&event.definition,&event.move,&event.rows,&event.kindRows,&event.scanResult,
        &event.firstRow,&event.firstWindow,&event.firstTimingFlags})*field=UINT64_MAX;
    event.partnerVictim=true;event.usedPartnerVictim=true;event.partner=UINT64_MAX;
    event.timed=event.inWindow=event.eligibleCalls=event.eligibleYes=UINT_MAX;event.clockBits.fill(UINT_MAX);
    for(auto& call:value.calls){call.count=6;call.args.fill(UINT64_MAX);call.readMask=63;call.result=UINT64_MAX;call.reached=true;}
    for(auto& a:value.actors){
        a.actor=a.boundActor=a.typeReads=a.typeTrue=UINT64_MAX;
        for(auto field:{&a.characterMask,&a.characterResult,&a.characterWeapon,&a.weaponMask,&a.weaponResult,&a.weapon,
            &a.weaponProcess,&a.preferMelee,&a.useNpcMelee})*field=UINT64_MAX;
    }
    for(unsigned i=0;i<128;++i){
        auto& row=i<64?sc::completed[i]:sc::searches[i-64];
        row={};row.key={UINT64_MAX,i+1ull};row.active=i>=64;row.press.press=UINT64_MAX;
        row.beforePrepare=row.secondUse=sc::HelperSample{UINT64_MAX,UINT64_MAX,UINT64_MAX,UINT_MAX,true};
        for(unsigned j=0;j<64;++j)*row.Entry(UINT64_MAX-j)={UINT64_MAX-j,UINT64_MAX,UINT_MAX,UINT_MAX,UINT_MAX,UINT_MAX,
            UINT_MAX,UINT_MAX,UINT_MAX,UINT_MAX,UINT_MAX,UINT_MAX};
        row.rated=128;row.ratings.assign(128,value);
    }
    // Measure formatting plus opening, writing, flushing and closing the status file.
    // Vary the density near the byte limit as well as testing the maximum-detail shape.
    std::size_t largest{};double slowest{};using Clock=std::chrono::steady_clock;
    for(unsigned candidates:{8u,7u,6u,5u,4u,3u,2u,1u,0u}){
        for(auto& row:sc::searches)row.ratings.resize(candidates==8?128:candidates);
        const auto begin=Clock::now();const auto json=sc::Json();
        {std::ofstream file(filename,std::ios::binary);file<<json;file.close();if(!file)throw std::runtime_error("status write");}
        const auto ms=std::chrono::duration<double,std::milli>(Clock::now()-begin).count();
        if(json.size()>sc::StatusBytes||json.find("\"ticket\":128")==std::string::npos)throw std::runtime_error("bounded status lost newest ticket");
        if(candidates==8){std::ofstream dense(std::string(filename)+".dense.json",std::ios::binary);dense<<json;}
        largest=(std::max)(largest,json.size());slowest=(std::max)(slowest,ms);
        std::cout<<"rescue status candidates "<<candidates<<" bytes "<<json.size()<<" writeMs "<<ms<<'\n';
    }
    std::cout<<"PASS r362 bounded rescue status cap "<<sc::StatusBytes<<" largestBytes "<<largest<<" slowestWriteMs "<<slowest<<'\n';
}
}
