#pragma once
#include "audio_identity.hpp"
#include <array>

namespace standalone::r15_audio::combat_voice {
using Id=std::uint64_t;
using identity::Body;
struct Key {
    Body owner{};
    std::uintptr_t component{};
    Id cue{};
    bool operator==(const Key&)const=default;
};
enum class Result { Waiting, Covered, Entered, Rejected, Accepted, Uncertain };

// Field 0 requests stock's optional output. Its completion precedes the
// capacity check. Never infer a rejection from an ordinary -1 call, a
// changed/unreadable depth, or an interrupted call.
inline Result Outcome(bool output,bool returned,int before,int after){
    if(returned)return Result::Accepted;
    if(output&&before>=0&&before<96&&after==before)return Result::Rejected;
    return Result::Uncertain;
}

// Protected by the audio session lock. Each stock request and its subsequent
// start represent one occurrence. Keep consumed records to absorb late starts
// without turning them into a credit for a different hit.
class History {
    struct Row {
        Key key{};
        Id id{},at{},start{};
        bool relay{},used{},busy{};
        Id waitingThrough{};
    };
    std::array<Row,256> rows_{};
    Id sequence_{};
    static bool Recent(Id at,Id now,Id age){return at&&now>=at&&now-at<=age;}
    Row& Add(Key key,Id now,bool relay,bool started){
        auto& row=rows_[sequence_%rows_.size()];
        row={key,++sequence_,now,started?now:0,relay,false,!started};
        return row;
    }
public:
    void Clear(){rows_={};}
    // Only the opposite path may take a match. Never merge two signed hits.
    Result Begin(Key key,Id now,bool relay,Id& ticket,bool room=true,Id token=0){
        Row* oldest{};
        for(auto& row:rows_){
            if(!row.id||row.used||row.relay==relay||row.key!=key)continue;
            // An actor can go missing after the start. A packet already in
            // the inbox at that instant keeps its chance until packet expiry.
            // Later packets still get only the short correlation window.
            const auto observed=!row.relay&&row.start?row.start:row.at;
            const bool waiting=relay&&token&&token<=row.waitingThrough;
            if(!Recent(observed,now,waiting?450:160))continue;
            if(!oldest||row.id<oldest->id)oldest=&row;
        }
        if(oldest){
            if(relay&&oldest->busy&&!oldest->start)return Result::Waiting;
            oldest->used=true;
            return Result::Covered;
        }
        if(!room)return Result::Waiting;
        ticket=Add(key,now,relay,false).id;
        return Result::Entered;
    }
    Result Finish(Id ticket,Result result){
        if(!ticket)return result;
        auto& row=rows_[(ticket-1)%rows_.size()];
        if(row.id!=ticket)return Result::Uncertain;
        row.busy=false;
        if(result==Result::Rejected){
            if(row.start||row.used)return Result::Uncertain;
            row={};
        }
        return result;
    }
    void Start(Key key,Id now,Id waitingThrough){
        Row* oldest{};
        for(auto& row:rows_){
            if(!row.id||row.start||row.key!=key||!Recent(row.at,now,450))continue;
            if(!oldest||row.id<oldest->id)oldest=&row;
        }
        if(!oldest)oldest=&Add(key,now,false,true);
        oldest->start=now;
        if(!oldest->relay)oldest->waitingThrough=waitingThrough;
    }
};
}
