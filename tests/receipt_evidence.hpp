// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "hit_receipts.hpp"
#include <fstream>

namespace hit_receipt_tests {
struct Pair {
    h::ReceiptTrace outgoing,incoming;
    h::Channel guest{h::Origin::Guest,&outgoing},host{h::Origin::Guest,&incoming};
    explicit Pair(bool on=true){
        outgoing.enabled=incoming.enabled=on;
        guest.Pair({});host.Pair({});
    }
};
inline void Records(std::ostream& out){
    auto pair=std::make_unique<Pair>();
    auto& g=pair->guest;auto& s=pair->host;
    unsigned n{};
    const auto scenario=[&](unsigned q,unsigned a,Mode mode){
        const auto actual=Play(g,s,{311,312,++n,1},q,a,mode);
        Require(actual==Expected(q,a,mode),"scenario timing");
    };
    scenario(0,0,Success);       // Three failed sends.
    scenario(31,0,Success);      // Three accepted by the socket, none delivered.
    scenario(62,0,Success);      // Three receiver gate failures.
    scenario(93,93,NoBody);     // Host never binds.
    scenario(93,93,NoReadback); // One write, outcome unknown.
    scenario(93,31,Kill);       // One credit, three lost replies.
    scenario(93,62,Success);    // Guest gate closed.
    scenario(93,93,Reject);     // A refusal is an acknowledgement.
    scenario(93,15,Kill);       // Failed reply then a cached result.
    scenario(93,93,ReadLater);
    for(unsigned i=0;i<24;++i)scenario(93,93,Success);
    const h::Scope room{311,312,++n,1};
    Connect(g,room,false,1000);Connect(s,room,true,7000);
    Require(g.QueueMeasuredImpact(room,target,30,Shot(),{90,60},1000)==1,"gated contact");
    Packet packet;
    g.Flush(1000,[&](h::Bytes b){packet.assign(b.begin(),b.end());return true;});
    Connect(s,room,true,7000,true,false);s.Receive(packet,7000);
    Connect(s,room,true,7001);s.Receive(h::Bytes(packet).first(4),7001);
    s.Receive(packet,7002);
    const auto before=s.applied.load();
    s.Drain(7002,[&](const h::Event&,h::Progress&){return h::Result::Applied;});
    Require(s.applied==before+1,"one admitted packet");
    Connect(s,room,true,10002);s.Flush(10002,[](h::Bytes){throw std::runtime_error("stale reply");});
    Connect(g,room,false,4000);g.Flush(4000,[](h::Bytes){throw std::runtime_error("stale request");});
    const auto count=g.acknowledged.load();
    auto next=room;++next.encounter;
    Connect(s,next,true,10003);s.Receive(packet,10003);
    Connect(g,next,false,4001);
    Require(g.Queue(next,target,4,4001),"new room");
    g.Flush(4001,[&](h::Bytes){g.Clear();return false;});
    Require(g.acknowledged==count,"no credit from scope change");
    out<<"{\"guest\":"<<g.ReceiptJson()<<",\"host\":"<<s.ReceiptJson()<<'}';
    const auto a=g.ReceiptJson(),b=s.ReceiptJson();
    Require(a.find("\"end\":\"request expired\"")!=a.npos&&a.find("\"sendFailed\":3")!=a.npos&&
            a.find("\"end\":\"cleared\"")!=a.npos&&a.find("\"end\":\"acknowledged\"")!=a.npos,"sender retention");
    Require(b.find("\"end\":\"reply expired\"")!=b.npos&&b.find("\"reason\":\"scope mismatch\"")!=b.npos&&
            b.find("\"reason\":\"projectile support\"")!=b.npos&&b.find("\"reason\":\"decode failed\"")!=b.npos&&
            b.find("\"end\":\"service expired\"")!=b.npos&&b.find("\"cached\":2")!=b.npos,"host retention");
    for(unsigned i=0;i<h::ReceiptTrace::Capacity;++i){
        g.Pair({});Connect(g,room,false,1000);
        Require(g.Queue(room,target,4,1000),"overflow cannot change admission");
    }
    for(unsigned i=0;i<h::ReceiptTrace::GateCapacity;++i)s.Receive(packet,10003);
    Require(g.ReceiptJson().find("\"lost\":36,")!=a.npos&&s.ReceiptJson().find("\"gateLost\":0,")==b.npos,"bounded trace loss");
}
inline void Run(const char* file){
    for(bool on:{false,true}){
        std::cout<<(on?"enabled ":"disabled ");
        Sweep([&]{return std::make_unique<Pair>(on);});
    }
    std::ostringstream evidence;Records(evidence);
    if(file){std::ofstream output(file);output<<evidence.str()<<'\n';output.close();Require(bool(output),"receipt evidence file");}
    std::cout<<"PASS r759 guest hit receipt recording across retries, expiry, cached replies, scope changes and capacity\n";
}
}
