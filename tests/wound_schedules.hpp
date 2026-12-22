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
// the life has proved by contact, playback, reservation or call. The last accepted
// hit owns a start and can finish only that same opening, within its limit.
enum Stage : unsigned { Waiting,Deferred,Skipped,Reserved,Accepted,Refused };
enum Kind : unsigned { Hit,Move,Offer,Skip,CheckedSkip,ReserveOnly,Call,Refuse,Expire,Begin,End,Poll };
struct Step {Kind kind;unsigned i{},due{};};
struct Contact {
    unsigned at{},intake{},stage{},service{},body{},due{},watch{};
};
struct Model {
    std::array<Contact,3> contacts{};
    unsigned hits{},moves{},clock{},phase{},start{},end{},opening{};
    unsigned known{};
    bool retired{},polled{};
    bool Known(unsigned body)const{return (known&(1u<<body))!=0;}
    bool Live()const{
        if(!hits)return false;
        const auto& h=contacts[hits-1];
        return h.watch?clock<h.watch:clock==h.at;
    }
    void Apply(Step step,unsigned body){
        // A successful check is evidence in its own right. A move alone
        // or service without a successful check proves no new address.
        if(step.kind==Hit||step.kind==Poll||step.kind==CheckedSkip||
           step.kind==ReserveOnly||step.kind==Call||step.kind==Refuse)known|=1u<<body;
        switch(step.kind){
        case Hit:{
            const auto inherited=Live()?contacts[hits-1].watch:0;
            contacts[hits++]={clock,body,Waiting,0,0,0,inherited};
            break;
        }
        case Move:++moves;polled=false;break;
        case Poll:polled=true;break;
        case Offer:contacts[step.i].stage=Deferred;break;
        case Skip:case CheckedSkip:case ReserveOnly:case Call:case Refuse:{
            auto& h=contacts[step.i];
            if(phase==1&&start==step.i+1&&clock>=(h.watch?h.watch:h.at+1))retired=true;
            h.stage=step.kind==Call?Accepted:step.kind==Refuse?Refused:step.kind==ReserveOnly?Reserved:Skipped;
            h.service=clock;h.body=h.stage==Skipped?0:body;h.watch=h.due=step.due;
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
    // 2 flags, 3 address bits, 7 two-bit fields and 3 15-bit contacts.
    // Equal states have identical future inputs, including the optional poll.
    Id Key()const{
        Id key=((Id(retired)*2+polled)*8)+known;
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
        if(auto* slot=d::bodies.Find(Address(i))){
            slot->intake.store(0,std::memory_order_relaxed);
            slot->verified.store(0,std::memory_order_relaxed);
        }
        Clear(d::controllers,Controller(i));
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
        case Poll:
            d::VerifiedBody(t,now,{actor,71,local,peer,7});break;
        case ReserveOnly:
            d::Arm(t,actor,0,now,unsigned(Time(step.due)-now-1),false,{actor,71,local,peer,7});break;
        case CheckedSkip:
            d::VerifiedBody(t,now,{actor,71,local,peer,7});
            [[fallthrough]];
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
           r->control!=(issued?Controller(i):0)||r->boundBody!=(h.stage>=Reserved?Address(h.body):0))return false;
        if(issued&&(e[d::Stock0].result.values[4]!=(h.stage==Accepted)||e[d::Request].result.values[0]!=i+1))return false;
        if(expired&&e[d::Expiry].result.values[0]!=i+1)return false;
        if(m.start==i+1&&e[d::MeleeStart].result.values[0]!=d::Tag(Address(m.opening)))return false;
    }
    for(unsigned j=0;j<3;++j)
        if(d::MeleeOwner(Address(j))!=(m.Known(j)?d::Get(m.hits):nullptr))return false;
    return d::MeleeLink(Melee)==(m.phase==1&&!m.retired?d::Get(m.start):nullptr);
}

// Count independently using only numbers of available events. Every
// waiting or deferred hit has five service choices. Expiries may occur in
// any order. One optional independent playback check per move can come
// from any hit already present, including an already serviced one.
struct Counts {
    Id cache[4][4][4][4][3][3][2]{};
    Id Count(unsigned hits,unsigned waiting,unsigned deferred,unsigned active,
             unsigned moves,unsigned melee,bool poll){
        auto& saved=cache[hits][waiting][deferred][active][moves][melee][poll];
        if(saved)return saved;
        Id n=hits==goal&&!moves&&!melee&&!active;
        if(hits<goal)n+=Count(hits+1,waiting+1,deferred,active,moves,melee,poll);
        if(moves)n+=Count(hits,waiting,deferred,active,moves-1,melee,true);
        if(melee)n+=Count(hits,waiting,deferred,active,moves,melee-1,poll);
        if(poll)n+=hits*Count(hits,waiting,deferred,active,moves,melee,false);
        if(waiting){
            n+=waiting*Count(hits,waiting-1,deferred+1,active,moves,melee,poll);
            n+=5*waiting*Count(hits,waiting-1,deferred,active+1,moves,melee,poll);
        }
        if(deferred)n+=5*deferred*Count(hits,waiting,deferred-1,active+1,moves,melee,poll);
        if(active)n+=active*Count(hits,waiting,deferred,active-1,moves,melee,poll);
        return saved=n;
    }
    unsigned goal{};
};
struct Schedules {
    unsigned hits{},moves{};
    bool back{};
    std::array<Step,18> path{};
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
            // Repeated proofs of this same address are idempotent. Insert
            // one check anywhere after each move, or leave it unverified.
            if(m.moves&&!m.polled)branch({Poll,i});
            if(h.stage==Waiting)branch({Offer,i});
            if(h.stage<=Deferred)for(unsigned due=m.clock+1;due<=hits;++due)
                if(!(dueMask&(1u<<due)))for(auto kind:{Skip,CheckedSkip,ReserveOnly,Call,Refuse})branch({kind,i,due});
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
inline void PlaybackChecks(){
    for(bool host:{false,true}){
        Reset();Replay replay{host};
        replay.Apply({Hit,0});
        const Id local=host?30:40,peer=host?40:30;
        const d::Reservation good{Address(1),71,local,peer,7};
        for(unsigned i=0;i<6;++i){
            auto proof=good;
            if(i==0)proof.body=0;
            if(i==1)++proof.slot;
            if(i==2)++proof.generation;
            if(i==3)++proof.peer;
            if(i==4)++proof.local;
            d::VerifiedBody(1,i==5?999:1000,proof);
            if(d::MeleeOwner(Address(1)))throw std::runtime_error("invalid playback proof");
        }
        replay.Apply({Call,0,1});
        auto* first=d::Get(1);
        for(Id tick:{1016,1499,1500,1501})d::VerifiedBody(1,tick,good);
        if(first->through!=1500||first->boundBody!=Address(0)||first->control!=Controller(0)||
           d::MeleeOwner(Address(1))!=first||first->WatchingMelee(1501))
            throw std::runtime_error("playback changed the original request or its deadline");
        d::Close(1);
        d::VerifiedBody(1,1502,{Address(2),71,local,peer,7});
        if(first->WatchingMelee(1502)||first->through!=1500)throw std::runtime_error("revived retired hit");
        // Two independent ledger instances can use identical role fields
        // and addresses. The current controller binding must win.
        Reset();
        for(unsigned i=1;i<=2;++i){
            cr::Key same{{11,12,13,14},{111,3,40,30},1,!host};
            d::Commit(d::Reserve(),same,host,71,7,Address(0),cr::Sample{},0,1000,false,false,{});
            d::Arm(i,Address(0),Controller(0),1000,4000,i==1);
            if(d::MeleeOwner(Address(0))!=d::Get(i))throw std::runtime_error("stale controller binding");
            Replay trial{host};
            trial.Apply({Begin});trial.Apply({End});
            if(!d::Get(i)->events[d::MeleeEnd].Ready())throw std::runtime_error("reused intake lost release");
        }
        Reset();
        const auto a=d::Reserve(),b=d::Reserve(a);
        cr::Key key{{11,12,13,14},{111,3,40,30},2,!host};
        d::Commit(b,key,host,71,7,Address(1),cr::Sample{},0,1100,false,false,{});
        key.serial=1;
        d::Commit(a,key,host,71,7,Address(0),cr::Sample{},0,1000,false,false,{});
        if(d::MeleeOwner(Address(0))!=d::Get(b)||d::MeleeOwner(Address(1))!=d::Get(b))
            throw std::runtime_error("late intake lost a verified address");
    }
}
// Replay the separate relocation matrix at its original millisecond offsets.
// The ledger selects the issuer. Control and the stock return are simulated.
// A successful playback check supplies the address in all four outcomes.
inline void ReviewCase(unsigned count,const std::array<unsigned,3>& home,unsigned issuer,
                       unsigned service,unsigned finalBody,unsigned mode,Id delay){
    Reset();
    auto ledger=std::make_unique<cr::Ledger>();
    constexpr Id now=2000;
    cr::Key key{{11,12,13,14},{111,3,40,30},0,true};
    for(unsigned i=0;i<count;++i){
        key.serial=i+1;
        ledger->Wound(key,false,71,7,Address(home[i]),{},UINT32_MAX,now-320+i*114,true,true);
        ledger->Settled(key,true);
    }
    key.serial=issuer+1;
    cr::Witness peer{};
    peer.symbol=512;peer.onset=now-(issuer==0?328:issuer==1?204:90);
    peer.firstTick=peer.onset+18;peer.firstFrame=12+7*issuer;
    peer.generation=9;peer.candidates=1;peer.index=0;peer.firstPhase=.1f;
    peer.nativeStun=2;peer.firearmWitness=true;peer.window={512,4000};
    ledger->Peer(key,peer,now-1,8);
    unsigned passes{};
    const auto present=[&](Id tick,Id body){
        ledger->Present(key.scope,tick,[&](const cr::Row& r,d::Probe& probe){
            if(r.key!=key||r.superseded)throw std::runtime_error("wrong issuing hit");
            ++passes;
            auto play=r.playback;
            const d::Reservation proof{body,r.slot,r.key.target.guestId,r.key.target.hostId,r.local.generation};
            d::VerifiedBody(probe.ticket,tick,proof);
            const bool occupied=mode==1,active=mode==0;
            if(!occupied&&!active&&!play.nativeRequested){
                if(!ledger->ReserveNative(r))throw std::runtime_error("reservation missing");
                probe.reservation=proof;
                const auto ctl=Controller(issuer);
                d::Arm(probe.ticket,body,ctl,tick,3993,true,proof);
                d::Stock(d::Window(ctl,tick),ctl,33,1,512,mode==3,tick);
                probe.requested=true;probe.Add(d::Request,"call",{probe.ticket,mode==3});
                play.nativeRequested=true;play.nativeController=ctl;
            }
            play.state=cr::Presentation::Stock;
            return play;
        });
    };
    present(now,Address(service));
    if(service!=finalBody)present(now+16,Address(finalBody));
    Row row{};row.roles[1]={Address(finalBody),40,71,7,Melee};
    d::BeginMelee(row,Melee,9,1,now+delay);
    d::EndMelee(d::MeleeLink(Melee),Melee,17,2,1,now+delay+125);
    if(passes!=1u+(service!=finalBody)||d::reserved!=count||d::collisions||d::invalid)
        throw std::runtime_error("missing playback pass");
    for(unsigned i=0;i<count;++i){
        const auto* record=d::Get(i+1);
        const bool issued=i==issuer&&mode>=2;
        const bool expected=i+1==count&&delay<4000;
        const auto& e=record->events;
        if(record->hit.body!=Address(home[i])||record->boundBody!=(issued?Address(service):0)||
           e[d::Request].Ready()!=issued||e[d::Stock0].Ready()!=issued||
           (issued&&e[d::Stock0].result.values[4]!=unsigned(mode==3))||
           e[d::MeleeStart].Ready()!=expected||e[d::MeleeEnd].Ready()!=expected)
            throw std::runtime_error("relocated callback or request on wrong hit");
    }
}
inline void ReviewCases(){
    unsigned cases{};
    for(unsigned n=1;n<=3;++n)for(unsigned b=0;b<(n>1?3u:1u);++b)
        for(unsigned c=b;c<(n>2?3u:b+1);++c){
            const std::array<unsigned,3> home{0,b,c};
            for(unsigned issuer=0;issuer<n;++issuer){
                if(issuer+1<n&&home[issuer]==home[issuer+1])continue;
                for(unsigned at=home[n-1];at<3;++at)for(unsigned after=at;after<3;++after)
                    for(unsigned mode=0;mode<4;++mode)for(Id delay:{48,250,4050}){
                        ReviewCase(n,home,issuer,at,after,mode,delay);++cases;
                    }
            }
        }
    if(cases!=540)throw std::runtime_error("missing relocation cases");
    std::puts("PASS r740 540 verified playback schedules with and without a request");
}

inline void Run(){
    if(d::reserved||!d::Enabled())throw std::runtime_error("run wound schedules in a fresh recorder process");
    Reentrant();
    PlaybackChecks();
    ReviewCases();
    Id orders{},edges{};
    for(unsigned hits=1;hits<=3;++hits)for(unsigned moves=0;moves<=2;++moves)for(unsigned back=0;back<=unsigned(moves==2);++back){
        Schedules run{hits,moves,back!=0};
        const auto total=run.Visit({},0);
        Counts counts{};counts.goal=hits;
        if(total!=counts.Count(0,0,0,0,moves,2,false))throw std::runtime_error("missing wound schedules");
        std::printf("hits %u moves %u return %u orders %llu states %zu transitions %llu\n",
                    hits,moves,back,total,run.suffixes.size(),run.transitions);
        std::fflush(stdout);orders+=total;edges+=run.transitions;
    }
    std::printf("PASS r740 wound attribution matches reference for %llu orders and %llu transitions\n",orders,edges);
}
} // namespace wound_schedule_tests
