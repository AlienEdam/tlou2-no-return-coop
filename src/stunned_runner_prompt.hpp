#pragma once
#include <memory>
#include <deque>
#include <mutex>
#include <string_view>
#include "player_hit_feedback_native.hpp"
#include "clicker_strike_search.hpp"
#include "off_guard.hpp"
#include "enemy_stun.hpp"
#include "clicker_strike_choice.hpp"
#include "grab_choice.hpp"
#include "ordinary_transition.hpp"
#include "tw_player_root_commit.hpp"
#include "melee_camera.hpp"
#include "tw_player_paired.hpp"
#include "struggle_release.hpp"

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
    Pin{"physical presenter requests the stock contextual candidate",0xed0158,5,0xd5856a06007e214cULL},
    Pin{"candidate range reads the remote stun fact",0xec5474,0x88,0xacc28ecce658c01bULL},
    Pin{"candidate options read the same remote stun fact",0xec38f0,0x32,0xf863761dfc75a44bULL},
    Pin{"native stun or separate fact and physical strike option at label selection",0xed0440,0x6a,0x1b9bbff293c4322cULL},
};
enum class Route : unsigned {Stock,SkipPartner,AddStrike};
struct StockCandidate {mem::Handle target{};std::uint8_t options{};};
static_assert(offsetof(StockCandidate,options)==0x10);
using CheckFn=Route(__fastcall*)(std::uintptr_t,std::uintptr_t,Id,Id,const StockCandidate*,unsigned);
extern "C" CheckFn NrStunnedPromptCheck;
extern "C" void* NrStunnedPromptStock;
extern "C" void* NrStunnedPromptSkip;
extern "C" void NrStunnedPromptDispatch();
inline std::atomic<Id> skipped{},discarded{},clearFaults{};

inline std::optional<clicker_strike_choice::UnboundReadback> UnboundPress(const enemy_stun::Subject& room,Id physical){
    const auto recent=enemy_stun::journal.TryLastGuestReadback(room);
    if(!recent)return {};
    clicker_strike_choice::UnboundReadback sample{recent->subject,recent->tick};
    const auto actor=recent->readbackActor;
    const auto enemy=mem::Resolve(actor.handle);
    const auto player=guest_combat::Identify(physical);
    const auto bound=[&]{return player.id&&physical==mem::Player(0)&&player.Matches(physical)&&enemy&&
        enemy!=physical&&enemy!=mem::Player(1)&&actor.Matches(enemy);};
    sample.measured=bound()&&stun_finder::Position(physical,sample.player)&&
                    stun_finder::Position(enemy,sample.enemy)&&bound();
    return sample;
}
inline void RecordPhysicalMelee(Id pad,bool pressed,bool contextual){
    const auto physical=mem::Player(0);
    if(!physical||pad!=physical+0x4cb0||!enemies::worldActive.load())return;
    const auto scope=enemies::scopeVersion.load();
    const auto link=enemies::channel.Raw();
    if(!scope||native_join::practiceProfile||(link.host&&!clicker_strike_search::enabled)||!link.Fresh(GetTickCount64()))return;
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
            const auto row=enemies::FindActor(actor);
            if(r97_melee::Bound(row)&&row.key.id==actor.id&&actor.Matches(body)){
                who={row.key.spawner,link.host?actor.id:row.peerId,link.host?row.peerId:actor.id,row.key.occurrence};generation=target.generation;
                outcome=infected_archetype::Clicker(who.spawner)?"guest melee pressed against clicker":"guest melee pressed against other occurrence";
            }
        }
    }
    if(contextual)outcome=generation?(infected_archetype::Clicker(who.spawner)?
        "stock contextual strike input on clicker":"stock contextual strike input on other occurrence"):
        "stock contextual strike input without verified target";
    if(scope==enemies::scopeVersion.load()&&mem::Player(0)==physical){
        const auto subject=enemy_stun::SubjectOf(who,link,generation);
        if(!link.host)enemy_stun::meleeInputs.Put(subject,outcome,0,0,queued);
        const auto tick=GetTickCount64();
        const bool clicker=generation&&infected_archetype::Clicker(who.spawner);
        if(clicker&&clicker_strike_search::enabled)clicker_strike_search::Arm({scope,link.hostBoot,link.joinBoot,who.spawner,who.hostId,who.guestId,tick,
            link.run,link.encounter,who.ordinal,mem::Seat(0),target,link.host});
        std::optional<stun_finder::Press> press;
        if(clicker_strike_search::enabled&&(link.host||!generation||clicker))
            press=stun_finder::ReadPress(link,scope,tick,physical);
        if(!generation||clicker||(press&&!press->copies.empty()))
            clicker_strike_choice::journal.Press(subject,scope,controller,tick,ordinary_transition::Frame(),contextual,
                !link.host&&!generation&&clicker_strike_search::enabled?UnboundPress(subject,physical):std::nullopt,
                std::move(press));
        stun_inputs::Press({guest_combat::Scope(link),scope,tick,ordinary_transition::Frame(),controller,link.host,
            contextual?stun_inputs::Button::Context:stun_inputs::Button::Strike,{},{},link.host?who.hostId:who.guestId,generation});
    }
}
using ChooseTarget=void*(__fastcall*)(Id,void*);
inline ChooseTarget stockChooseTarget{};
inline void* __fastcall ObserveTarget(Id controller,void* output){
    const auto before=GetLastError();
    Id physicalOwner{};
    const auto scope=enemies::scopeVersion.load();
    const auto active=[]{return guest_combat::activeGuest.load()||(clicker_strike_search::enabled&&guest_combat::activeHost.load());};
    const bool trace=clicker_strike_search::enabled&&((active()&&enemies::worldActive.load())||grab_choice::Solo())&&
        !native_join::practiceProfile&&controller&&output&&mem::Read(controller+0x118,physicalOwner)&&
        physicalOwner&&physicalOwner==mem::Player(0);
    const bool watch=stun_observation::Searching(GetTickCount64())&&controller&&output;
    stun_finder::Pass pass{controller};pass.valuesOnly=!trace;
    pass.queryUnavailable=!clicker_strike_search::enabled;
    void* result{};
    auto call=[&]{result=stockChooseTarget(controller,output);};
    SetLastError(before);
    stun_finder::passes.Within((trace||watch)?&pass:nullptr,[](void* p){(*static_cast<decltype(call)*>(p))();},&call);
    if(watch){
        melee_trace::ErrorState preserve;
        stun_finder::Summary(pass,scope,guest_combat::activeHost.load());
    }
    if((!active()||!enemies::worldActive.load()||native_join::practiceProfile)&&!trace)return result;
    melee_trace::ErrorState preserve;
    Id owner{},actual{};const auto physical=mem::Player(0);
    if(!physical||!controller||!output||!mem::Read(controller+0x118,owner)||owner!=physical||
       !mem::Read(physical+0x3108,actual)||actual!=controller)return result;
    StockCandidate candidate{};
    if(!mem::Read(reinterpret_cast<Id>(output),candidate))return result;
    const auto actor=guest_combat::Identify(mem::Resolve(candidate.target));
    if(trace&&scope==enemies::scopeVersion.load()&&owner==physicalOwner)
        grab_choice::journal.Find({scope,ordinary_transition::Frame(),GetTickCount64(),controller,0,0,actor,{},
            candidate.options,candidate.target.slot!=0,false,pass},guest_combat::activeHost.load());
    if(!enemies::worldActive)return result;
    const clicker_strike_choice::Candidate found{enemies::scopeVersion.load(),controller,GetTickCount64(),
        ordinary_transition::Frame(),actor.id,candidate.target.generation,candidate.options,candidate.target.slot!=0,
        trace&&scope==enemies::scopeVersion.load()&&owner==physicalOwner?pass:stun_finder::Pass{}};
    clicker_strike_choice::journal.Target(found);
    if(found.finder.controller)stun_inputs::Found({found.scope,found.tick,found.frame,controller,actor,
        candidate.options,candidate.target.slot!=0,found.finder});
    return result;
}
inline void PhysicalMeleeSample(Id pad,bool pressed){RecordPhysicalMelee(pad,pressed,false);}
using InputRead=bool(__fastcall*)(Id,Id,bool);
inline InputRead stockInput{};
// Only accept a unique, exact call to the verified command reader in
// the already pinned presenter before the strike call. A returned command
// does not imply that a move was selected or that a grab was admitted.
inline Id commandSite{};
inline Id OtherCommand(const unsigned char* code,Id rva,std::size_t length,Id target){
    Id site{};
    for(std::size_t i=0;i+5<=length;++i){
        if(code[i]!=0xe8)continue;
        std::int32_t displacement{};
        std::memcpy(&displacement,code+i+1,sizeof(displacement));
        if(rva+i+5+displacement!=target)continue;
        if(site)return 0;
        site=rva+i;
    }
    return site;
}
inline void CommandResult(Id at,Id pad,Id symbol,bool mode,bool result){
    melee_trace::ErrorState preserve;
    if(stun_observation::Searching(GetTickCount64()))
        obs::Note(obs::Stock,"presenter command","site scope host padTag symbol grab mode returned",
            {at,enemies::scopeVersion.load(),guest_combat::activeHost.load(),obs::Tag(pad),symbol,
             symbol==encounter_start::Sid("melee-grab"),mode,result});
}
inline bool __fastcall ContextualCommand(Id pad,Id symbol,bool mode){
    const bool pressed=stockInput(pad,symbol,mode);
    CommandResult(commandSite,pad,symbol,mode,pressed);
    return pressed;
}
inline void ObserveCommand(Id base){
    namespace p=stun_finder_pins;
    const auto& reader=retail::grappleInputPins[5];
    if(!pin_match::Strict(base+Presenter,0x8a2,0x643f711c32e66984ULL)||
       !pin_match::Strict(base+reader.rva,reader.size,reader.expected))return;
    commandSite=OtherCommand(reinterpret_cast<const unsigned char*>(base+p::CommandBegin),p::CommandBegin,
        p::StrikeCall-p::CommandBegin,retail::meleeCommandRead);
    if(commandSite&&MH_CreateCallHook(reinterpret_cast<void*>(base+commandSite),reinterpret_cast<void*>(stockInput),
       reinterpret_cast<void*>(&ContextualCommand))==MH_OK)obs::stockMask.fetch_or(16);
}
inline bool __fastcall ContextualStrike(Id pad,Id symbol,bool mode){
    const bool pressed=stockInput(pad,symbol,mode);
    CommandResult(stun_finder_pins::StrikeCall,pad,symbol,mode,pressed);
    if(!mode&&symbol==0xb7cdaeb146f30125ULL){
        const auto saved=GetLastError();RecordPhysicalMelee(pad,pressed,true);
        const auto physical=mem::Player(0);
        const bool mashing=pressed&&physical&&pad==physical+0x4cb0&&struggle_release::guard.Blocks(physical,GetTickCount64());
        if(mashing)++struggle_release::guard.ignored;
        SetLastError(saved);
        if(mashing)return false;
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
    struct Snapshot {
        decltype(presenterRows) rows;
    };
    auto snapshot=std::make_unique<Snapshot>();
    {
        std::lock_guard guard(presenterLock);
        snapshot->rows=presenterRows;
    }
    std::ostringstream out;out<<'[';bool first=true;
    for(const auto& row:snapshot->rows){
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
    if(view.key.id!=r.actor.id||!view.AdmitsBody(r.actor.id,r.actor.handle.slot,r.actor.handle.generation))return failed("roster and target entity differ");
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
template<class Lookup,class AtSlot>
inline bool PhysicalClickerChoice(Id controller,Id target,Id grab,Id strike,const StockCandidate* selected,bool nativeOrFact,
                              const nr_enemy::Link& link,Id scope,r20_awareness::Authority& authority,Lookup lookup,AtSlot atSlot){
    const Id now=GetTickCount64(),physical=mem::Player(0),partner=mem::Player(1);
    Id owner{},ownedController{},table{};mem::Handle handle{};
    if(!physical||!partner||!controller||!target||target==physical||target==partner||
       !mem::Read(controller+0x118,owner)||owner!=physical||!mem::Read(physical+0x3108,ownedController)||
       ownedController!=controller||!mem::Read(controller,table)||table!=mem::game+tw_player_paired::ControllerTable||
       !mem::Read(controller+0x1530,handle)||mem::Resolve(handle)!=target)return false;
    if(!scope||(link.host&&!clicker_strike_search::enabled)||!link.Fresh(now))return false;
    const auto actor=guest_combat::Identify(target);const auto view=lookup(actor.id);
    const auto who=r15_awareness::Paired(view,link);
    if(!view.AdmitsBody(actor.id,actor.handle.slot,actor.handle.generation)||
       !who||!infected_archetype::Clicker(who.spawner)||view.peerKilled||view.guestDeathReported||actor.id!=(link.host?who.hostId:who.guestId)||
       handle.generation!=actor.handle.generation||!actor.Matches(target))return false;
    const auto local=guest_combat::Identify(physical),peer=guest_combat::Identify(partner);
    const r20_awareness::Binding binding{who,view.key.book,r20_awareness::Identity(actor),r20_awareness::Identity(local),r20_awareness::Identity(peer)};
    const auto state=link.host?std::nullopt:authority.ReadGuestState(link,scope,binding,now);
    const auto host=state?state->stun:enemy_stun::Stun::Unknown;
    // With a queued choice retail can keep its cached target while the finder visits another actor.
    // The option byte and handle must come from the same presenter invocation.
    StockCandidate candidate{};
    if(!selected||!mem::Read(reinterpret_cast<Id>(selected),candidate))return false;
    const bool sameCandidate=candidate.target.generation==handle.generation&&mem::Resolve(candidate.target)==target;
    const bool add=sameCandidate&&clicker_strike_choice::NeedsHostStun(candidate.options,nativeOrFact,strike,host);
    if(add){
        const auto current=atSlot(view.slot);
        if(current.key!=view.key||current.peerId!=view.peerId||!r97_melee::Bound(current)||current.peerKilled||current.killed||
           current.guestDeathReported||!enemies::worldActive.load()||scope!=enemies::scopeVersion.load()||
           !actor.Matches(target)||mem::Resolve(handle)!=target||mem::Player(0)!=physical||mem::Player(1)!=partner||
           !local.Matches(physical)||!peer.Matches(partner)||!mem::Read(controller+0x1530,handle)||mem::Resolve(handle)!=target||
           mem::Resolve(candidate.target)!=target||authority.Revision(view.slot)!=state->revision||GetTickCount64()>=state->expiresAt)return false;
    }
    clicker_strike_choice::journal.Observe({enemy_stun::SubjectOf(who,link,handle.generation),now,ordinary_transition::Frame(),
        state?state->origin:0,state?state->revision:0,grab,strike,add?StrikeLabel:strike,candidate.options,host,nativeOrFact,sameCandidate});
    return add;
}
// The game runs this icon for the partner's copy too. Whatever the enemy is, the
// partner's own PC shows and answers it, so this one must not.
inline bool PartnerChoice(Id controller,Id target,Id grab,Id strike){
    if((!grab&&!strike)||!controller)return false;
    const auto error=GetLastError();
    Id owner{},owned{},table{};
    const bool partner=mem::Read(controller+0x118,owner)&&owner&&owner!=mem::Player(0)&&owner==mem::Player(1)&&
        r26_melee_camera::IsRemoteRequester(owner)&&mem::Read(owner+0x3108,owned)&&owned==controller&&
        mem::Read(controller,table)&&table==mem::game+tw_player_paired::ControllerTable;
    if(partner){
        std::uint16_t queued{};
        if(mem::Read(controller+0x15a3,queued)&&queued){
            if(mem::Write(controller+0x15a3,std::uint16_t{}))
                discarded.fetch_add(unsigned((queued&0xff)!=0)+unsigned((queued>>8)!=0),std::memory_order_relaxed);
            else ++clearFaults;
        }
        ++skipped;
        NotePresenter(controller,target,owner,"partner choice hidden");
    }
    SetLastError(error);return partner;
}
inline Route __fastcall Check(std::uintptr_t controller,std::uintptr_t target,Id grab,Id strike,const StockCandidate* selected,unsigned nativeOrFact){
    const auto error=GetLastError();
    Id physical{};mem::Handle cached{};
    if(clicker_strike_search::enabled&&(enemies::worldActive||grab_choice::Solo())&&!native_join::practiceProfile&&controller&&target&&
       mem::Read(controller+0x118,physical)&&physical&&physical==mem::Player(0)&&
       mem::Read(controller+0x1530,cached)&&mem::Resolve(cached)==target)
        grab_choice::journal.Label(enemies::scopeVersion.load(),ordinary_transition::Frame(),controller,guest_combat::Identify(target),grab,GrabLabel,guest_combat::activeHost.load());
    const bool add=(guest_combat::activeGuest.load()||(clicker_strike_search::enabled&&guest_combat::activeHost.load()))&&!native_join::practiceProfile&&enemies::worldActive.load()&&
        PhysicalClickerChoice(controller,target,grab,strike,selected,nativeOrFact!=0,enemies::channel.Raw(),enemies::scopeVersion.load(),
            r15_awareness::channel.authority,enemies::FindLocal,[](unsigned slot){return enemies::book.TrialAt(slot);});
    SetLastError(error);
    const auto result=add?Route::AddStrike:Guard(controller,target,grab,strike,enemies::FindLocal)||PartnerChoice(controller,target,grab,strike)?Route::SkipPartner:Route::Stock;
    melee_trace::ErrorState preserve;
    if(stun_observation::Searching(GetTickCount64()))
        obs::Note(obs::Stock,"presenter labels","scope host controllerTag bodyTag grab strike nativeOrFact route",
            {enemies::scopeVersion.load(),guest_combat::activeHost.load(),obs::Tag(controller),obs::Tag(target),
             grab==GrabLabel,strike==StrikeLabel,nativeOrFact,result});
    if(interactions::enabled&&physical&&physical==mem::Player(0)&&cached.slot&&mem::Resolve(cached)==target){
        stun_inputs::Labels(enemies::scopeVersion.load(),ordinary_transition::Frame(),controller,guest_combat::Identify(target),
            grab==GrabLabel,add||strike==StrikeLabel,nativeOrFact!=0);
    }
    return result;
}
inline bool Prepare(std::uintptr_t base){
    for(const auto& pin:Pins)if(!enemies::Matches(base,pin))return false;
    if(!clicker_strike_search::Prepare(base,[]()->Id{return enemies::scopeVersion.load();}))return false;
    if(clicker_strike_search::enabled&&!stun_finder::Prepare(base))return false;
    if(!clicker_strike_search::enabled&&obs::enabled.load())stun_finder::PrepareValues(base);
    stockChooseTarget=reinterpret_cast<ChooseTarget>(base+0xec4fb0);
    if(MH_CreateCallHook(reinterpret_cast<void*>(base+0xed0158),reinterpret_cast<void*>(stockChooseTarget),
                         reinterpret_cast<void*>(&ObserveTarget))!=MH_OK)return false;
    stockInput=reinterpret_cast<InputRead>(base+retail::meleeCommandRead);
    if(obs::enabled.load())ObserveCommand(base);
    if(MH_CreateCallHook(reinterpret_cast<void*>(base+0xed0789),reinterpret_cast<void*>(stockInput),reinterpret_cast<void*>(&ContextualStrike))!=MH_OK)return false;
    NrStunnedPromptCheck=&Check;NrStunnedPromptSkip=reinterpret_cast<void*>(base+CacheTail);
    return MH_CreateHook(reinterpret_cast<void*>(base+LabelsReady),reinterpret_cast<void*>(&NrStunnedPromptDispatch),&NrStunnedPromptStock)==MH_OK;
}
inline std::string Stats(){
    std::ostringstream out;
    out<<"{\"partnerChoicesSkipped\":"<<skipped<<",\"queuedInputsDiscarded\":"<<discarded
       <<",\"queueClearFaults\":"<<clearFaults<<",\"bothLabelsSelected\":"<<PresenterJson()
       <<",\"infectedCaptive\":{\"refused\":"<<carry::refused<<",\"abortRequests\":"<<carry::aborted
       <<",\"failedExit\":"<<carry::failedExit<<",\"placements\":"<<carry::placements<<",\"releaseWitnesses\":"<<carry::releases<<"}"
       <<",\"physicalGrabChoices\":"<<grab_choice::journal.Json()
       <<",\"clickerStrikeChoice\":"<<clicker_strike_choice::journal.Json()
       <<",\"clickerStrikeSearch\":"<<clicker_strike_search::Json()
       <<",\"hostStrikeTiming\":"<<enemy_stun::strikeTiming.Json()<<"}";
    return out.str();
}
}
