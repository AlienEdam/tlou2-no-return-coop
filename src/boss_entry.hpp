// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "boss_setup.hpp"
#include "motion_snapshot.hpp"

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
    bool matched{},pending{};
    const char* reason{"no signed start"};
};
struct Start {
    Key key{};
    Choice choice{};
    Id at{};
};
class Entry {
    struct Observation {
        Start start{};
        Request first{};
        Decision answer{};
    };
    // Only the network worker publishes the signed start. The VM must
    // never confuse an in-progress copy with "no agreement".
    MotionSnapshot<Start> live_;
    MotionSnapshot<Observation> observed_;
    std::atomic_flag recording_{};
    Start current_{};
public:
    template<class Publish>
    void PublishWith(Key key,Id word,Id now,Publish publish){
        const auto choice=Choice::Decode(word);
        key.sub=choice.sub;
        if(!key)key={};
        if(current_.key==key)return;
        current_=key&&now?Start{key,choice,now}:Start{};
        live_.StoreWith(current_,publish);
    }
    void Publish(Key key,Id word,Id now){PublishWith(key,word,now,[]{});}
    bool Read(Start& start)const{
        if(!live_.stamp.load()){start={};return true;}
        return live_.Read(start)!=0;
    }
    static Decision Busy(){
        Decision d{};d.pending=true;d.reason="publishing signed start";return d;
    }
    Decision Resolve(Request r){
        Start start{};
        return Read(start)?Resolve(start,r):Busy();
    }
    Decision Resolve(const Start& o,Request r){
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
        if(o.key&&!recording_.test_and_set()){
            if(observed_.Load().start.key!=o.key)observed_.Store({o,r,result});
            recording_.clear();
        }
        return result;
    }
    Choice Current(Key key)const{
        Start start{};
        return Read(start)&&key&&start.key==key?start.choice:Choice{};
    }
    void Json(std::ostream& out)const{
        auto o=observed_.Load();
        Start live{};
        if(Read(live)&&live.key&&live.key!=o.start.key)o={live};
        const auto& start=o.start;
        const auto& r=o.first;
        out<<",\"bossEntry\":{\"signedAt\":"<<start.at<<",\"expectedSub\":"<<start.key.sub
           <<",\"start\":"<<start.key.start<<",\"attempt\":"<<start.key.attempt<<",\"agreed\":"<<start.choice.agreed
           <<",\"health\":"<<start.choice.health<<",\"count\":"<<start.choice.count<<",\"firstRequest\":";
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
