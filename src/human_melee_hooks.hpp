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
inline std::atomic<unsigned> selections{};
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
inline void Declined(const char* why){
    if(!enabled.load(std::memory_order_relaxed)||!selections.load(std::memory_order_relaxed))return;
    ErrorGuard guard;
    if(auto* c=Current();c&&c->row.call&&c->row.playerRole==1&&!*c->row.reason)c->row.reason=why;
}
template<class Move> inline Wire Signature(const Move& m){
    return {m.episode,m.serial,m.phase.index,m.name,m.phase.root,m.phase.previous};
}
template<class Move> inline void Sign(const Move& m,Id allocation){
    if(!enabled.load(std::memory_order_relaxed)||!selections.load(std::memory_order_relaxed))return;
    ErrorGuard guard;
    auto* c=Current();
    if(!c||!c->row.call||!allocation||!m.episode||!m.serial||c->row.move!=m.name||
       c->row.life[4]!=m.spawner||c->row.life[5]!=m.ordinal||c->row.life[6]!=m.hostId||c->row.life[7]!=m.guestId)return;
    if(c->row.result&&c->row.result!=allocation)return;
    c->row.wire=Signature(m);
    auto event=c->row;event.result=allocation;event.event=Event::Signed;Emit(event);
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
    if(signedStage.serial&&signedStage.episode&&signedStage.move==c->row.move)c->row.wire=signedStage;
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
            for(const auto& r:c->row.roles)if((entity?r.id:r.actor)==actor)return c->row;
    }
    return journal.Action(actor,allocation,entity);
}
}
