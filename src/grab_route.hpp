// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "grab_replay.hpp"
namespace standalone::grab_replay {
// Serialized VM only. Once a victim stage has gone out on the ordinary
// channel, it cannot be selected a second time by a later injury callback.
// Refuse ambiguity (including capacity exhaustion) until scope change.
struct Publications {
    struct Entry {
        Id enemy{};
        victim_roots::Lineage step{};
        std::array<Id,2> clips{};
        bool operator==(const Entry&)const=default;
    };
    Id scope{};
    std::array<Entry,512> rows{};
    unsigned count{};
    bool full{};
    void Sent(Id room,Entry e){
        if(scope!=room){scope=room;count=0;full=false;}
        if(count&&rows[count-1]==e)return;
        if(count==rows.size()){full=true;return;}
        rows[count++]=e;
    }
    bool Available(Id room,const Cast& c)const{
        if(room!=scope)return true;
        if(full)return false;
        for(unsigned i=0;i<count;++i){
            const auto& e=rows[i];
            if(e.enemy!=c.move.ownerEnemy)continue;
            if(e.step.Valid()&&c.lineage.Valid()&&e.step!=c.lineage)continue;
            if(e.clips[0]==c.move.clips[0]||e.clips[1]==c.move.clips[1])return false;
        }
        return true;
    }
};
// Ordinary stages and sequence numbers are increasing within a direction.
// A command spends its stage before entering stock, even on partial failure.
struct Receiver {
    Id scope{},through{},spent{},unclean{};
    void Select(Id room){if(scope!=room)*this={room};}
    void Retire(Id room,Id sequence){Select(room);through=(std::max)(through,sequence);}
    bool Retired(Id room,Id sequence)const{return scope==room&&sequence<=through;}
    bool Claim(Id room,Id stage){
        Select(room);
        if(stage<=spent||stage<=through)return false;
        spent=stage;return true;
    }
    void FailedRelease(Id room){Select(room);unclean=room;}
    bool Clean(Id room)const{return room&&unclean!=room;}
};
inline Publications publications;
inline Receiver receiver;
}
