// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "lib/run-join/encounter-join/join_net.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <cstring>
#include <ostream>
#include <span>

// One player's pause menu must not stop the world the other one is playing in.
// The stock menu opens as always. Only the game's question "is it open?", asked
// before it stops the clocks, is answered with "no" until both have it open.
namespace standalone::shared_pause {
using Id=std::uint64_t;
using Bytes=std::span<const std::uint8_t>;
inline constexpr Id Repeat=100,Fresh=3000;
inline constexpr unsigned Payload=32,Mac=32;
using Wire=std::array<std::uint8_t,Payload+Mac>;
struct Pair {
    Id host{},guest{};bool amHost{};
    explicit operator bool()const{return host&&guest&&host!=guest;}
    bool operator==(const Pair&)const=default;
};
inline bool Marker(Bytes b){return b.size()>=4&&!std::memcmp(b.data(),"NSP1",4);}

class Channel {
    // The network thread writes the first two, the game thread the last.
    std::atomic<Id> heard_{};
    std::atomic<bool> theirs_{},mine_{};
    // Network thread only.
    Pair pair_{};
    Id serial_{},accepted_{},sentAt_{};
    bool sent_{};
public:
    std::atomic<Id> running{},stopped{},received{},refused{};
    void Link(const Pair& pair){
        if(pair==pair_)return;
        pair_=pair;accepted_=0;sentAt_=0;heard_=0;theirs_=false;
    }
    // While nothing is heard from a partner who plays along, pausing stays as in the stock game.
    bool Together(Id now)const{const auto at=heard_.load();return at&&(now<at||now-at<Fresh);}
    // Game thread, once per frame: whether the open menu stops this PC's game.
    bool Stops(bool open,Id now){
        mine_=open;
        if(!open)return false;
        const bool stop=!Together(now)||theirs_.load();
        ++(stop?stopped:running);
        return stop;
    }
    bool Mine()const{return mine_.load();}
    template<class Send> void SendDue(const encounter_join::Signer& signer,Id now,bool playing,Send send){
        if(!pair_||!playing)return;
        const bool open=mine_.load();
        if(sentAt_&&open==sent_&&now-sentAt_<Repeat)return;
        sentAt_=now;sent_=open;
        Wire b{'N','S','P','1',std::uint8_t(pair_.amHost),std::uint8_t(open)};
        unsigned at=8;
        for(Id v:{pair_.host,pair_.guest,++serial_})for(unsigned i=0;i<8;++i)b[at++]=std::uint8_t(v>>(8*i));
        const auto mac=signer.ExtensionMac(Bytes(b).first(Payload));
        std::copy(mac.begin(),mac.end(),b.begin()+Payload);
        send(Bytes(b));
    }
    // Returns whether the packet was one of these.
    bool Receive(const encounter_join::Signer& signer,Bytes b,Id now){
        if(!Marker(b))return false;
        const auto valid=[&]{
            if(b.size()!=sizeof(Wire)||b[4]>1||b[5]>1||b[6]||b[7]||!pair_)return false;
            const auto mac=signer.ExtensionMac(b.first(Payload));
            unsigned diff{};for(unsigned i=0;i<Mac;++i)diff|=mac[i]^b[Payload+i];
            if(diff||(b[4]!=0)==pair_.amHost)return false; // Never one of our own.
            const auto get=[&](unsigned at){Id v{};for(unsigned i=0;i<8;++i)v|=Id(b[at+i])<<(8*i);return v;};
            if(get(8)!=pair_.host||get(16)!=pair_.guest||get(24)<=accepted_)return false;
            accepted_=get(24);return true;
        };
        if(!valid()){++refused;return true;}
        theirs_=b[5]!=0;heard_=now;++received;
        return true;
    }
    void Json(std::ostream& out,bool installed,Id blocked,Id now)const{
        out<<"{\"installed\":"<<installed<<",\"together\":"<<Together(now)<<",\"mine\":"<<mine_.load()<<",\"theirs\":"<<theirs_.load()
           <<",\"runningFrames\":"<<running.load()<<",\"stoppedFrames\":"<<stopped.load()<<",\"blockedFrames\":"<<blocked
           <<",\"received\":"<<received.load()<<",\"refused\":"<<refused.load()<<'}';
    }
};
inline Channel channel;
}
