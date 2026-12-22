// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "hit_receipts.hpp"
#include <charconv>
#include <thread>

namespace hit_receipt_tests {
struct Pair {
    h::ReceiptTrace outgoing,incoming;
    h::Channel guest{h::Origin::Guest,&outgoing},host{h::Origin::Guest,&incoming};
    explicit Pair(bool on=true){
        outgoing.enabled=incoming.enabled=on;
        guest.Pair({});host.Pair({});
    }
};
inline unsigned Number(std::string_view row,std::string_view key){
    const auto pos=row.rfind(key);
    Require(pos!=row.npos,"missing receipt field");
    unsigned value{};
    const auto parsed=std::from_chars(row.data()+pos+key.size(),row.data()+row.size(),value);
    Require(parsed.ec==std::errc{}&&parsed.ptr!=row.data()+row.size()&&
            (*parsed.ptr==','||*parsed.ptr=='}'),"invalid receipt number");
    return value;
}
struct Counts {
    unsigned ok{},failed{},unknown{};
    unsigned Total()const{return ok+failed+unknown;}
    bool operator==(const Counts&)const=default;
};
inline Counts Completions(std::string_view row){
    Counts c{Number(row,"\"sendOk\":"),Number(row,"\"sendFailed\":"),Number(row,"\"sendUnknown\":")};
    Require(c.Total()<=Number(row,"\"attempts\":"),"more results than attempts");
    return c;
}
inline void Resets(){
    unsigned actions{},credits{},cases{};
    for(const std::string_view reset:{"scope changed","cleared","paired"})
    for(Mode mode:{Kill,NoReadback,Success,Reject,NoBody,ReadLater}){
        auto pair=std::make_unique<Pair>();
        auto& g=pair->guest;auto& s=pair->host;
        const h::Scope room{311,312,1,1},next{311,312,1,2};
        const auto submit=[&](h::Scope scope,unsigned now){
            Connect(g,scope,false,now);Connect(s,scope,true,now);
            Require(g.QueueMeasuredImpact(scope,target,30,Shot(),{90,60},now)==1,"serial reuse");
            g.Flush(now,[&](h::Bytes packet){s.Receive(packet,now);return true;});
        };
        submit(room,1000);
        World game{mode};h::HostResolver resolver;
        const bool delayed=mode==ReadLater;
        if(delayed){
            s.Drain(1000,[&](const auto& hit,auto& p){return resolver.Step(hit,p,game);});
            game.tick=2;
        }
        unsigned observers{},calls{},replies{};
        s.DrainCurrent([]{return 1045;},[&](const auto& hit,auto& p){
            ++calls;
            const auto result=resolver.Step(hit,p,game);
            if(reset=="cleared")s.Clear();
            if(reset!="scope changed")s.Pair({});
            submit(next,1046);
            return result;
        },[&](const auto&,const auto&,auto){++observers;});
        s.Drain(1047,[&](const auto& hit,auto&){
            Require(hit.scope==next,"stale service");return h::Result::Refused;
        });
        s.Flush(1047,[&](h::Bytes packet){++replies;g.Receive(packet,1047);return true;});
        Require(calls==1&&!observers&&replies==1&&!s.applied&&s.retried==unsigned(delayed)&&
                s.refused==1&&g.refused==1&&g.acknowledged==1,"stale service committed");
        const auto& old=*pair->incoming.Get(1);
        const auto& current=*pair->incoming.Get(2);
        const bool issued=mode!=Reject&&mode!=NoBody;
        const bool read=mode==Success||delayed;
        const auto expected=mode==Reject?"refused":mode==NoBody||mode==NoReadback?"retry":"applied";
        Require(old.id.scope==room&&old.id.serial==1&&old.end==reset&&old.closed==(reset=="scope changed"?1046u:0u)&&
                !old.busy&&old.issued==issued&&old.readback==read&&(!read||old.after==60)&&
                (!issued||(old.before==(mode==Kill?30:90)&&old.generation==42))&&
                old.service.checks==1u+delayed&&old.retries==unsigned(delayed)&&!old.decision&&!old.sends&&!old.replyKind&&
                std::string_view(old.outcome)=="discarded"&&old.discardedResult&&std::string_view(old.discardedResult)==expected,
                "reset hid a completed callback");
        Require(current.id.scope==next&&current.id.serial==1&&old.epoch!=current.epoch&&!current.discardedResult&&
                !current.issued&&current.decision==1047&&current.replyKind==3&&current.sends==1,"new serial contaminated");
        Require(game.writes==unsigned(issued)&&game.credits==unsigned(mode==Kill),"wrong host effects");
        const auto json=s.ReceiptJson();
        Require(json.find(std::string("\"discardedResult\":\"")+expected+"\"")!=json.npos,"discarded result missing from status");
        actions+=game.writes;credits+=game.credits;++cases;
    }
    std::cout<<"PASS receipt reset cases="<<cases<<" debits="<<actions<<" credits="<<credits<<'\n';
}
inline void Snapshots(){
    auto pair=std::make_unique<Pair>();
    auto& g=pair->guest;
    // Exercise the end of a page and the partially filled next page. Each
    // callback also reads status before publishing its own completion.
    unsigned snapshots{};
    for(unsigned run=1;run<=65;++run){
        const h::Scope room{311,312,run,1};
        Connect(g,room,false,1000);
        Require(g.Queue(room,target,4,1000),"snapshot request");
        if(run!=32&&run!=64&&run!=65)continue;
        std::atomic<bool> started{};
        std::exception_ptr failure;
        std::jthread reader([&](std::stop_token stop){
            try{
                do{
                    Completions(g.ReceiptJson());++snapshots;started=true;
                }while(!stop.stop_requested());
            }catch(...){failure=std::current_exception();started=true;}
        });
        while(!started)std::this_thread::yield();
        Counts sent{};
        bool valid=true;
        for(unsigned i=0;i<36;++i){
            const auto now=1000+85*i;
            Connect(g,room,false,now);
            const auto during=[&](h::Bytes){
                const auto json=g.ReceiptJson();
                valid&=Number(json,"\"attempts\":")==i+1&&Completions(json)==sent;
            };
            if(i%3==2){g.Flush(now,during);++sent.unknown;}
            else{
                g.Flush(now,[&](h::Bytes packet){during(packet);return i%3==0;});
                if(i%3)++sent.failed;else ++sent.ok;
            }
        }
        reader.request_stop();reader.join();
        if(failure)std::rethrow_exception(failure);
        const auto json=g.ReceiptJson();
        Require(valid&&Number(json,"\"attempts\":")==36&&Completions(json)==Counts{12,12,12},"send counted incorrectly");
    }
    std::cout<<"PASS receipt snapshots concurrent="<<snapshots<<" inFlight=108 mixedResults=108\n";
}
}
