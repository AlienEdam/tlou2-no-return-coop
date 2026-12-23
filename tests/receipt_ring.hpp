// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "receipt_overlap.hpp"

namespace hit_receipt_tests {
namespace ring {
enum Delivery {Failed,LostOk,Unreported,Once,Twice};
struct Plan {
    unsigned gap;
    Mode mode;
    Delivery first,second,third;
    bool repeatRequest,latePair;
};
struct Record {
    unsigned serial{},kind{},cached{},duplicates{},checks{},retries{},issued{};
    Counts sends{};
    void Send(Delivery path){
        if(path==Failed)++sends.failed;
        else if(path==Unreported)++sends.unknown;
        else ++sends.ok;
    }
};
// This model uses serial distances and the scheduled deliveries only. No
// channel slots, resolver calls or observed packets determine an expectation.
struct Ledger {
    std::vector<Record> rows;
    unsigned lost{},gates{};
    Record* Add(Record entry){
        if(rows.size()==4096){++lost;return nullptr;}
        rows.push_back(entry);
        return &rows.back();
    }
    Ledger(){rows.reserve(4096);}
    void Check(std::string_view json)const{
        const auto end=json.find("],\"gates\":[");
        Require(end!=json.npos&&Number(json,"\"lost\":")==lost&&
                Number(json,"\"gateLost\":")==(gates>2048?gates-2048:0),"recorder overflow");
        auto records=json.substr(0,end);
        for(const auto& r:rows){
            const auto offset=records.find("{\"hostBoot\":");
            Require(offset!=records.npos,"missing row");
            records.remove_prefix(offset);
            // A receipt may contain nested retry objects.
            const auto row=records.substr(0,records.find(",{\"hostBoot\":"));
            Require(Number(row,"\"serial\":")==r.serial&&Number(row,"\"replyKind\":")==r.kind&&
                    Number(row,"\"cached\":")==r.cached&&Number(row,"\"duplicates\":")==r.duplicates&&
                    Number(row,"\"checks\":")==r.checks&&Number(row,"\"retries\":")==r.retries&&
                    Number(row,"\"issued\":")==r.issued&&!Number(row,"\"busy\":")&&
                    Number(row,"\"attempts\":")==r.sends.Total()&&Completions(row)==r.sends,"receipt ledger mismatch");
            records.remove_prefix(row.size());
        }
        Require(records.empty(),"unexpected receipt");
        auto rejected=json.substr(end);
        for(unsigned i=0;i<(std::min)(gates,2048u);++i){
            const auto pos=rejected.find("\"reason\":\"no pending request\"");
            Require(pos!=rejected.npos,"missing duplicate reply");
            rejected.remove_prefix(pos+1);
        }
        Require(rejected.find("\"reason\":")==rejected.npos,"unexpected rejection");
    }
};
struct ExpectedRun {
    unsigned requests{},ack{},refused{},checks{},writes{},credits{};
    bool operator==(const ExpectedRun&)const=default;
};
inline ExpectedRun Predict(const Plan& p,Ledger& guest,Ledger& host){
    const bool denied=p.mode==Reject;
    const unsigned wait=p.mode==ReadLater;
    const unsigned kind=denied?3u:2u;
    const bool evicted=p.gap>=256;
    const unsigned attempts=p.second>=Once?2u:3u;
    const unsigned copies=p.repeatRequest?1u:0u;
    const unsigned fast=(p.second==Twice?2u:p.second==Once?1u:p.third==Twice?2u:p.third==Once?1u:0u);
    const unsigned delayed=p.latePair&&p.first!=Failed?2u:0u;
    const unsigned accepted=(fast+delayed)>0;
    const unsigned refused=fast?(evicted||denied):(delayed&&denied);
    guest.gates+=fast+delayed-accepted;
    if(auto row=guest.Add({1}))row->sends.ok=attempts;
    auto original=host.Add({1,kind,0,copies,1+wait,wait,!denied});
    if(original)original->Send(p.first);
    if(auto advance=host.Add({1+p.gap,2,0,0,1}))advance->Send(Once);
    for(unsigned i=1;i<attempts;++i){
        if(evicted){
            if(auto refusal=host.Add({1,3,0,copies}))refusal->Send(i==1?p.second:p.third);
        }else if(original){
            ++original->cached;original->duplicates+=1+copies;original->Send(i==1?p.second:p.third);
        }else ++host.lost; // Cache hit without a retained row.
    }
    return {attempts,accepted,refused,1+wait,!denied,p.mode==Kill};
}
inline constexpr h::Scope room{311,312,5,1};
// Produce ordinary high-numbered requests once. Missing intermediate
// packets simulate a gap without teaching the oracle the wire format.
inline std::vector<Packet> Advances(){
    auto pair=std::make_unique<Pair>(false);
    auto& g=pair->guest;auto& s=pair->host;
    Connect(g,room,false,1000);Connect(s,room,true,1000);
    std::vector<Packet> packets;
    for(unsigned serial=1;serial<=513;++serial){
        Require(g.Queue(room,target,4,1000),"advance queue");
        g.Flush(1000,[&](h::Bytes b){packets.emplace_back(b.begin(),b.end());s.Receive(b,1000);return true;});
        s.Drain(1000,[&](const h::Event& e,auto&){Require(e.serial==serial,"advance serial");return h::Result::Applied;});
        s.Flush(1000,[&](h::Bytes b){g.Receive(b,1000);return true;});
    }
    Require(packets.size()==513&&g.acknowledged==513,"advance setup");
    return packets;
}
inline ExpectedRun Execute(const Plan& p,const Packet& advance,Pair& pair){
    auto& g=pair.guest;auto& s=pair.host;
    const auto ack=g.acknowledged.load(),refused=g.refused.load();
    g.Pair({});s.Pair({});
    Connect(g,room,false,1000);Connect(s,room,true,1000);
    Require(g.QueueMeasuredImpact(room,target,30,Shot(),{90,60},1000)==1,"first shot");
    World game{p.mode};h::HostResolver resolver;
    Packet original;
    unsigned sends{},replies{};
    for(unsigned i=0;i<3;++i){
        const auto now=1000+85*i;
        g.Flush(now,[&](h::Bytes b){
            ++sends;s.Receive(b,now);
            if(p.repeatRequest)s.Receive(b,now);
            return true;
        });
        const auto apply=[&](const h::Event& hit,h::Progress& state){
            Require(hit.serial==1,"wrong hit serviced");
            ++game.checks;return resolver.Step(hit,state,game);
        };
        s.Drain(now,apply);
        if(!i){game.tick=2;s.Drain(now+45,apply);}
        const auto route=i==0?p.first:i==1?p.second:p.third;
        const auto send=[&](h::Bytes b){
            ++replies;
            if(!i)original.assign(b.begin(),b.end());
            if(route>=Once)g.Receive(b,now);
            if(route==Twice)g.Receive(b,now);
        };
        const auto flushAt=i?now:now+45;
        if(route==Unreported)s.Flush(flushAt,send);
        else s.Flush(flushAt,[&](h::Bytes b){send(b);return route!=Failed;});
        if(!i){
            s.Receive(advance,1050);
            s.Drain(1050,[&](const h::Event& hit,auto&){
                Require(hit.serial==1+p.gap,"receipt window did not advance");return h::Result::Applied;
            });
            s.Flush(1050,[](h::Bytes){return true;});
        }
    }
    if(p.latePair&&p.first!=Failed){g.Receive(original,1180);g.Receive(original,1180);}
    Require(replies==sends,"missing or repeated reply attempt");
    Connect(g,room,false,4000);
    g.Flush(4000,[](h::Bytes){throw std::runtime_error("expired retry");});
    return {sends,unsigned(g.acknowledged-ack),unsigned(g.refused-refused),game.checks,game.writes,game.credits};
}
} // namespace ring
inline void RingSweep(){
    using namespace ring;
    const auto advance=Advances();
    auto on=std::make_unique<Pair>(),off=std::make_unique<Pair>(false);
    // Keep one process running past capacity. Shorter batches verify every
    // scheduled row, including those the full process can only count as lost.
    auto batch=std::make_unique<Pair>();
    Ledger guest,host,batchGuest,batchHost;
    unsigned cases{},writes{},credits{},requests{},ack{},refused{};
    for(unsigned c=0;c<5;++c)for(unsigned b=0;b<5;++b)for(unsigned a=0;a<3;++a)
    for(bool repeat:{false,true})for(bool late:{false,true})
    for(Mode mode:{Success,Reject,Kill,ReadLater})for(unsigned gap:{1u,254u,255u,256u,257u,512u}){
        const Plan p{gap,mode,Delivery(a),Delivery(b),Delivery(c),repeat,late};
        const auto expected=Predict(p,guest,host);
        Require(Predict(p,batchGuest,batchHost)==expected,"trace capacity changed the prediction");
        for(auto pair:{off.get(),on.get(),batch.get()})
            if(Execute(p,advance[gap],*pair)!=expected)throw std::runtime_error("ring schedule mismatch at "+std::to_string(cases));
        ++cases;writes+=expected.writes;credits+=expected.credits;requests+=expected.requests;
        ack+=expected.ack;refused+=expected.refused;
        if(cases%600==0){
            Require(!batchGuest.lost&&!batchHost.lost&&batchGuest.gates<=2048,"short batch overflow");
            batchGuest.Check(batch->guest.ReceiptJson());batchHost.Check(batch->host.ReceiptJson());
            batch=std::make_unique<Pair>();batchGuest=Ledger{};batchHost=Ledger{};
        }
    }
    Require(batchGuest.rows.empty(),"unchecked schedule tail");
    guest.Check(on->guest.ReceiptJson());host.Check(on->host.ReceiptJson());
    Require(guest.lost&&host.lost&&guest.gates>2048,"overflow not reached");
    std::cout<<"PASS receipt ring model cases="<<cases<<" per configuration requests="<<requests
             <<" debits="<<writes<<" credits="<<credits<<" acknowledged="<<ack<<" refused="<<refused
             <<" guestLost="<<guest.lost<<" hostLost="<<host.lost<<" gateLost="<<guest.gates-2048<<'\n';
}
}
