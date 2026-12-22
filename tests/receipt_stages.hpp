// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "receipt_overlap.hpp"

namespace hit_receipt_tests::stages {
// Inputs describe the environment of a pass. The independent timeline below
// never consults the resolver, the slot or any prior recorded wait.
enum Sample {Roster,Unavailable,Generation,HpRace,Paired,NoEntry,
             Positive,Zero,QueryFault,NoRead,Unconfirmed,Confirmed};
struct Expected {
    h::ReceiptStage stage;
    std::string_view reason;
};
inline Expected Predict(Sample sample){
    using S=h::ReceiptStage;
    switch(sample){
    case Roster:return {S::BeforeIssue,"no roster row"};
    case Unavailable:return {S::BeforeIssue,"before issue"};
    case Generation:return {S::Issue,"observed host generation changed"};
    case HpRace:return {S::Issue,"native HP changed"};
    case Paired:return {S::Issue,"waiting for local paired action"};
    case NoEntry:return {S::Issue,"issue unavailable"};
    case Positive:case NoRead:return {S::Readback,"awaiting readback"};
    case Zero:case Unconfirmed:return {S::Confirmation,"awaiting death confirmation"};
    case QueryFault:return {S::Readback,"kill query fault"};
    default:throw std::runtime_error("a confirmed death cannot schedule a retry");
    }
}
struct Host {
    Sample input{};
    unsigned dispatches{},credits{};
    h::BulletApplication bulletApplication{};
    const char* bulletWaitReason{};
    h::Observation Inspect(const h::Event&,h::Progress& p){
        if(input==Roster){p.receiptGate="no roster row";return {};}
        if(input==Unavailable)return {};
        h::Observation obs{h::Health::Alive,{17,42,201,301},0,42};
        if(!dispatches)return obs;
        if(input==QueryFault){p.receiptGate="kill query fault";return {};}
        if(input==NoRead)return {};
        if(input==Zero)obs.health=0;
        if(input==Unconfirmed||input==Confirmed)obs.state=h::Health::Killed;
        return obs;
    }
    bool Issue(const h::Event&,const h::Observation&,unsigned amount,h::ShotRoute route,h::ShotPrecondition& why){
        Require(!dispatches&&amount==42&&route==h::ShotRoute::Lethal,"invalid dispatch or repeat");
        bulletWaitReason=nullptr;
        switch(input){
        case Generation:why=h::ShotPrecondition::ObservedGeneration;return false;
        case HpRace:why=h::ShotPrecondition::HpChanged;return false;
        case Paired:bulletWaitReason="waiting for local paired action";return false;
        case NoEntry:return false;
        default:break;
        }
        ++dispatches;
        bulletApplication.terminalDispatched=bulletApplication.terminalReturned=true;
        return true;
    }
    bool Confirm(const h::Event&,const h::Observation&){
        if(input!=Confirmed)return false;
        ++credits;return true;
    }
};
inline auto Request(){
    const std::string_view label="Standalone-r23-guest-enemy-hit";
    const auto key=encounter_join::Hmac({},{reinterpret_cast<const std::uint8_t*>(label.data()),label.size()});
    h::Event e{{311,312,1,1},4,target,840,h::Cause::Bullet};e.health={42,0};
    const std::array<float,4> point{2,3,4,1},ray{1,0,0,0};
    e.bullet={99,{},{1,0,0},h::BulletWorld{point,0,1,0}};
    const h::Blow blow{99,47,point,ray,h::BlowCause::Headshot,h::BlowDetail::Complete};
    return h::EncodeBlow(key,h::Encode<h::MeasuredImpactDatagram>(key,h::Kind::Request,e,0),blow);
}
inline constexpr h::Scope room{311,312,1,1};
inline constexpr h::Time start=466422265;
struct Batch {
    h::ReceiptTrace trace;
    h::Channel channel{h::Origin::Guest,&trace};
    unsigned index{};
    void Begin(){
        static const auto packet=Request();
        channel.Pair({});channel.Link(room,true,start,true,false,true);
        Require(channel.Receive(packet,start),"terminal shot admission");
        ++index;
    }
};
inline void CheckWait(const h::ReceiptTrace::Row& row,unsigned i,Sample sample,h::Time completion){
    const auto expected=Predict(sample);
    Require(row.retries==i+1&&row.lastRetry==completion&&row.lastWait&&row.lastWait==expected.reason&&
            row.history.at[i]==completion&&row.history.stage[i]==expected.stage&&row.history.reason[i]==expected.reason,
            "wrong retry stage, time or reason");
}
inline void Play(Batch& batch,std::span<const Sample> plan,unsigned before,unsigned delay,bool confirm,unsigned duration=0){
    batch.Begin();
    auto& channel=batch.channel;
    Host host;h::HostResolver resolver;
    const auto& row=*batch.trace.Get(batch.index);
    const auto time=[&](unsigned i){return start+(i?delay+(i-1)*(45+duration):0);};
    const auto pass=[&](unsigned i,Sample sample){
        const auto at=time(i);
        channel.Link(room,true,at,true,false,true);
        bool called=false;
        channel.DrainCurrent([&]{return at+(called?duration:0);},[&](const auto& event,auto& progress){
            Require(!called,"same retry serviced twice");
            called=true;host.input=sample;return resolver.Step(event,progress,host);
        });
        Require(called,"missing scheduled service");
    };
    const auto n=static_cast<unsigned>(plan.size());
    for(unsigned i=0;i<n;++i){
        pass(i,plan[i]);
        CheckWait(row,i,plan[i],time(i)+duration);
        Require(row.firstRetry==start+duration&&row.firstWait==Predict(plan.front()).reason&&
                row.issuedCheck==(i<before?0:time(before))&&host.dispatches==unsigned(i>=before)&&
                !host.credits&&!row.decision,"first failure, issue or credit moved");
    }
    if(confirm)pass(n,Confirmed);
    const auto finish=confirm?time(n)+duration:start+6000;
    channel.Link(room,true,finish,true,false,true);
    unsigned replies{};
    channel.Flush(finish,[&](h::Bytes){++replies;return true;});
    Require(row.service.checks==n+unsigned(confirm)&&row.retries==n&&row.lastWait==Predict(plan.back()).reason&&
            row.decision==(confirm?finish:0)&&host.credits==unsigned(confirm)&&replies==unsigned(confirm)&&
            host.dispatches==unsigned(before<n)&&row.issued==(before<n)&&
            (confirm?std::string_view(row.outcome)=="applied":std::string_view(row.end)=="service expired"),
            "retry history changed gameplay or final state");
    for(unsigned i=0;i<n;++i){
        const auto check=Predict(plan[i]);
        Require(row.history.at[i]==time(i)+duration&&row.history.stage[i]==check.stage&&
                row.history.reason[i]==check.reason,"earlier retry changed after settlement");
    }
}
// On the third failed pass the resolver tries the ordinary route immediately.
// Only the failed ordinary issue explains the retry returned by that pass.
inline void Fallback(){
    struct Ordinary : Host {
        unsigned attempts{};
        bool Issue(const h::Event& e,const h::Observation& obs,unsigned amount,h::ShotRoute route,h::ShotPrecondition& why){
            ++attempts;
            if(route==h::ShotRoute::Lethal)return Host::Issue(e,obs,amount,route,why);
            Require(route==h::ShotRoute::Ordinary,"missing fallback");
            bulletWaitReason="weapon response or exact damage reservation unavailable";
            return false;
        }
    };
    Batch batch;batch.Begin();
    Ordinary host;h::HostResolver resolver;
    for(unsigned i=0;i<3;++i){
        host.input=Generation;
        batch.channel.Drain(start+i*45,[&](const auto& e,auto& p){
            const auto result=resolver.Step(e,p,host);
            Require(std::string_view(p.bullet.waitReason)=="observed host generation changed","resolver history lost");
            return result;
        });
    }
    const auto& row=*batch.trace.Get(1);
    Require(host.attempts==4&&!host.dispatches&&row.retries==3&&row.lastRetry==start+90&&
            row.firstWait==Predict(Generation).reason&&std::string_view(row.lastWait)=="weapon response or exact damage reservation unavailable",
            "ordinary fallback inherited the failed dispatch");
}
// A death report can take the request to confirmation without dispatch.
// A later read may name another obstacle or have no more specific detail.
inline void NumberedDeath(){
    struct Pending : Host {
        unsigned pass{};
        h::Observation Inspect(const h::Event& e,h::Progress& p){
            switch(pass){
            case 0:return Host::Inspect(e,p);
            case 1:return {h::Health::GuestReportedZero,{17,42,201,301},0,0};
            case 2:p.receiptGate="waiting for numbered confirmation";return {};
            case 3:return {};
            default:return {h::Health::MirroredGuestKill,{},0,0,0,0,e.serial};
            }
        }
    };
    Batch batch;batch.Begin();
    Pending host;host.input=Generation;
    h::HostResolver resolver;
    const auto& row=*batch.trace.Get(1);
    constexpr std::string_view reasons[]{"observed host generation changed","awaiting the numbered guest death",
        "waiting for numbered confirmation","awaiting the numbered guest death"};
    for(unsigned i=0;i<5;++i){
        host.pass=i;
        batch.channel.Drain(start+i*45,[&](const auto& e,auto& p){return resolver.Step(e,p,host);});
        if(i<4)Require(row.retries==i+1&&row.lastWait==reasons[i]&&row.lastRetry==start+i*45&&
            row.history.stage[i]==(i?h::ReceiptStage::Confirmation:h::ReceiptStage::Issue),"numbered death wait");
    }
    Require(!row.issued&&!host.dispatches&&row.retries==4&&row.decision==start+180&&
        std::string_view(row.outcome)=="applied","numbered death dispatched again");
}
inline void Sweep(){
    auto batch=std::make_unique<Batch>();
    unsigned cases{},passes{};
    const auto check=[&](std::span<const Sample> plan,unsigned before,unsigned delay,bool confirm,unsigned duration=0){
        if(batch->index==1024)batch=std::make_unique<Batch>();
        Play(*batch,plan,before,delay,confirm,duration);
        ++cases;passes+=static_cast<unsigned>(plan.size());
    };
    // Review order, including case 19 (missing generation, fire +45, live
    // zero +90, expiry) and case 20 (confirmation +135 instead).
    for(auto initial:{HpRace,Generation,Positive})for(unsigned delay:{45u,60u,128u,495u})
    for(auto hp:{Positive,Zero})for(bool confirm:{false,true}){
        const Sample plan[]{initial,Positive,hp};
        if(initial==Positive)check(std::span(plan).subspan(1),0,45,confirm);
        else check(plan,1,delay,confirm);
    }
    // Every word up to two pre-dispatch waits and four post-dispatch waits,
    // including repeats, stage reversals and no earlier failure. No re-entry
    // is legal after dispatch. Longer precondition failures force fallback.
    std::array<Sample,6> seq{};
    for(unsigned before=0,prefixes=1;before<=2;++before,prefixes*=6)
    for(unsigned prefix=0;prefix<prefixes;++prefix){
        unsigned x=prefix;
        for(unsigned i=0;i<before;++i){seq[i]=Sample(x%6);x/=6;}
        if(before)check(std::span(seq).first(before),before,60,false);
        for(unsigned after=1,suffixes=5;after<=4;++after,suffixes*=5)
        for(unsigned suffix=0;suffix<suffixes;++suffix){
            unsigned y=suffix;
            for(unsigned i=before;i<before+after;++i){seq[i]=Sample(Positive+y%5);y/=5;}
            for(bool confirm:{false,true})check(std::span(seq).first(before+after),before,60,confirm,7);
        }
    }
    Fallback();NumberedDeath();
    std::array<Sample,134> full{};
    for(unsigned i=0;i<full.size();++i)full[i]=i%2?Zero:QueryFault;
    check(full,0,45,false);
    const auto json=batch->channel.ReceiptJson();
    Require(json.find("\"retryLost\"")==json.npos&&json.find("\"retries\":134,")!=json.npos&&
            json.find("\"stage\":\"confirmation\",\"reason\":\"awaiting death confirmation\"")!=json.npos,
            "incomplete six-second retry transcript");
    std::cout<<"PASS receipt stage model cases="<<cases<<" retries="<<passes<<" review=48 fullWindow=134 fallback=1 numbered=1\n";
}
}
