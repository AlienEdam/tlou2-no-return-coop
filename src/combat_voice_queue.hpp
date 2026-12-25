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
// The signed sender may be different from the speaker (victim pain).
// The session owning this history fixes both boots and the encounter.
struct Occurrence {
    Body owner{};
    Id serial{};
    bool operator==(const Occurrence&)const=default;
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
        Occurrence packet{};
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
    // One hit's packet and stock's own copy of a player's hurt voice can be
    // further apart than an attack voice. Each hit has its own packet, and a match
    // is used once, so a second hit inside the window keeps its voice.
    static constexpr Id HurtWindow=390;
    Result Begin(Key key,Id now,Id& ticket,Occurrence packet={},Id received=0,bool room=true,Id window=160){
        const bool relay=packet.serial!=0;
        Row* oldest{};
        for(auto& row:rows_){
            if(!row.id)continue;
            if(relay&&row.packet==packet)return Result::Covered;
            if(row.used||row.relay==relay||row.key!=key)continue;
            // The first presentation waits at least 25 ms and may also wait
            // for the actor. Neither delay ages an on-time arrival. A packet
            // waiting when stock starts remains eligible until its own expiry.
            if(relay){
                const Id observed=row.start?row.start:row.at;
                if(received>observed&&received-observed>window)continue;
            }else if(!Recent(row.at,now,window))continue;
            if(!oldest||row.id<oldest->id)oldest=&row;
        }
        if(oldest){
            if(relay&&oldest->busy&&!oldest->start)return Result::Waiting;
            if(relay)oldest->packet=packet;
            oldest->used=true;
            return Result::Covered;
        }
        if(!room)return Result::Waiting;
        auto& row=Add(key,now,relay,false);
        row.packet=packet;
        ticket=row.id;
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
    template<class Reserve> void Start(Key key,Id now,Id ticket,Reserve reserve){
        // A synchronous start belongs to the call on this thread even if
        // an earlier request for the same line is still awaiting a start.
        Row* oldest{};
        if(ticket){
            auto& call=rows_[(ticket-1)%rows_.size()];
            if(call.id==ticket&&call.key==key)oldest=&call;
        }
        if(!oldest)for(auto& row:rows_){
            if(!row.id||row.start||row.key!=key||!Recent(row.at,now,450))continue;
            if(!oldest||row.id<oldest->id)oldest=&row;
        }
        if(!oldest)oldest=&Add(key,now,false,true);
        oldest->start=now;
        if(!oldest->relay&&!oldest->used){
            oldest->packet=reserve();
            oldest->used=oldest->packet.serial!=0;
        }
    }
};
}
