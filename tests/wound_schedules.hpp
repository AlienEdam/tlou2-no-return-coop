// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "../src/clicker_reaction.hpp"
#include <cstdio>
#include <memory>
#include <stdexcept>
#include <unordered_map>

namespace wound_schedule_tests {
namespace d=standalone::wound_decisions;
namespace cr=standalone::clicker_reaction;
using d::Id;

// The reference has no index or ticket traversal. It knows which addresses
// the life has visited at intake or during a verified call. The last accepted
// hit owns a start and can finish only that same opening, within its limit.
enum Stage : unsigned { Waiting,Deferred,Skipped,Accepted,Refused };
enum Kind : unsigned { Hit,Move,Offer,Skip,Call,Refuse,Expire,Begin,End };
struct Step {Kind kind;unsigned i{},due{};};
struct Contact {
    unsigned at{},intake{},stage{},service{},body{},due{},watch{};
};
struct Model {
    std::array<Contact,3> contacts{};
    unsigned hits{},moves{},clock{},phase{},start{},end{},opening{};
    bool retired{};
    bool Known(unsigned body)const{
        for(unsigned i=0;i<hits;++i){
            const auto& h=contacts[i];
            if(h.intake==body||(h.stage>=Accepted&&h.body==body))return true;
        }
        return false;
    }
    bool Live()const{
        if(!hits)return false;
        const auto& h=contacts[hits-1];
        return h.watch?clock<h.watch:clock==h.at;
    }
    void Apply(Step step,unsigned body){
        switch(step.kind){
        case Hit:{
            const auto inherited=Live()?contacts[hits-1].watch:0;
            contacts[hits++]={clock,body,Waiting,0,0,0,inherited};
            break;
        }
        case Move:++moves;break;
        case Offer:contacts[step.i].stage=Deferred;break;
        case Skip:case Call:case Refuse:{
            auto& h=contacts[step.i];
            if(phase==1&&start==step.i+1&&clock>=(h.watch?h.watch:h.at+1))retired=true;
            h.stage=step.kind==Skip?Skipped:step.kind==Call?Accepted:Refused;
            h.service=clock;h.body=body;h.watch=h.due=step.due;
            auto& last=contacts[hits-1];
            if(!last.watch&&Live())last.watch=h.due;
            break;
        }
        case Expire:++clock;break;
        case Begin:
            phase=1;opening=body;
            if(Live()&&Known(body))start=hits;
            break;
        case End:
            phase=2;
            if(!retired&&start==hits&&Live()&&Known(body))end=start;
            break;
        }
    }
    // Lossless key for the bounded state. Each field uses two bits except
    // the five service states. Equal prefixes have identical future inputs.
    Id Key()const{
        Id key=retired;
        for(auto v:{hits,moves,clock,phase,start,end,opening})key=key*4+v;
        for(const auto& h:contacts){
            key=key*8+h.stage;
            for(auto v:{h.at,h.intake,h.service,h.body,h.due,h.watch})key=key*4+v;
        }
        return key;
    }
};
struct Role {
    Id actor{},id{},slot{},generation{},controller{},allocation{},allocationGeneration{},move{},clip{},allocationSlot{};
    bool ordered{};
};
struct Row {
    bool host{};unsigned playerRole{};
    std::array<Id,8> life{11,12,13,14,111,3,30,40};
    std::array<Role,2> roles{};
    Id result{91},resultGeneration{51},call{19},move{87};
};
inline Id Time(unsigned clock){return 1000+501*clock;}
inline Id Address(unsigned body){return 110+body;}
inline Id Controller(unsigned i){return 210+i;}
constexpr Id Melee=310;

// This command runs alone. Reconstruct only its three tickets and the
// occupied index buckets between trials. No production reset path exists.
inline void Clear(d::Index& index,Id key){
    auto& slots=index.slots;
    const auto start=d::Tag(key)%slots.size();
    for(unsigned i=0;i<8;++i)slots[(start+i)%slots.size()].store(0,std::memory_order_relaxed);
}
inline void Reset(){
    for(unsigned i=0;i<3;++i){
        std::destroy_at(&d::records[i]);std::construct_at(&d::records[i]);
        std::destroy_at(&d::openings[i]);std::construct_at(&d::openings[i]);
        Clear(d::bodies,Address(i));Clear(d::intakes,Address(i));Clear(d::controllers,Controller(i));
    }
    Clear(d::melee,Melee);d::reserved=0;
}
// Put the next expiry 501 ms away. Ranking the deadlines independently of
// call order permits every order, including later requests expiring first.
// Other steps within a clock interval deliberately share one tick.
struct Replay {
    bool host{};
    unsigned body{},moves{},clock{},hits{};
    void Apply(Step step){
        const auto t=step.i+1;
        const auto now=Time(clock),actor=Address(body),ctl=Controller(step.i);
        const Id local=host?30:40,peer=host?40:30;
        switch(step.kind){
        case Hit:{
            cr::Key key{{11,12,13,14},{111,3,40,30},++hits,!host};
            const auto ticket=d::Reserve(hits-1);
            d::Commit(ticket,key,host,71,7,actor,cr::Sample{},0,now,false,false,{});
            break;
        }
        case Move:body=++moves==2&&host?0:moves;break;
        case Offer:{
            d::Probe offer{t,now};offer.Add(d::Pending,"deferred");offer.Publish();break;
        }
        case Skip:
            d::Arm(t,d::Get(t)->hit.body,0,now,unsigned(Time(step.due)-now-1));break;
        case Call:case Refuse:{
            const bool ok=step.kind==Call;
            d::Arm(t,actor,ctl,now,unsigned(Time(step.due)-now-1),true,{actor,71,local,peer,7});
            d::Stock(d::Window(ctl,now),ctl,33,1,512,ok,now);
            d::Probe p{t,now};p.requested=true;p.Add(d::Request,"call",{t,ok});p.Publish();
            break;
        }
        case Expire:
            ++clock;
            if(d::Get(t)->events[d::Request].Ready()&&d::Get(t)->events[d::Request].result.values[1])
                d::Note(t,d::Expiry,"expiry",Time(clock),{t});
            break;
        case Begin:case End:{
            Row row{};row.host=host;row.roles[1]={actor,local,71,7,Melee};
            if(step.kind==Begin)d::BeginMelee(row,Melee,9,1,now);
            else if(auto* link=d::MeleeLink(Melee)){
                if(d::MatchingRelease(*link,Melee,0,51,91,&row,false,false))d::EndMelee(link,Melee,17,2,1,now);
                else d::RetireMelee(Melee);
            }
            break;
        }
        }
    }
};
inline bool Equal(const Model& m){
    if(d::invalid||d::collisions||d::reserved!=m.hits)return false;
    for(unsigned i=0;i<m.hits;++i){
        const auto& h=m.contacts[i];
        const auto* r=d::Get(i+1);
        if(!r||d::Current(*r)!=d::Get(m.hits)||r->hit.body!=Address(h.intake))return false;
        const auto& e=r->events;
        const bool issued=h.stage>=Accepted,expired=h.stage==Accepted&&h.due<=m.clock;
        if(e[d::MeleeStart].Ready()!=(m.start==i+1)||e[d::MeleeEnd].Ready()!=(m.end==i+1)||
           e[d::Replacement].Ready()!=(i+1<m.hits)||e[d::Request].Ready()!=issued||
           e[d::Stock0].Ready()!=issued||r->stockCalls!=unsigned(issued)||e[d::Expiry].Ready()!=expired)return false;
        if(r->through!=(h.watch?Time(h.watch)-1:0)||r->opened!=(h.due?Time(h.service):0)||
           r->control!=(issued?Controller(i):0)||r->boundBody!=(issued?Address(h.body):0))return false;
        if(issued&&(e[d::Stock0].result.values[4]!=(h.stage==Accepted)||e[d::Request].result.values[0]!=i+1))return false;
        if(expired&&e[d::Expiry].result.values[0]!=i+1)return false;
        if(m.start==i+1&&e[d::MeleeStart].result.values[0]!=d::Tag(Address(m.opening)))return false;
    }
    for(unsigned j=0;j<3;++j)
        if(d::MeleeOwner(Address(j))!=(m.Known(j)?d::Get(m.hits):nullptr))return false;
    return d::MeleeLink(Melee)==(m.phase==1&&!m.retired?d::Get(m.start):nullptr);
}

// Independent count of legal event orders. Each hit has an optional offer,
// then optionally one of three outcomes with an expiry. Shuffle its chain
// with the remaining hits, then insert the ordered moves and melee pair.
inline Id Choose(unsigned n,unsigned k){
    Id v=1;for(unsigned i=1;i<=k;++i)v=v*(n+1-i)/i;
    return v;
}
inline Id Count(unsigned hits,unsigned moves,unsigned size=0){
    if(!hits)return Choose(size+moves,moves)*Choose(size+moves+2,2);
    Id total{};
    for(unsigned chain=0;chain<=3;++chain)
        total+=(chain>=2?3:1)*Choose(size+chain,chain)*Count(hits-1,moves,size+chain+1);
    return total;
}
struct Schedules {
    unsigned hits{},moves{};
    bool back{};
    std::array<Step,16> path{};
    std::unordered_map<Id,Id> suffixes;
    Id transitions{};
    Id Visit(const Model& m,unsigned depth){
        const auto key=m.Key();
        if(auto found=suffixes.find(key);found!=suffixes.end())return found->second;
        unsigned dueMask{};
        for(unsigned i=0;i<m.hits;++i)if(m.contacts[i].due>m.clock)dueMask|=1u<<m.contacts[i].due;
        Id total=m.hits==hits&&m.moves==moves&&m.phase==2&&!dueMask?1:0;
        const auto branch=[&](Step step){
            path.at(depth)=step;
            auto next=m;
            next.Apply(step,back&&m.moves==2?0:m.moves);
            // Check the incoming transition even if its suffix is shared.
            Reset();Replay replay{back};
            for(unsigned j=0;j<=depth;++j)replay.Apply(path[j]);
            ++transitions;
            if(!Equal(next)){
                for(unsigned j=0;j<=depth;++j)std::printf(" %u.%u.%u",unsigned(path[j].kind),path[j].i,path[j].due);
                std::puts("");throw std::runtime_error("wound attribution differs from reference");
            }
            total+=Visit(next,depth+1);
        };
        if(m.hits<hits)branch({Hit,m.hits});
        if(m.moves<moves)branch({Move});
        if(m.phase<2)branch({m.phase?End:Begin});
        for(unsigned i=0;i<m.hits;++i){
            const auto& h=m.contacts[i];
            if(h.stage==Waiting)branch({Offer,i});
            if(h.stage<=Deferred)for(unsigned due=m.clock+1;due<=hits;++due)
                if(!(dueMask&(1u<<due)))for(auto kind:{Skip,Call,Refuse})branch({kind,i,due});
            if(h.due==m.clock+1)branch({Expire,i});
        }
        suffixes.emplace(key,total);
        return total;
    }
};
inline void Reentrant(){
    Reset();
    auto ledger=std::make_unique<cr::Ledger>();
    cr::Key key{{11,12,13,14},{111,3,40,30},1,true};
    for(unsigned i=1;i<=3;++i){
        key.serial=i;
        ledger->Wound(key,false,71,7,Address(0),{},0,1000,true,true);
        d::Arm(i,Address(0),Controller(0),1000,1000,true);
        if(d::Window(Controller(0),1000)!=d::Get(i))throw std::runtime_error("wrong entry");
    }
    for(unsigned i=3;i;--i){
        auto* r=d::Get(i);
        d::Stock(r,Controller(0),i,1,512,1,1001);
        if(r->stockCalls!=1||r->events[d::Stock0].result.values[1]!=i||d::MeleeOwner(Address(0))!=d::Get(3))
            throw std::runtime_error("a reentrant return crossed hits");
    }
}
inline void Run(){
    if(d::reserved||!d::Enabled())throw std::runtime_error("run wound schedules in a fresh recorder process");
    Reentrant();
    Id orders{},edges{};
    for(unsigned hits=1;hits<=3;++hits)for(unsigned moves=0;moves<=2;++moves)for(unsigned back=0;back<=unsigned(moves==2);++back){
        Schedules run{hits,moves,back!=0};
        const auto total=run.Visit({},0);
        if(total!=Count(hits,moves))throw std::runtime_error("missing wound schedules");
        std::printf("hits %u moves %u return %u orders %llu states %zu transitions %llu\n",
                    hits,moves,back,total,run.suffixes.size(),run.transitions);
        std::fflush(stdout);orders+=total;edges+=run.transitions;
    }
    std::printf("PASS r740 wound attribution matches reference for %llu orders and %llu transitions\n",orders,edges);
}
} // namespace wound_schedule_tests
