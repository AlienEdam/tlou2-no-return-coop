// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "receipt_overlap.hpp"

namespace hit_receipt_tests::stages {
using S=h::ReceiptStage;
using R=h::Result;
inline constexpr h::Scope room{311,312,1,1};
inline constexpr h::Time start=466422265;
enum Change : unsigned {Issue=1,Own=2,Order=4,One=8,Zero=16,Mark=32,Confirm=64,All=127};
enum class Fault {None,Missing,Query,Generation,HpRace,Paired,Unavailable,Reservation};
struct Frame {
    unsigned changes{};
    Fault fault{};
    unsigned delay{45},duration{};
    bool loseNumber{};
};
struct Scene {
    unsigned hp{100},priorHp{100};
    bool own{},priorOwn{},named{},dead{},confirmed{};
    Frame frame{};
    void Advance(Frame next){
        frame=next;
        priorHp=hp;priorOwn=own;
        const auto bits=next.changes;
        if(bits&One)hp=1;
        if(bits&Zero)hp=0;
        if(bits&Own)own=true;
        if(bits&Order)named=true;
        if(bits&Mark)dead=true;
        if(bits&Confirm)confirmed=true;
        if(next.loseNumber)named=false;
    }
};
inline auto Request(bool lethal){
    const std::string_view label="Standalone-r23-guest-enemy-hit";
    const auto key=encounter_join::Hmac({},{reinterpret_cast<const std::uint8_t*>(label.data()),label.size()});
    h::Event e{room,20,target,1020,h::Cause::Bullet};e.health={100,0};
    const std::array<float,4> point{2,3,4,1},ray{1,0,0,0};
    e.bullet={99,{},{1,0,0},h::BulletWorld{point,0,1,0}};
    const auto packet=h::Encode<h::MeasuredImpactDatagram>(key,h::Kind::Request,e,0);
    if(!lethal)return Packet(packet.begin(),packet.end());
    const h::Blow blow{99,47,point,ray,h::BlowCause::Headshot,h::BlowDetail::Complete};
    return h::EncodeBlow(key,packet,blow);
}
struct Host {
    const Scene& scene;
    h::BulletApplication bulletApplication{};
    const char* bulletWaitReason{};
    unsigned dispatches{},credits{},attempts{};
    h::Observation Inspect(const h::Event& e,h::Progress&){
        using H=h::Health;
        const auto& f=scene.frame;
        if(f.fault==Fault::Query)return {H::Wait,{},0,0,0,0,{},"kill query fault"};
        if(f.fault==Fault::Missing)return {};
        h::Observation x{H::Alive,{17,42,201,301},0,float(scene.hp),0,unsigned(scene.own)};
        if(!dispatches){
            if(f.changes&stages::Issue){
                // On a tie the issue read precedes the new observations.
                x.health=float(scene.priorHp);x.ownDebits=scene.priorOwn;
                return x;
            }
            if(scene.dead)x.state=scene.confirmed&&scene.named?H::MirroredGuestKill:H::TerminalUnconfirmed;
            else if(!scene.hp)x.state=H::GuestReportedZero;
            else return {H::Wait,{},0,0,0,0,{},"no roster row"};
        }else if(scene.dead)x.state=H::Killed;
        if(scene.named)x.mirroredGuestShot=e.serial;
        return x;
    }
    bool Issue(const h::Event& e,const h::Observation&,unsigned amount,h::ShotRoute route,h::ShotPrecondition& why){
        ++attempts;bulletWaitReason=nullptr;
        Require(!dispatches&&amount==100,"wrong or repeated issue");
        const auto fault=scene.frame.fault;
        if(fault==Fault::Reservation){
            if(route==h::ShotRoute::Lethal)why=h::ShotPrecondition::ObservedGeneration;
            else bulletWaitReason="weapon response or exact damage reservation unavailable";
            return false;
        }
        if(route==h::ShotRoute::Lethal&&(fault==Fault::Generation||fault==Fault::HpRace)){
            why=fault==Fault::Generation?h::ShotPrecondition::ObservedGeneration:h::ShotPrecondition::HpChanged;
            return false;
        }
        if(fault==Fault::Paired){bulletWaitReason="waiting for local paired action";return false;}
        if(fault==Fault::Unavailable)return false;
        ++dispatches;
        auto& b=bulletApplication;
        if(route==h::ShotRoute::Lethal)b.terminalDispatched=b.terminalReturned=true;
        else{
            b.entered=b.stockEvent=b.guestSource=b.nativeAttack.debitEntered=b.nativeAttack.debitReturned=true;
            b.nativeAttack.responseEntered=b.nativeAttack.responseReturned=true;
            b.stockWeapon=e.bullet.weapon;b.stockAmount=e.amount;
            b.responsePoint=e.bullet.world->point;b.responseRay=e.bullet.WorldRay();b.responseKind=1;
        }
        return true;
    }
    bool Confirm(const h::Event&,const h::Observation&){
        if(scene.confirmed)++credits;
        return scene.confirmed;
    }
};

// This model reads only the planned inputs and elapsed time. Each outstanding
// obligation has an observable completion condition. A numbered order replaces
// the ordinary HP and debit obligations until a confirmed death ends the shot.
struct Expected {
    S stage{};
    std::string_view reason{};
    R result{R::Retry};
};
struct Model {
    bool lethal{},numberOnly{},ordered{},priorDebit{};
    h::Time issued{};
    unsigned credits{},attempts{},failedPasses{};
    Expected Next(const Scene& scene,h::Time at){
        const auto& f=scene.frame;
        const bool query=f.fault==Fault::Query,missing=f.fault==Fault::Missing;
        const bool firstRead=!issued;
        if(firstRead){
            const bool offer=(f.changes&Issue)!=0;
            const bool marked=!offer&&!query&&!missing&&(scene.dead||!scene.hp);
            if(marked&&scene.named&&(!scene.dead||scene.confirmed))return {{},{},R::Applied};
            if(marked)numberOnly=true;
            const auto fault=query?"kill query fault":!missing&&!offer&&!marked?"no roster row":nullptr;
            if(numberOnly)return {S::Confirmation,fault?fault:"awaiting the numbered guest death"};
            if(at-start>=3000)return {S::Confirmation,fault?fault:"native damage window elapsed"};
            if(query||missing||!offer)return {S::BeforeIssue,fault?fault:"before issue"};
            ++attempts;
            if(lethal&&(f.fault==Fault::Generation||f.fault==Fault::Reservation||f.fault==Fault::HpRace)){
                if(++failedPasses<3)return {S::Issue,f.fault!=Fault::HpRace?
                    "observed host generation changed":"native HP changed"};
                ++attempts;lethal=false;
            }
            if(f.fault==Fault::Reservation)return {S::Issue,"weapon response or exact damage reservation unavailable"};
            if(f.fault==Fault::Paired)return {S::Issue,"waiting for local paired action"};
            if(f.fault==Fault::Unavailable)return {S::Issue,"issue unavailable"};
            issued=at;priorDebit=scene.priorOwn;
        }
        if(query||missing)return {S::Readback,query?"kill query fault":"awaiting readback"};
        const bool own=firstRead||(scene.own&&!priorDebit);
        if(!lethal&&scene.named)ordered=true;
        if(scene.dead&&scene.confirmed){
            ++credits;
            const bool accepted=lethal||(ordered?scene.named:own);
            return {{},{},accepted?R::Applied:R::Refused};
        }
        const Expected death{S::Confirmation,"awaiting death confirmation"};
        if(scene.dead||ordered)return death;
        if(lethal)return scene.hp&&!scene.named?Expected{S::Readback,"awaiting readback"}:death;
        if(scene.hp)return {S::Readback,"awaiting measured health"};
        if(!own)return {S::Readback,"awaiting attribution"};
        return {{},{},R::Applied};
    }
};
struct Batch {
    h::ReceiptTrace trace;
    h::Channel channel{h::Origin::Guest,&trace};
    unsigned index{};
    const h::ReceiptTrace::Row& Begin(bool lethal){
        static const auto ordinary=Request(false),terminal=Request(true);
        channel.Pair({});channel.Link(room,true,start,true,false,true);
        Require(channel.Receive(lethal?terminal:ordinary,start),"shot admission");
        return *trace.Get(++index);
    }
};
struct Generator {
    std::unique_ptr<Batch> batch;
    unsigned cases{},retries{},orders{},full{},strict{},confirmed{},expired{},refused{},numbered{},faults{},attribution{};
    void Play(bool lethal,std::span<const Frame> plan){
        if(!batch||batch->index==1024)batch=std::make_unique<Batch>();
        const auto& row=batch->Begin(lethal);
        auto& channel=batch->channel;
        Scene scene;
        Host host{scene};
        Model model{lethal};
        h::HostResolver resolver;
        std::array<Expected,134> history{};
        std::array<h::Time,134> times{};
        unsigned checks{},count{};
        R verdict=R::Retry;
        h::Time completed{};
        for(auto frame:plan){
            scene.Advance(frame);
            const auto at=checks?completed+frame.delay:start;
            completed=at+frame.duration;
            const auto expected=model.Next(scene,at);
            verdict=expected.result;
            channel.Link(room,true,at,true,false,true);
            bool called=false;
            channel.DrainCurrent([&]{return called?completed:at;},[&](const auto& hit,auto& p){
                Require(!called,"duplicate service");
                called=true;
                return resolver.Step(hit,p,host);
            });
            Require(called&&row.service.checks==++checks&&row.issuedCheck==model.issued&&
                host.dispatches==unsigned(model.issued!=0)&&host.attempts==model.attempts&&host.credits==model.credits,
                "issue, service or death credit changed");
            if(verdict!=R::Retry)break;
            Require(count<history.size()&&row.retries==count+1&&!row.decision&&row.lastRetry==completed&&
                row.lastWait&&row.lastWait==expected.reason&&row.history.stage[count]==expected.stage&&
                row.history.at[count]==completed,"incorrect retry stage, reason or time");
            history[count]=expected;times[count++]=completed;
            if(scene.named&&model.issued&&expected.stage==S::Confirmation)++numbered;
            if(expected.reason=="kill query fault")++faults;
            if(expected.reason=="awaiting attribution")++attribution;
        }
        const bool settled=verdict!=R::Retry;
        const auto close=settled?completed:start+6000;
        unsigned replies{};
        channel.Link(room,true,close,true,false,true);
        channel.Flush(close,[&](h::Bytes){++replies;return true;});
        Require(row.retries==count&&row.decision==(settled?completed:0)&&replies==unsigned(settled)&&
            (settled?std::string_view(row.outcome)==(verdict==R::Applied?"applied":"refused"):
                std::string_view(row.end)=="service expired"),"wrong settlement or expiry");
        Require(count?(row.firstRetry==times[0]&&row.firstWait&&row.firstWait==history[0].reason&&
            row.lastRetry==times[count-1]&&row.lastWait==history[count-1].reason):(!row.firstWait&&!row.lastWait),
            "wrong retry summary");
        for(unsigned i=0;i<count;++i)Require(row.history.at[i]==times[i]&&row.history.stage[i]==history[i].stage&&
            row.history.reason[i]&&row.history.reason[i]==history[i].reason,"retry history changed");
        ++cases;retries+=count;confirmed+=model.credits;expired+=!settled;refused+=verdict==R::Refused;
    }
    // Each nonempty subset is the next simultaneous group. Stop at every
    // prefix to include absent events. A decision ends service, even if the
    // plan contains later changes. Repeat with a failed read after each group.
    std::array<Frame,14> sequence{};
    void Orders(unsigned left=All,unsigned depth=0){
        if(depth){
            ++orders;
            if(!left)++full;
            if(depth==7)++strict;
            for(bool terminal:{false,true}){
                Play(terminal,std::span(sequence).first(depth));
                std::array<Frame,14> interrupted{};
                for(unsigned i=0;i<depth;++i){
                    interrupted[2*i]=sequence[i];
                    interrupted[2*i+1]={0,Fault::Query};
                }
                Play(terminal,std::span(interrupted).first(2*depth));
            }
        }
        for(unsigned next=left;next;next=(next-1)&left){
            sequence[depth]={next};
            Orders(left^next,depth+1);
        }
    }
    void Run(){
        Orders();
        Require(full==47293&&strict==5040&&orders==94585&&numbered&&faults&&attribution&&confirmed&&expired&&refused,
            "incomplete state orders");
        // Vary the clocks independently of the observation order. Use the
        // same model for the actual roster delays, the unnumbered control,
        // lost binding, failed issue, recovery and ordinary fallback.
        std::array<Frame,134> plan{};
        for(unsigned delay:{1035u,1125u,1530u,2025u})for(unsigned order:{0u,unsigned(Order)})
        for(bool gap:{false,true})for(bool end:{false,true})for(bool lose:{false,true}){
            plan={};plan[0]={Issue|Own|One};
            unsigned n=delay/45;
            plan[n++]={Zero|order};
            if(gap)plan[n++]={0,Fault::Query};
            plan[n++]={0,Fault::None,45,0,lose};
            if(end)plan[n++]={Mark|Confirm};
            Play(false,std::span(plan).first(n));
        }
        for(auto fault:{Fault::Generation,Fault::HpRace,Fault::Paired,Fault::Unavailable,Fault::Missing,Fault::Reservation})
        for(unsigned delay:{45u,60u,128u,495u})for(unsigned waits=0;waits<=3;++waits)
        for(unsigned hp:{0u,unsigned(Zero)})for(bool finish:{false,true})for(unsigned cost:{0u,7u}){
            plan={};unsigned n{};
            for(unsigned i=0;i<waits;++i)plan[n++]={Issue,fault,delay,cost};
            plan[n++]={Issue,Fault::None,delay,cost};
            plan[n++]={hp,Fault::None,45,cost};
            if(finish)plan[n++]={Mark|Confirm,Fault::None,45,cost};
            Play(true,std::span(plan).first(n));
        }
        for(unsigned opening:{0u,unsigned(Issue),unsigned(Zero)}){
            plan={};plan[0]={opening};
            for(unsigned i=1;i<plan.size();++i)plan[i]=i%2?Frame{Zero}:Frame{0,Fault::Query};
            Play(true,plan);
        }
        for(auto fault:{Fault::Missing,Fault::None}){
            plan={};
            for(auto& frame:plan)frame.fault=fault;
            Play(false,plan);
        }
        const auto json=batch->channel.ReceiptJson();
        Require(json.find("\"retryLost\"")==json.npos&&json.find("\"retries\":134,")!=json.npos&&
            json.find("\"stage\":\"confirmation\",\"reason\":\"awaiting death confirmation\"")!=json.npos,
            "incomplete six-second retry transcript");
        std::cout<<"PASS receipt state orders="<<orders<<" complete="<<full<<" strict="<<strict
            <<" cases="<<cases<<" retries="<<retries<<" numbered="<<numbered<<" faults="<<faults
            <<" attribution="<<attribution<<" confirmations="<<confirmed<<" refused="<<refused<<" expired="<<expired<<'\n';
    }
};
inline void Sweep(){Generator{}.Run();}
}
