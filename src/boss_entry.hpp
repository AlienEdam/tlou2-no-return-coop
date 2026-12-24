// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "boss_setup.hpp"

namespace standalone::boss_setup {
// The authenticated Start binds this value to the board digest, photo,
// both boots and start number. The two local attempt numbers need not match.
struct Choice {
    Id sub{};
    unsigned health{1},count{1};
    bool agreed{};
    bool operator==(const Choice&)const=default;
    static constexpr Id Tag=0x424f535301000000ULL;
    constexpr Id Encode()const{
        if(!health||health>8||!count||count>8||(!agreed&&(health!=1||count!=1)))return 0;
        for(unsigned i=0;i<HealthRooms.size();++i)if(sub==HealthRooms[i])
            return Tag|(Id{i+1}<<16)|(Id{agreed}<<8)|(health<<4)|count;
        return 0;
    }
    static constexpr Choice Decode(Id word){
        const auto room=(word>>16)&255;
        if(!room||room>HealthRooms.size())return {};
        Choice value{HealthRooms[room-1],unsigned(word>>4)&15,unsigned(word)&15,(word&256)!=0};
        return value.Encode()==word?value:Choice{};
    }
};
struct Request {
    Key key{};
    Id node{},route{},mode{},tick{};
    bool active{};
};
struct Decision {
    Agreement rules{};
    bool matched{};
    const char* reason{"no signed start"};
};
class Entry {
    struct Observation {
        Key key{};
        Choice choice{};
        Id at{};
        Request first{};
        Decision answer{};
    };
    mutable std::mutex mutex_;
    Observation current_{},last_{};
public:
    // The worker publishes before exposing the sequence to the script. A
    // retry needs a new signed start. A late lease never revises this one.
    void Publish(Key key,Id word,Id now){
        const auto choice=Choice::Decode(word);
        key.sub=choice.sub;
        if(!key)key={};
        std::lock_guard guard(mutex_);
        if(current_.key==key)return;
        if(current_.first.tick)last_=current_;
        current_={};
        if(key&&now)current_={key,choice,now};
    }
    Decision Resolve(Request r){
        std::lock_guard guard(mutex_);
        auto& o=current_;
        Decision result{};
        result.rules.key=r.key;
        if(!o.key)result.reason="no signed start";
        else if(!r.key||r.key!=o.key||r.node!=boss_rooms::Boss||r.route!=r.key.sub)result.reason="room mismatch";
        else if(!r.active||r.tick<o.at||r.mode!=4)result.reason="inactive or wrong mode";
        else{
            result.matched=true;
            result.reason=o.choice.agreed?"signed host settings":"stock without agreement";
            result.rules={r.key,0,o.choice.health,o.choice.count,false,true};
        }
        if(!o.first.tick){o.first=r;o.answer=result;}
        return result;
    }
    Choice Current(Key key)const{
        std::lock_guard guard(mutex_);
        return key&&key==current_.key?current_.choice:Choice{};
    }
    void Json(std::ostream& out)const{
        Observation o;
        {std::lock_guard guard(mutex_);o=current_.first.tick||current_.key?current_:last_;}
        const auto& r=o.first;
        out<<",\"bossEntry\":{\"signedAt\":"<<o.at<<",\"expectedSub\":"<<o.key.sub
           <<",\"start\":"<<o.key.start<<",\"attempt\":"<<o.key.attempt<<",\"agreed\":"<<o.choice.agreed
           <<",\"health\":"<<o.choice.health<<",\"count\":"<<o.choice.count<<",\"firstRequest\":";
        if(!r.tick)out<<"null";
        else out<<"{\"tick\":"<<r.tick<<",\"hostBoot\":"<<r.key.host<<",\"guestBoot\":"<<r.key.guest
                <<",\"start\":"<<r.key.start<<",\"attempt\":"<<r.key.attempt<<",\"node\":"<<r.node
                <<",\"sub\":"<<r.key.sub<<",\"route\":"<<r.route<<",\"mode\":"<<r.mode
                <<",\"roomMatch\":"<<o.answer.matched<<",\"decision\":\""<<o.answer.reason<<"\"}";
        out<<'}';
    }
};
inline Entry entry;
}
