#pragma once
#include <deque>
#include <mutex>
#include <string_view>
#include "player_hit_feedback_native.hpp"
#include "off_guard.hpp"
#include "enemy_stun.hpp"
#include "melee_camera.hpp"
#include "tw_player_paired.hpp"

namespace standalone::stunned_runner_prompt {
namespace mem=native_join::native;
using Id=std::uint64_t;
using Pin=encounter_start_pin::Target;
inline constexpr std::uintptr_t Presenter=0xed00e0,LabelsReady=0xed04aa,CacheTail=0xed08fb;
inline constexpr Id GrabLabel=0x15ccd10d148166afULL,StrikeLabel=0x6ecd5c09e080c29dULL;
inline constexpr std::array Pins{
    Pin{"owner, selected target, reach, both choices and their input handlers",Presenter,0x8a2,0x643f711c32e66984ULL},
    Pin{"both contextual labels selected",LabelsReady,32,0xa39ec372bc24619aULL},
    Pin{"stock contextual strike input name",0xe8efb0,32,0x0a160ae88505a23cULL},
    Pin{"stock target-cache update after contextual choices",CacheTail,32,0xa7d1cd2c2546035aULL},
};
using CheckFn=bool(__fastcall*)(std::uintptr_t,std::uintptr_t,Id,Id);
extern "C" CheckFn NrStunnedPromptCheck;
extern "C" void* NrStunnedPromptStock;
extern "C" void* NrStunnedPromptSkip;
extern "C" void NrStunnedPromptDispatch();
inline std::atomic<Id> skipped{},discarded{},clearFaults{};

inline void RecordPhysicalMelee(Id pad,bool pressed,bool contextual){
    const auto physical=mem::Player(0);
    if(!physical||pad!=physical+0x4cb0||!enemies::worldActive.load())return;
    const auto scope=enemies::scopeVersion.load();
    const auto link=enemies::channel.Raw();
    if(!scope||link.host||!link.Fresh(GetTickCount64()))return;
    static std::mutex guard;static std::array<enemy_stun::ButtonEdge,2> buttons;
    {std::lock_guard lock(guard);auto& button=buttons[contextual];
     const bool first=button.scope!=scope||button.actor!=physical||!button.known;
     if(!button.Rise(scope,physical,pressed)&&!(contextual&&first&&pressed))return;}
    Id controller{},owner{},table{};mem::Handle target{};
    enemy_stun::Target who{};unsigned generation{};std::uint16_t queued{};
    const char* outcome="guest melee pressed, no verified controller target";
    if(mem::Read(physical+0x3108,controller)&&controller&&mem::Read(controller,table)&&
       table==mem::game+tw_player_paired::ControllerTable&&mem::Read(controller+0x118,owner)&&owner==physical&&
       mem::Read(controller+0x1530,target)){
        mem::Read(controller+0x15a3,queued);
        const auto body=mem::Resolve(target);const auto actor=guest_combat::Identify(body);
        if(body&&body!=physical&&body!=mem::Player(1)&&actor.id&&actor.handle.generation==target.generation&&mem::Resolve(target)==body&&actor.Matches(body)){
            const auto row=enemies::FindLocal(actor.id);
            if(r97_melee::Bound(row)&&row.key.id==actor.id&&actor.Matches(body)){
                who={row.key.spawner,row.peerId,actor.id,row.key.occurrence};generation=target.generation;
                outcome=infected_archetype::Clicker(who.spawner)?"guest melee pressed against clicker":"guest melee pressed against other occurrence";
            }
        }
    }
    if(contextual)outcome=generation?(infected_archetype::Clicker(who.spawner)?
        "stock contextual strike input on clicker":"stock contextual strike input on other occurrence"):
        "stock contextual strike input without verified target";
    if(scope==enemies::scopeVersion.load()&&mem::Player(0)==physical)
        enemy_stun::meleeInputs.Put(enemy_stun::SubjectOf(who,link,generation),outcome,0,0,queued);
}
inline void PhysicalMeleeSample(Id pad,bool pressed){RecordPhysicalMelee(pad,pressed,false);}
using InputRead=bool(__fastcall*)(Id,Id,bool);
inline InputRead stockInput{};
inline bool __fastcall ContextualStrike(Id pad,Id symbol,bool mode){
    const bool pressed=stockInput(pad,symbol,mode);
    if(!mode&&symbol==0xb7cdaeb146f30125ULL){
        const auto saved=GetLastError();RecordPhysicalMelee(pad,pressed,true);SetLastError(saved);
    }
    return pressed;
}
struct PresenterEvidence {
    Id scope{},ownerId{},targetId{};
    std::uintptr_t controller{},ownerBody{},targetBody{};
    const char* check{};
    bool operator==(const PresenterEvidence&)const=default;
};
inline std::mutex presenterLock;
inline std::deque<PresenterEvidence> presenterRows;
inline void NotePresenter(std::uintptr_t controller,std::uintptr_t target,std::uintptr_t ownerBody,const char* check){
    if(!ownerBody&&controller)mem::Read(controller+0x118,ownerBody);
    PresenterEvidence row{enemies::scopeVersion.load(),guest_combat::Identify(ownerBody).id,guest_combat::Identify(target).id,
                          controller,ownerBody,target,check};
    std::lock_guard guard(presenterLock);
    if(!presenterRows.empty()&&presenterRows.back()==row)return;
    if(presenterRows.size()==64)presenterRows.pop_front();
    presenterRows.push_back(row);
}
inline std::string PresenterJson(){
    std::lock_guard guard(presenterLock);std::ostringstream out;out<<'[';bool first=true;
    for(const auto& row:presenterRows){
        if(!first)out<<',';first=false;
        out<<"{\"scope\":"<<row.scope<<",\"controller\":"<<row.controller<<",\"ownerBody\":"<<row.ownerBody
           <<",\"targetBody\":"<<row.targetBody<<",\"ownerId\":"<<row.ownerId<<",\"targetId\":"<<row.targetId
           <<",\"firstGuard\":\""<<row.check<<"\"}";
    }
    out<<']';return out.str();
}
struct Request {
    Id scope{};
    std::uintptr_t owner{},physical{};
    guest_combat::Actor actor{};
    mem::Handle target{};
    nr_enemy::Key key{};
    Id peer{};
    std::uint16_t queued{};
    bool operator==(const Request&)const=default;
};
template<class Lookup>
std::optional<Request> Read(std::uintptr_t controller,std::uintptr_t target,Lookup& lookup,const char** outcome=nullptr,std::uintptr_t* observedOwner=nullptr){
    const auto failed=[&](const char* check){if(outcome)*outcome=check;return std::optional<Request>{};};
    Request r{};
    r.scope=enemies::scopeVersion.load(std::memory_order_acquire);
    std::uintptr_t table{},ownerController{};
    if(!controller)return failed("controller unavailable");
    if(!target)return failed("target unavailable");
    if(!r.scope)return failed("scope unavailable");
    if(!player_feedback::Active())return failed("ordinary co-op feedback inactive");
    if(!mem::Read(controller+0x118,r.owner))return failed("controller owner unreadable");
    if(observedOwner)*observedOwner=r.owner;
    if(!r26_melee_camera::IsRemoteRequester(r.owner))return failed(r.owner&&r.owner==mem::Player(0)?"physical requester":"requester is not the current partner");
    if(!mem::Read(r.owner+0x3108,ownerController))return failed("owner controller unreadable");
    if(ownerController!=controller)return failed("owner controller changed");
    if(!mem::Read(controller,table)||table!=mem::game+tw_player_paired::ControllerTable)return failed("controller type unconfirmed");
    r.physical=mem::Player(0);
    if(!r.physical)return failed("physical seat unavailable");
    if(r.physical==r.owner||r.physical==target||r.owner==target)return failed("owner and target seats overlap");
    if(!mem::Read(controller+0x1530,r.target)||mem::Resolve(r.target)!=target)return failed("controller target handle changed");
    if(!r20_off_guard::Infected(target))return failed("target is not infected");
    r.actor=guest_combat::Identify(target);
    if(!r.actor.id||r.target.generation!=r.actor.handle.generation)return failed("target entity or generation changed");
    const auto view=lookup(r.actor.id);
    if(!r97_melee::Bound(view))return failed("target roster pair unavailable");
    if(view.key.id!=r.actor.id)return failed("roster and target entity differ");
    if(!infected_archetype::Runner(view.key.spawner))return failed("target is not a runner occurrence");
    if(view.killed||view.peerKilled||view.guestDeathReported)return failed("runner death recorded");
    if(!mem::Read(controller+0x15a3,r.queued))return failed("queued inputs unreadable");
    r.key=view.key;r.peer=view.peerId;
    if(!r.actor.Matches(target)||mem::Resolve(r.target)!=target||mem::Player(0)!=r.physical||
       mem::Player(1)!=r.owner||!player_feedback::Active()||r.scope!=enemies::scopeVersion.load(std::memory_order_acquire))return failed("final actor or route readback changed");
    return r;
}
template<class Lookup>
bool Guard(std::uintptr_t controller,std::uintptr_t target,Id grab,Id strike,Lookup lookup){
    if(grab!=GrabLabel||strike!=StrikeLabel)return false;
    const auto error=GetLastError();
    const char* outcome="verified partner requester";
    std::uintptr_t observedOwner{};
    const auto first=Read(controller,target,lookup,&outcome,&observedOwner);
    const bool partner=first&&first==Read(controller,target,lookup,&outcome);
    if(first&&!partner&&std::string_view(outcome)=="verified partner requester")outcome="presenter changed during readback";
    if(partner){
        // The stock controller reads and clears this same pair of queued input bytes.
        if(first->queued){
            if(mem::Write(controller+0x15a3,std::uint16_t{}))
                discarded.fetch_add(unsigned((first->queued&0xff)!=0)+unsigned((first->queued>>8)!=0),std::memory_order_relaxed);
            else ++clearFaults;
        }
        ++skipped;
    }
    NotePresenter(controller,target,observedOwner,outcome);
    SetLastError(error);return partner;
}
inline bool __fastcall Check(std::uintptr_t controller,std::uintptr_t target,Id grab,Id strike){
    return Guard(controller,target,grab,strike,enemies::FindLocal);
}
inline bool Prepare(std::uintptr_t base){
    for(const auto& pin:Pins)if(!enemies::Matches(base,pin))return false;
    stockInput=reinterpret_cast<InputRead>(base+retail::meleeCommandRead);
    if(MH_CreateCallHook(reinterpret_cast<void*>(base+0xed0789),reinterpret_cast<void*>(stockInput),reinterpret_cast<void*>(&ContextualStrike))!=MH_OK)return false;
    NrStunnedPromptCheck=&Check;NrStunnedPromptSkip=reinterpret_cast<void*>(base+CacheTail);
    return MH_CreateHook(reinterpret_cast<void*>(base+LabelsReady),reinterpret_cast<void*>(&NrStunnedPromptDispatch),&NrStunnedPromptStock)==MH_OK;
}
inline std::string Stats(){
    std::ostringstream out;
    out<<"{\"partnerChoicesSkipped\":"<<skipped<<",\"queuedInputsDiscarded\":"<<discarded
       <<",\"queueClearFaults\":"<<clearFaults<<",\"bothLabelsSelected\":"<<PresenterJson()<<"}";
    return out.str();
}
}
