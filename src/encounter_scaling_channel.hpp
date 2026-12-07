#pragma once
#include "encounter_scaling.hpp"
#include "lib/run-join/encounter-join/join_net.hpp"

namespace standalone::encounter_scaling {
struct Pair {
    Id host{},guest{},rules{};
    bool localHost{};
    explicit operator bool()const{return host&&guest&&host!=guest&&rules;}
    bool operator==(const Pair&) const=default;
};
class Channel {
    Pair pair_{};
    Settings chosen_{};
    Id sent_{},seen_{},received_{},lastSend_{};
    bool committed_{};
    static constexpr Id LeaseMs=1800;
    bool Fresh(Id now)const{return received_&&now>=received_&&now-received_<LeaseMs;}
public:
    void Link(Pair p,Settings local){
        if(p==pair_)return;
        // Preserve the replay watermark through a temporary loss of rules or capability.
        pair_=p;received_=lastSend_=0;committed_=false;chosen_=p.localHost?local:Settings{};
    }
    void NewAttempt(){*this=Channel{};}
    Id Expiry(Id now)const{return pair_&&committed_&&Fresh(now)?received_+LeaseMs:0;}
    Settings Current(Id now)const{return Expiry(now)?chosen_:Settings{};}
    static constexpr unsigned Bytes=48;
    static constexpr std::uint32_t Magic=0x314d4345; // ECM1
    template<class Send> void SendDue(const encounter_join::Signer& signer,Id now,Send send){
        if(!pair_||(lastSend_&&now-lastSend_<200)||(!pair_.localHost&&!Fresh(now)))return;
        std::array<std::uint8_t,Bytes+32> wire{};
        unsigned at{};
        auto put=[&](Id n,unsigned count){for(unsigned i=0;i<count;++i)wire[at++]=static_cast<std::uint8_t>(n>>(8*i));};
        put(Magic,4);put(pair_.localHost?(Expiry(now)?3:1):2,4);
        put(pair_.host,8);put(pair_.guest,8);put(pair_.rules,8);put(++sent_,8);put(Pack(chosen_),8);
        auto mac=signer.ExtensionMac(std::span(wire).first(Bytes));
        std::copy(mac.begin(),mac.end(),wire.begin()+Bytes);
        send(wire);lastSend_=now;
    }
    bool Receive(const encounter_join::Signer& signer,std::span<const std::uint8_t> wire,Id now){
        if(wire.size()<4||std::memcmp(wire.data(),"ECM1",4))return false;
        if(!pair_||wire.size()!=Bytes+32)return true;
        unsigned at=4;
        auto get=[&](unsigned count){Id n{};for(unsigned i=0;i<count;++i)n|=Id{wire[at++]}<<(8*i);return n;};
        auto phase=get(4),host=get(8),guest=get(8),rules=get(8),seq=get(8),word=get(8);
        const Settings s=Unpack(word);
        if(host!=pair_.host||guest!=pair_.guest||rules!=pair_.rules||seq<=seen_||word!=Pack(s)||!s.Valid()||
           (pair_.localHost?(phase!=2||s!=chosen_):(phase!=1&&phase!=3)))return true;
        auto mac=signer.ExtensionMac(wire.first(Bytes));
        unsigned difference{};for(unsigned i=0;i<mac.size();++i)difference|=mac[i]^wire[Bytes+i];
        if(difference)return true;
        seen_=seq;received_=now;chosen_=s;committed_=phase!=1;
        return true;
    }
};
}
