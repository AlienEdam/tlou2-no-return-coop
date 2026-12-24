#pragma once
#include <array>
#include <cstdint>
#include <ostream>
#include <span>
#include "../../../nhp_wire.hpp"

namespace encounter_join {
// One writer (network worker). The status worker gets a value copy. Untrusted
// wire labels are only for counting, never dispatch. No addresses or payloads.
struct RunSocketTrace {
    enum Kind { Other,Hello,Start,Reply,Rules,Enemy,Friend,Direct,Preparation,HostProjectile,Count };
    enum Reason { Source,Port,NoPair,Rate,Size,Mac,Form,NeedHello,RoleMismatch,Receiver,
                  Stale,Ignored,Replay,PairReset,ReasonCount };
    struct Row {
        std::uint64_t received{},accepted{},routed{},sent{},sendFailed{},rejected{};
        std::array<std::uint64_t,ReasonCount> reasons{};
        void Reject(Reason why){++rejected;++reasons[why];}
        void Sent(bool ok){++(ok?sent:sendFailed);}
    };
    struct Window {
        std::uint32_t epoch{};
        std::uint64_t learnedPort{},queuedForProof{};
        std::array<Row,Count> rows{};
    };
    Window unpaired{};
    std::array<Window,4> pairs{};
    unsigned next{},active{};
    void Select(std::uint32_t epoch,bool paired){
        if(!paired){active=0;return;}
        if(active&&Current().epoch==epoch)return;
        active=1+next;next=(next+1)%4;
        Current()={};Current().epoch=epoch;
    }
    Window& Current(){return active?pairs[active-1]:unpaired;}
    static Kind Classify(std::span<const std::uint8_t> b){
        if(b.size()<4||b[0]!='N')return Other;
        namespace nhp=standalone::nhp_wire;
        switch(nhp::Classify(b)){
        case nhp::Kind::Preparation:return Preparation;
        case nhp::Kind::HostProjectile:return HostProjectile;
        case nhp::Kind::Punch:case nhp::Kind::Malformed:return Direct;
        default:break;
        }
        if(b[1]=='D'&&(b[2]=='A'||b[2]=='J')&&b[3]=='1')return Direct;
        if(b[1]!='R'||b[3]!='1')return Other;
        if(b[2]=='J'&&b.size()>6&&b[6]>=1&&b[6]<=4)return static_cast<Kind>(b[6]);
        return b[2]=='E'?Enemy:b[2]=='F'?Friend:Other;
    }
    Row& Message(std::span<const std::uint8_t> b){return Current().rows[Classify(b)];}
    void Write(std::ostream& out)const{
        static constexpr const char* names[Count]={"other","hello","start","reply","rules","enemy","friend","direct","huntedPreparation","hostProjectile"};
        static constexpr const char* why[ReasonCount]={"source","port","noPair","rate","size","mac","form",
            "needHello","role","receiver","stale","ignored","replay","pairReset"};
        const auto write=[&](const Window& window){
            out<<"{\"epoch\":"<<window.epoch<<",\"learnedPort\":"<<window.learnedPort
               <<",\"queuedForProof\":"<<window.queuedForProof;
            for(unsigned i=0;i<Count;++i){
                const auto& r=window.rows[i];
                if(i!=Hello&&i!=Rules&&!r.received&&!r.sent&&!r.sendFailed&&!r.rejected)continue;
                out<<",\""<<names[i]<<"\":{\"received\":"<<r.received<<",\"accepted\":"<<r.accepted
                   <<",\"routed\":"<<r.routed<<",\"sent\":"<<r.sent<<",\"sendFailed\":"<<r.sendFailed
                   <<",\"rejected\":"<<r.rejected<<",\"reasons\":{";
                bool comma=false;
                for(unsigned j=0;j<ReasonCount;++j)if(r.reasons[j]){
                    out<<(comma?",\"":"\"")<<why[j]<<"\":"<<r.reasons[j];comma=true;
                }
                out<<"}}";
            }
            out<<'}';
        };
        out<<"{\"unpaired\":";write(unpaired);out<<",\"pairs\":[";
        bool comma=false;
        for(const auto& window:pairs)if(window.epoch){if(comma)out<<',';write(window);comma=true;}
        out<<"]}";
    }
};
}
