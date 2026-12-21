#pragma once
#include "combat_observation.hpp"
#include "human_melee_trace.hpp"
#include "paired_facing.hpp"
#include "enemy_evaluation_fiber.hpp"

namespace standalone::human_melee_trace {
struct Context {void* args{};Record row{};bool stock{},returned{};};
inline r21_enemy_evaluation::FiberValues<Context> fibers;
inline bool (*identify)(void*,Record&){};
inline bool (*snapshot)(Record&){};
inline Id (*micros)(){};
inline std::optional<Pose> (*boundFrame)(Id){};
struct Lookup {Id actor{},clip{};unsigned result{};void* output{};Id resolved{},rig{},asset{};Verdict reason=Verdict::Unreadable;};
inline r21_enemy_evaluation::FiberValues<Lookup> lookups;
inline std::atomic<unsigned> selections{},activeLookups{},incomingScopes{};
inline r21_enemy_evaluation::FiberValues<Wire> incoming;
inline Context* Current(){return const_cast<Context*>(fibers.Current());}

inline bool Emit(Record& row){
    ErrorGuard guard;
    row.us=micros();
    const auto before=row;
    if(snapshot(row)){journal.Note(row);return true;}
    else if(const char* why=journal.ended?journal.ended(before):nullptr)journal.Closed(before,why);
    else journal.Lose(before,BindingLost,ActionEvidence|(before.event==Event::Selection?static_cast<unsigned>(EntryEvidence):0u));
    return false;
}
class Selection {
    Context frame_{};
    const Context* prior_{};
    bool installed_{};
public:
    Selection(Route route,void* args){
        if(!enabled.load(std::memory_order_relaxed)||!identify||!args)return;
        ErrorGuard guard;
        prior_=fibers.Current();
        if(prior_&&prior_->args==args)return; // AI/script call sites enter the same stock function.
        frame_.args=args;frame_.row.route=route;
        if(identify(args,frame_.row)){
            frame_.row.call=++sequence;
            frame_.row.parent=prior_?prior_->row.call:0;
            frame_.row.event=Event::Selection;Emit(frame_.row);
        }else if(!prior_)return;
        // An unrelated inner selection masks the outer human on this fiber.
        fibers.Set(&frame_);installed_=fibers.Current()==&frame_;
        if(installed_)++selections;else if(frame_.row.call)journal.Lose(frame_.row,BindingLost);else journal.Lost(BindingLost,ActionEvidence);
    }
    ~Selection(){
        if(!installed_)return;
        ErrorGuard guard;
        if(frame_.row.call&&!frame_.returned){
            frame_.row.event=Event::Returned;
            if(!frame_.stock){frame_.row.result=0;frame_.row.reason="selection did not reach the stock constructor";}
            Emit(frame_.row);
        }
        fibers.Set(prior_);--selections;
    }
    Selection(const Selection&)=delete;
};
inline Id SelectedHumanAttack(){
    if(!enabled.load(std::memory_order_relaxed)||!selections.load(std::memory_order_relaxed))return 0;
    ErrorGuard guard;const auto* c=Current();return c&&c->row.playerRole==1?c->row.move:0;
}
inline void Declined(const char* why){
    if(!enabled.load(std::memory_order_relaxed)||!selections.load(std::memory_order_relaxed))return;
    ErrorGuard guard;
    if(auto* c=Current();c&&c->row.call&&c->row.playerRole==1&&!*c->row.reason)c->row.reason=why;
}
enum SignedChannel : unsigned {PlayerStages=1,VictimStages,PolledStages};
template<class Move> inline Wire Signature(const Move& m,unsigned channel,bool issuerHost){
    return {m.episode,m.serial,m.phase.index,m.name,m.phase.root,m.phase.previous,m.spawner,m.ordinal,m.hostId,m.guestId,channel,issuerHost,m.npcAttacks};
}
struct Inbound {
    Wire stage{};const Wire* prior{};bool active{};
    template<class Move,class Link> Inbound(const Move& m,unsigned channel,const Link& link,Id attacker,Id defender){
        if(!enabled.load(std::memory_order_relaxed))return;
        ErrorGuard guard;stage=Signature(m,channel,!link.host);stage.attacker=attacker;stage.defender=defender;
        stage.target={link.hostBoot,link.joinBoot,link.run,link.encounter,m.spawner,m.ordinal,m.hostId,m.guestId};
        prior=incoming.Current();incoming.Set(&stage);active=incoming.Current()==&stage;
        if(active)++incomingScopes;else journal.Lost(BindingLost,ActionEvidence,stage.target);
    }
    ~Inbound(){if(active){ErrorGuard guard;incoming.Set(prior);--incomingScopes;}}
};
inline bool PublishedSnapshot(Record& row,Id move){
    const auto before=row;
    const bool same=snapshot(row)&&row.result&&row.resultGeneration==before.resultGeneration;
    if(same&&row.roles[0].ordered&&row.roles[0].allocation==row.result&&row.roles[0].move==move)return true;
    if(const char* why=journal.ended?journal.ended(before):nullptr){CountProbe(Probe::Binding,Verdict::Ended);journal.Closed(before,why);}
    else if(same&&row.roles[0].slotKnown&&before.roles[0].allocation!=before.result){
        CountProbe(Probe::Binding,row.roles[0].allocation?Verdict::OtherAction:Verdict::EmptyRole);
    }else{
        CountProbe(Probe::Binding,Verdict::Unreadable);
        journal.Lost(BindingLost,ActionEvidence,before.life,before.call,0,0,ClassOf(before));
    }
    return false;
}
inline void PolledDecline(Id attackerId,Id move,const char* reason){
    if(!enabled.load(std::memory_order_relaxed)||!attackerId||!move)return;
    ErrorGuard guard;auto r=journal.Action(attackerId,0,true,true);
    if(r&&r->playerRole==1&&r->move==move&&r->roles[0].id==attackerId){
        if(!PublishedSnapshot(*r,move))return;
        r->event=Event::Selector;r->reason=reason;r->us=micros();journal.Note(*r);
    }
}
template<class Move> inline void Sign(const Move& m,Id allocation,Id actor,unsigned channel=PlayerStages){
    if(m.episode&&m.serial&&!m.ended&&!m.npcAttacks)
        obs::Note(obs::Contact,"signed stage","channel episode serial move spawner ordinal host guest actorTag actionTag",
            {channel,m.episode,m.serial,m.name,m.spawner,m.ordinal,m.hostId,m.guestId,obs::Tag(actor),obs::Tag(allocation)});
    if(!enabled.load(std::memory_order_relaxed)||!m.episode||!m.serial||m.ended)return;
    ErrorGuard guard;
    auto* c=selections.load(std::memory_order_relaxed)?Current():nullptr;
    auto seen=c&&c->row.call?std::optional{c->row}:journal.Action(actor,allocation);
    if(!seen||seen->move!=m.name||(seen->playerRole==1)!=m.npcAttacks||seen->roles[0].actor!=actor||
       seen->life[4]!=m.spawner||seen->life[5]!=m.ordinal||seen->life[6]!=m.hostId||seen->life[7]!=m.guestId||
       (allocation&&seen->result&&seen->result!=allocation))return;
    if(!allocation){
        if(!PublishedSnapshot(*seen,m.name))return;
        allocation=seen->result;
    }
    seen->wire=Signature(m,channel,seen->host);if(c&&c->row.call==seen->call)c->row.wire=seen->wire;
    seen->result=allocation;seen->event=Event::Signed;Emit(*seen);
}
inline void (*actionBirth)(void*,std::uintptr_t){};
template<class Stock> inline std::uintptr_t Constructor(void* args,Stock original,const Wire& signedStage={}){
    const auto stock=[&](void* descriptor){
        const auto result=original(descriptor);
        if(result&&actionBirth){const auto saved=GetLastError();actionBirth(descriptor,result);SetLastError(saved);}
        return result;
    };
    if(!enabled.load(std::memory_order_relaxed)||!selections.load(std::memory_order_relaxed))return stock(args);
    const auto saved=GetLastError();
    auto* c=Current();
    if(!c||!c->row.call){SetLastError(saved);return stock(args);}
    // A substituted descriptor needs its own verified ordered cast.
    if(args!=c->args){
        Record selected{};
        if(!identify(args,selected)||selected.life!=c->row.life||selected.move!=c->row.move||
           selected.roles[0].slot!=c->row.roles[0].slot||selected.roles[1].slot!=c->row.roles[1].slot||
           selected.roles[0].generation!=c->row.roles[0].generation||selected.roles[1].generation!=c->row.roles[1].generation){
            c->row.reason="stock received different participants";SetLastError(saved);return stock(args);
        }
    }
    c->stock=true;
    const Wire* stage=&signedStage;
    if(!stage->serial&&incomingScopes.load(std::memory_order_relaxed))stage=incoming.Current();
    if(stage&&stage->serial&&stage->episode&&stage->move==c->row.move&&stage->npcFirst==(c->row.playerRole==1)&&
       stage->target==c->row.life&&stage->attacker==c->row.roles[0].actor&&stage->defender==c->row.roles[1].actor&&stage->spawner==c->row.life[4]&&stage->ordinal==c->row.life[5]&&
       stage->hostId==c->row.life[6]&&stage->guestId==c->row.life[7])c->row.wire=*stage;
    // The observer can substitute a private descriptor after selection. Measure the
    // two world inputs on the argument that is about to reach stock.
    std::array<float,2> forwarded{paired_facing::Missing,paired_facing::Missing};
    std::array<std::optional<std::array<float,3>>,2> positions{};
    if(boundFrame)for(unsigned i=0;i<2;++i){
        if(const auto pose=boundFrame(reinterpret_cast<Id>(args)+0x50+i*0x50)){
            positions[i]=std::array<float,3>{(*pose)[0],(*pose)[1],(*pose)[2]};
            forwarded[i]=paired_facing::Heading({(*pose)[3],(*pose)[4],(*pose)[5],(*pose)[6]});
        }
    }
    SetLastError(saved);
    const auto result=stock(args);const auto after=GetLastError();
    c->row.result=result;c->returned=true;c->row.event=Event::Returned;
    // Read both controller allocations immediately, before the owning hook can hand control back.
    auto observed=c->row;observed.event=Event::Returned;observed.constructorYaw=forwarded;observed.constructorPosition=positions;Emit(observed);c->row.resultGeneration=observed.resultGeneration;
    SetLastError(after);return result;
}
inline std::optional<Record> Active(Id actor,Id allocation=0,bool entity=false,bool* retired=nullptr,bool* addressOnly=nullptr){
    if(!enabled.load(std::memory_order_relaxed)||!actor)return {};
    if(selections.load(std::memory_order_relaxed)){
        if(const auto* c=Current();c&&c->row.call)
            for(const auto& r:c->row.roles)if((entity?r.id:r.actor)==actor&&(!allocation||!c->row.result||c->row.result==allocation))return c->row;
    }
    return journal.Action(actor,allocation,entity,false,retired,addressOnly);
}

inline r21_enemy_evaluation::FiberValues<Id> dispatch;
struct Dispatch {
    Id action{};const Id* previous{};bool set{};
    explicit Dispatch(Id value):action(value){
        if(!enabled.load(std::memory_order_relaxed))return;
        CountProbe(Probe::Dispatch,Verdict::Entered);
        ErrorGuard guard;previous=dispatch.Current();dispatch.Set(&action);set=dispatch.Current()==&action;
        CountProbe(Probe::Dispatch,set?Verdict::Recorded:Verdict::Fiber);
        if(!set)journal.Lost(BindingLost,ActionEvidence);
    }
    ~Dispatch(){if(set){ErrorGuard guard;dispatch.Set(previous);}}
};
inline void Contact(Id attacker,Id victim,Probe hook,bool watched){
    ErrorGuard guard;const auto* action=dispatch.Current();
    if(!action||!*action){CountProbe(hook,Verdict::NoDispatch,watched);return;}
    auto row=Active(attacker,*action);
    if(!row){CountProbe(hook,Verdict::NoAction,watched);return;}
    if(row->roles[0].actor!=attacker||row->roles[1].actor!=victim){CountProbe(hook,Verdict::OrderedPair,watched);return;}
    row->result=*action;row->event=Event::Contact;row->actor=victim;
    row->reason="stock melee dispatch and ordered hit receiver";
    CountProbe(hook,Emit(*row)?Verdict::Recorded:Verdict::Unreadable,watched);
}
}
