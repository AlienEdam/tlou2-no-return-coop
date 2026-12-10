#pragma once
#include "human_melee_trace.hpp"
#include "enemy_evaluation_fiber.hpp"

namespace standalone::human_melee_trace {
struct Context {void* args{};Record row{};bool stock{},returned{};};
inline r21_enemy_evaluation::FiberValues<Context> fibers;
inline bool (*identify)(void*,Record&){};
inline bool (*snapshot)(Record&){};
inline Id (*micros)(){};
inline std::optional<Pose> (*boundFrame)(Id){};
struct Lookup {Id actor{},clip{};unsigned result{};};
inline r21_enemy_evaluation::FiberValues<Lookup> lookups;
inline std::atomic<unsigned> selections{},activeLookups{};
inline Context* Current(){return const_cast<Context*>(fibers.Current());}

inline void Emit(Record& row){
    ErrorGuard guard;
    row.us=micros();
    if(snapshot(row))journal.Note(row);else journal.Lost(BindingLost);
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
        if(installed_)++selections;else journal.Lost(BindingLost);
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
template<class Move> inline Wire Signature(const Move& m){
    return {m.episode,m.serial,m.phase.index,m.name,m.phase.root,m.phase.previous,m.spawner,m.ordinal,m.hostId,m.guestId};
}
template<class Move> inline void Sign(const Move& m,Id allocation,Id actor){
    if(!enabled.load(std::memory_order_relaxed)||!allocation||!m.episode||!m.serial)return;
    ErrorGuard guard;
    auto* c=selections.load(std::memory_order_relaxed)?Current():nullptr;
    auto seen=c&&c->row.call?std::optional{c->row}:journal.Action(actor,allocation);
    if(!seen||seen->move!=m.name||seen->roles[0].actor!=actor||
       seen->life[4]!=m.spawner||seen->life[5]!=m.ordinal||seen->life[6]!=m.hostId||seen->life[7]!=m.guestId||
       (seen->result&&seen->result!=allocation))return;
    seen->wire=Signature(m);if(c&&c->row.call==seen->call)c->row.wire=seen->wire;
    seen->result=allocation;seen->event=Event::Signed;Emit(*seen);
}
template<class Stock> inline std::uintptr_t Constructor(void* args,Stock stock,const Wire& signedStage={}){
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
    if(signedStage.serial&&signedStage.episode&&signedStage.move==c->row.move&&
       signedStage.spawner==c->row.life[4]&&signedStage.ordinal==c->row.life[5]&&
       signedStage.hostId==c->row.life[6]&&signedStage.guestId==c->row.life[7])c->row.wire=signedStage;
    SetLastError(saved);
    const auto result=stock(args);const auto after=GetLastError();
    c->row.result=result;c->returned=true;c->row.event=Event::Returned;
    // Read both controller allocations immediately, before the owning hook can hand control back.
    auto observed=c->row;observed.event=Event::Returned;Emit(observed);
    SetLastError(after);return result;
}
inline std::optional<Record> Active(Id actor,Id allocation=0,bool entity=false){
    if(!enabled.load(std::memory_order_relaxed)||!actor)return {};
    if(selections.load(std::memory_order_relaxed)){
        if(const auto* c=Current();c&&c->row.call)
            for(const auto& r:c->row.roles)if((entity?r.id:r.actor)==actor&&(!allocation||!c->row.result||c->row.result==allocation))return c->row;
    }
    return journal.Action(actor,allocation,entity);
}

inline r21_enemy_evaluation::FiberValues<Id> dispatch;
struct Dispatch {
    Id action{};const Id* previous{};bool set{};
    explicit Dispatch(Id value):action(value){
        if(!enabled.load(std::memory_order_relaxed))return;
        ErrorGuard guard;previous=dispatch.Current();dispatch.Set(&action);set=dispatch.Current()==&action;
        if(!set)journal.Lost(BindingLost);
    }
    ~Dispatch(){if(set){ErrorGuard guard;dispatch.Set(previous);}}
};
inline void Contact(Id attacker,Id victim){
    if(!enabled.load(std::memory_order_relaxed)||!attacker||!victim)return;
    ErrorGuard guard;const auto* action=dispatch.Current();
    if(!action||!*action)return;
    auto row=Active(attacker,*action);
    if(!row||row->roles[0].actor!=attacker||row->roles[1].actor!=victim)return;
    row->result=*action;row->event=Event::Contact;row->actor=victim;
    row->reason="stock melee dispatch and ordered hit receiver";Emit(*row);
}
}
