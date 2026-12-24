#pragma once
#include "human_fire_contacts.hpp"
#include "enemy_evaluation.hpp"
#include "shield_state.hpp"
#include "retail_pins.hpp"
#include "third_party/minhook/include/MinHook.h"

namespace standalone::human_fire {
using Byte=std::uint8_t;
using GateFn=unsigned(__fastcall*)(Ptr,Byte);
using MotionFn=Byte(__fastcall*)(Ptr,Byte);
using Predicate=Byte(__fastcall*)(Ptr);
using AttemptFn=Ptr(__fastcall*)(Ptr,Ptr,Ptr,Byte);
inline GateFn stockGate{};
inline MotionFn stockMotion{};
inline Predicate stockEligibleContact{};
inline Journal<> journal;
inline std::atomic<Id> attempts{};

struct Frame {
    ev::Subject who{};
    animation::PlayerIdentity players{};
    Id publication{};
    bool missed{};
    Contacts contacts{};
    Decision row{};
    Ptr operand{},appraiser{},searchNode{};
    Candidate* candidate{};
    unsigned visited{};
    bool Miss(){
        if(!missed)journal.Miss();
        missed=true;
        return false;
    }
    // A suspended job must not accept a replacement, even with identical
    // handles. Check the original publication without retrying or repinning.
    bool CurrentPlayers(){
        if(missed)return false;
        if(!publication||!players.start||animation::playerIdentity.stamp.load()!=publication)return Miss();
        return true;
    }
    ev::Subject Subject(Ptr npc,Id now)const{
        return ev::ReadSubject(npc,now,[this](mem::Handle seat,Ptr body,unsigned run){
            return players.Matches(seat,body,run);
        });
    }
};
inline ev::FiberValues<Frame*> frames;
inline Frame* Current(Stage stage){
    const auto* slot=frames.Current();
    return slot&&*slot&&(*slot)->row.stage==stage?*slot:nullptr;
}
inline bool Scope(Frame& f,Ptr npc,Id now,ev::Subject& who,runner_approach::Subject& life){
    if(!npc||native_join::practiceProfile||!ev::roster.Version()||enemy_animation::Family(npc)!=2)return false;
    Byte flags{};
    if(!mem::Read(npc+0x9fc,flags)||(flags&2))return false;
    if(!f.publication)f.publication=animation::playerIdentity.Read(f.players);
    if(!f.CurrentPlayers())return false;
    who=f.Subject(npc,now);
    if(!f.CurrentPlayers()||!who)return false;
    const auto link=enemies::channel.TryContext(now);
    nr_enemy::View v{};Ptr health{};float hp{};
    if(!link.host||!link.Fresh(now)||!enemies::book.TryObserveLocal(who.enemy.id,v)||!r15_awareness::Paired(v,link)||
       v.key.id!=who.enemy.id||v.peerKilled||!v.AdmitsBody(who.enemy.id,who.enemy.handle,who.enemy.generation)||
       !guest_combat::ReadHealth(mem::game,ev::Actor(who.enemy),npc,0,health,hp)||hp<=0)return false;
    life={link.hostBoot,link.joinBoot,v.key.id,v.peerId,link.run,link.encounter,v.key.book,v.key.occurrence,true,v.key.spawner};
    return true;
}
inline bool Begin(Frame& f,Ptr npc,Stage stage){
    auto& d=f.row;d.at=GetTickCount64();d.stage=stage;
    if(!Scope(f,npc,d.at,f.who,d.life)){
        if(f.who)f.Miss();
        return false;
    }
    d.generation=f.who.enemy.generation;d.frame=enemies::WaveFrame();
    f.contacts=Snapshot(mem::game,f.who,d);
    return d.Valid()?f.CurrentPlayers():f.Miss();
}
inline void Complete(Frame& f){
    if(!f.CurrentPlayers())return;
    if(!f.who||enemies::WaveFrame()!=f.row.frame||
       f.Subject(f.who.enemy.body,GetTickCount64())!=f.who){f.Miss();return;}
    if(!f.CurrentPlayers())return;
    journal.Record(f.row);
}
inline void Poll(Ptr npc,const runner_approach::HumanPoll& sample){
    const auto error=GetLastError();
    Frame f{};
    if(Begin(f,npc,Stage::Poll)){
        if(sample.subject==f.row.life&&sample.generation==f.row.generation){
            f.row.Poll(sample);Complete(f);
        }else journal.Miss();
    }
    SetLastError(error);
}
inline bool InputAvailable(Ptr player){
    Ptr table{};std::array<float,4> vector{};
    return mem::Read(player,table)&&table==mem::game+tw_player_locator::PlayerVtable&&
        mem::Read(player+0x4cb0+0xd0,vector)&&std::all_of(vector.begin(),vector.end(),
            [](float v){return std::isfinite(v)&&std::abs(v)<=2.f;});
}
inline bool HolderAvailable(Ptr player){
    const auto held=shield_trace::Holder(player);
    return (held.state==shield_trace::Yes||held.state==shield_trace::No)&&
        hs::Method(mem::game+0x2d1d550,0x70,mem::game+0xea9870);
}
inline bool Recheck(Frame& f,ev::Subject& current){
    if(!f.CurrentPlayers())return false;
    const auto& who=f.who;
    if(f.operand!=who.partner.body||f.row.selected!=2||f.row.contactTarget!=2||
       coop_revive_target::active.load(std::memory_order_acquire)||enemies::WaveFrame()!=f.row.frame)return false;
    if(f.row.stage==Stage::Motion?!InputAvailable(who.partner.body):!HolderAvailable(who.partner.body))return false;
    runner_approach::Subject life{};
    return Scope(f,who.enemy.body,GetTickCount64(),current,life)&&life==f.row.life&&current==who&&
        StillSelected(mem::game,who,f.contacts)&&enemies::WaveFrame()==f.row.frame&&f.CurrentPlayers();
}
// Only these two direct calls consume a local player's state for the chosen
// target. The context provider, its null check, and all other callers stay stock.
template<Stage S> Ptr ReadContext(Ptr(__fastcall* get)()){
    const auto stock=get();
    const auto error=GetLastError();Ptr chosen=stock;
    if(auto* f=Current(S)){
        ev::Subject current{};
        const bool ok=stock==f->who.host.body&&Recheck(*f,current);
        chosen=Participant(stock,f->who,current,f->row,f->operand,ok);
        f->row.context=SeatAt(f->who,stock);
        (S==Stage::Motion?f->row.input:f->row.shield)=SeatAt(f->who,chosen);
    }
    SetLastError(error);return chosen;
}
template<Stage S> Ptr __fastcall Context(){
    return ReadContext<S>(reinterpret_cast<Ptr(__fastcall*)()>(mem::game+0xdabea0));
}
inline Ptr __fastcall MotionTarget(Ptr body){
    const auto actor=reinterpret_cast<Ptr(__fastcall*)(Ptr)>(mem::game+0x1ce5c80)(body);
    const auto error=GetLastError();
    if(auto* f=Current(Stage::Motion)){
        f->operand=actor==body?actor:0;f->row.checked=SeatAt(f->who,actor);
    }
    SetLastError(error);return actor;
}
template<Ptr Rva,int Decision::*Field> Byte __fastcall Single(Ptr object){
    const auto value=reinterpret_cast<Predicate>(mem::game+Rva)(object);const auto error=GetLastError();
    if(auto* f=Current(Stage::Gate))f->row.*Field=int(value);
    SetLastError(error);return value;
}
inline Byte __fastcall Visibility(Ptr npc,Ptr target,float limit){
    const auto value=reinterpret_cast<Byte(__fastcall*)(Ptr,Ptr,float)>(mem::game+0x4db3d0)(npc,target,limit);
    const auto error=GetLastError();
    if(auto* f=Current(Stage::Gate);f&&f->who.enemy.body==npc){
        f->row.visibility=int(value);f->row.checked=SeatAt(f->who,target);
    }
    SetLastError(error);return value;
}
inline Byte __fastcall Forced(Ptr npc,Ptr target,Ptr log){
    const auto value=reinterpret_cast<Byte(__fastcall*)(Ptr,Ptr,Ptr)>(mem::game+0x4e9b90)(npc,target,log);
    const auto error=GetLastError();
    if(auto* f=Current(Stage::Gate);f&&f->who.enemy.body==npc){
        f->row.forced=int(value);f->row.checked=SeatAt(f->who,target);f->operand=target;
    }
    SetLastError(error);return value;
}
inline Byte __fastcall Facing(Ptr npc,Ptr point){
    const auto value=reinterpret_cast<Byte(__fastcall*)(Ptr,Ptr)>(mem::game+0x4e8100)(npc,point);
    const auto error=GetLastError();
    if(auto* f=Current(Stage::Gate);f&&f->who.enemy.body==npc)f->row.facing=int(value);
    SetLastError(error);return value;
}

// Observe the stock coordinator's second pass. A contact can be in the
// search set yet fail its eligibility test, be filtered before rating, or
// receive a veto from the appraiser. Never run another appraisal.
inline Ptr __fastcall SearchNode(Ptr component,Ptr keyAt){
    const auto node=reinterpret_cast<Ptr(__fastcall*)(Ptr,Ptr)>(mem::game+0x6c8b90)(component,keyAt);
    const auto error=GetLastError();
    if(auto* f=Current(Stage::Search)){
        f->candidate=nullptr;f->searchNode=node;++f->visited;
        Key key{};
        if(f->contacts.complete&&component==f->contacts.component&&mem::Read(keyAt,key)&&key.Valid()){
            for(unsigned i=0;i<2;++i){
                const auto& rec=f->contacts.player[i];
                if(!rec.node||!rec.key.Same(key))continue;
                auto& c=i?f->row.p2:f->row.p1;
                if(c.search!=Search::Absent){c.search=Search::Ambiguous;break;}
                if(!node){c.search=Search::Unresolved;break;}
                if(node!=rec.node){c.search=Search::Ambiguous;break;}
                Byte type{};
                if(!mem::Read(node+0xd0,type)){c.search=Search::Unknown;break;}
                if(!(type&2)){c.search=Search::NonEntity;break;}
                c.search=Search::Listed;f->candidate=&c;break;
            }
        }
    }
    SetLastError(error);return node;
}
inline Byte __fastcall EligibleContact(Ptr node){
    const auto value=stockEligibleContact(node);
    if(!frames.Any())return value;
    const auto error=GetLastError();
    if(auto* f=Current(Stage::Search);f&&f->candidate&&node==f->searchNode&&f->candidate->search==Search::Listed)
        f->candidate->search=value?Search::Filtered:Search::Ineligible;
    SetLastError(error);return value;
}
inline float __fastcall Rate(Ptr appraiser,Ptr node,Ptr settings,Ptr log){
    const auto value=reinterpret_cast<float(__fastcall*)(Ptr,Ptr,Ptr,Ptr)>(mem::game+0x6cce80)(appraiser,node,settings,log);
    const auto error=GetLastError();
    if(auto* f=Current(Stage::Search);f&&f->candidate&&f->appraiser==appraiser&&f->searchNode==node)
        f->candidate->Rate(value);
    SetLastError(error);return value;
}
struct SearchCall {
    Ptr appraiser{};unsigned count{};Ptr costs{},keys{},extra{};
    static void __fastcall Run(void* raw){
        const auto& c=*static_cast<SearchCall*>(raw);
        reinterpret_cast<void(__fastcall*)(Ptr,unsigned,Ptr,Ptr,Ptr)>(mem::game+0x6d2220)(c.appraiser,c.count,c.costs,c.keys,c.extra);
    }
};
inline void SearchContacts(SearchCall& call,ev::FiberValues<Frame*>::Job run){
    const auto error=GetLastError();
    const auto appraiser=call.appraiser;
    Frame f{};Frame* active=&f;mem::Handle actor{};Ptr component{};
    const bool live=ev::roster.Version()&&appraiser&&mem::Read(appraiser,actor)&&Begin(f,mem::Resolve(actor),Stage::Search)&&
        mem::Read(f.who.enemy.body+0x3060,component)&&component==appraiser;
    f.appraiser=appraiser;f.row.count=call.count;
    if(f.contacts.complete)f.row.p1.search=f.row.p2.search=Search::Absent;
    SetLastError(error);frames.Within(live?&active:nullptr,run,&call);
    const auto last=GetLastError();
    if(live){
        if(f.visited!=call.count)f.row.p1.search=f.row.p2.search=Search::Unknown;
        Complete(f);
    }
    SetLastError(last);
}
inline void __fastcall Appraise(Ptr appraiser,unsigned count,Ptr costs,Ptr keys,Ptr extra){
    SearchCall call{appraiser,count,costs,keys,extra};
    SearchContacts(call,&SearchCall::Run);
}
struct CheckCall {
    Ptr npc{};Byte mode{};Stage stage{};unsigned result{};
    static void __fastcall Run(void* raw){
        auto& c=*static_cast<CheckCall*>(raw);
        c.result=c.stage==Stage::Gate?stockGate(c.npc,c.mode):stockMotion(c.npc,c.mode);
    }
};
inline unsigned Check(Ptr npc,Byte mode,Stage stage){
    const auto error=GetLastError();
    Frame f{};Frame* active=&f;const bool live=Begin(f,npc,stage);
    CheckCall call{npc,mode,stage};f.row.mode=mode;
    SetLastError(error);frames.Within(live?&active:nullptr,&CheckCall::Run,&call);
    const auto last=GetLastError();
    if(live){f.row.result=int(call.result);Complete(f);}
    SetLastError(last);return call.result;
}
inline unsigned __fastcall Eligibility(Ptr npc,Byte mode){return Check(npc,mode,Stage::Gate);}
inline Byte __fastcall Motion(Ptr npc,Byte mode){return Byte(Check(npc,mode,Stage::Motion));}

struct AttemptCall {
    AttemptFn fn{};Ptr npc{},target{},options{};Byte flags{};Ptr result{};
    static void __fastcall Run(void* raw){
        auto& c=*static_cast<AttemptCall*>(raw);
        c.result=c.fn(c.npc,c.target,c.options,c.flags);
    }
};
inline Ptr Attempt(AttemptFn stock,Ptr npc,Ptr target,Ptr options,Byte flags){
    const auto error=GetLastError();
    Frame f{};Frame* active=&f;const bool live=Begin(f,npc,Stage::Attempt);
    if(live){f.row.checked=SeatAt(f.who,target);f.row.attempt=++attempts;f.row.emissions=0;}
    AttemptCall call{stock,npc,target,options,flags};
    SetLastError(error);frames.Within(live?&active:nullptr,&AttemptCall::Run,&call);
    const auto last=GetLastError();
    if(live){f.row.result=int(call.result&255);Complete(f);}
    SetLastError(last);return call.result;
}
inline void Weapon(Ptr npc,Ptr args,Id serial){
    const auto error=GetLastError();
    auto* parent=Current(Stage::Attempt);
    if(parent&&parent->who.enemy.body==npc)++parent->row.emissions;
    Frame f{};
    if(Begin(f,npc,Stage::Emit)){
        mem::Handle source{},aimed{};
        if(args&&mem::Read(args+0x40,source)&&source.slot==f.who.enemy.handle&&
           source.generation==f.who.enemy.generation&&mem::Resolve(source)==npc){
            f.row.serial=serial;
            if(parent&&parent->who==f.who&&parent->row.SameFrame(f.row))f.row.attempt=parent->row.attempt;
            if(mem::Read(args+0x50,aimed))Aimed(f.who,aimed,f.row);
            else f.row.finalSeat=-1;
            Complete(f);
        }else journal.Miss();
    }
    SetLastError(error);
}
template<class Hook> bool Prepare(Ptr base,Hook hook){
    if(!base||!frames.Prepare())return false;
    const auto site=[base](Ptr rva,Ptr callee,auto callback){
        return MH_CreateCallHook(reinterpret_cast<void*>(base+rva),reinterpret_cast<void*>(base+callee),
                                 reinterpret_cast<void*>(callback))==MH_OK;
    };
    if(!hook(0x4e82e0,&Eligibility,stockGate)||!hook(0x4e8be0,&Motion,stockMotion)||
       !hook(0x6b9f40,&EligibleContact,stockEligibleContact)||
       !site(0x694dd5,0x6d2220,&Appraise)||!site(0x6d2485,0x6c8b90,&SearchNode)||!site(0x6d2588,0x6cce80,&Rate)||
       !site(0x4e869c,0x4e2090,&Single<0x4e2090,&Decision::obstruction>)||!site(0x4e884c,0x4db3d0,&Visibility)||
       !site(0x4e8860,0x5d4910,&Single<0x5d4910,&Decision::threshold>)||!site(0x4e8876,0x4e9b90,&Forced)||
       !site(0x4e8917,0x4e8100,&Facing)||!site(0x4e8c36,0x1ce5c80,&MotionTarget)||
       !site(0x4e8e5d,0xdabea0,&Context<Stage::Motion>)||!site(0x4e892a,0xdabea0,&Context<Stage::Gate>)){
        frames.Close();return false;
    }
    observePoll=&Poll;return true;
}
}
