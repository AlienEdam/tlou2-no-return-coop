#pragma once
#include "infected_binding_trace.hpp"
#include "enemy_death_native.hpp"

namespace standalone::infected_binding {
struct Registration {
    std::atomic<Id> binding{},actor{};
    std::atomic<unsigned> life{};
};
inline std::array<Registration,32> registrations{};
inline std::atomic<Id> image{};
// Two frame parities keep consecutive denials independent. Life includes handle and generation.
inline std::array<std::atomic<Id>,2> followHierarchy[ih::lives.size()]{};
inline void HierarchyRow(unsigned life,Id binding,Id frame,Id actor,Id target,unsigned gen,unsigned detail){
    ih::Put({0,9,life,unsigned(GetTickCount64()),unsigned(actor),unsigned(actor>>32),unsigned(binding),
        journal.At(life).key.generation,unsigned(frame),gen,detail,unsigned(target),unsigned(target>>32)});
}
struct Sample {
    Event& e;
    enum Proof : unsigned { Unchecked, Passed, SlotRead, EmptySlot, Conflict, FlagRead, Gone, LinkRead, GenerationRead,
        EntityRead, SkinRead, LinkMismatch, GenerationMismatch, EntityMismatch, SkinMismatch, Died, LifeUnknown,
        FinalRead, FinalMismatch, BindingChanged } proof{};
    template<class T>bool Get(Id at,T& v,Proof failure=Unchecked){
        ++e.reads;
        const bool ok=[&]{
            if constexpr(sizeof(T)==8)return nr_replay::ReadQ(at,v);
            else return nr_replay::ReadD(at,v);
        }();
        if(!ok){e.sampleFailed=true;if(failure!=Unchecked)proof=failure;}
        return ok;
    }
    Id instance{},resource{};unsigned gen{};bool verified{},resolved{},attempted{};
    bool Inspect(Id body){
        auto& s=e.observed;
        return body&&Get(body+0x1b8,s.control)&&Get(body+0x1b0,s.model)&&(attempted=true)&&
            Get(body+0x1c0,instance)&&instance&&Get(instance+0x28,resource)&&resource&&
            Get(resource+0x50,s.hierarchy)&&s.hierarchy;
    }
    void Diagnose(){
        if(!e.life)return;
        auto& l=journal.At(e.life);
        const auto& k=l.key;
        if(e.failed)e.would=Unknown;
        // A cleared queue can retain a previous occupant's rig. Without a
        // submitted sequence use only a sender recorded for this enemy.
        if(e.draw&&!e.sequence)e.sender=l.sender.load();
        if(!k.handle||!(resolved=Get(k.handle+8,e.current,SlotRead))||!e.current){
            if(resolved)proof=EmptySlot;
            e.cause=e.sampleFailed?Unreadable:Other;return;
        }
        const auto body=e.current;
        if(e.atCheck&&e.atCheck!=body){proof=Conflict;e.cause=Multiple;return;}
        const bool moved=body!=e.registered;
        const bool inspected=Inspect(body);e.inspected=inspected;
        const auto& s=e.observed;
        const bool controller=l.first.control&&l.first.control!=s.control;
        const bool model=l.first.model&&l.first.model!=s.model;
        const bool hierarchy=l.first.hierarchy&&l.first.hierarchy!=s.hierarchy;
        const unsigned differences=unsigned(controller)+unsigned(model)+unsigned(hierarchy);
        if(inspected)e.components=unsigned(controller)+2*unsigned(model)+4*unsigned(hierarchy);
        if(!e.failed){
            e.cause=!inspected?(e.sampleFailed?Unreadable:Other):moved?Other:differences>1?Multiple:
                controller?ControlOnly:model?ModelOnly:hierarchy?HierarchyOnly:Stable;
            return;
        }
        Id back{},who{},look{},again{};unsigned flags{};
        if(!Get(body+0xc,flags,FlagRead)){e.cause=Unreadable;return;}
        if(flags&1){proof=Gone;e.cause=Dead;e.would=Reject;return;}
        if(!Get(body+0x80,back,LinkRead)||!Get(body+0x94,gen,GenerationRead)||
           !Get(body+0xc0,who,EntityRead)||!Get(body+0x180,look,SkinRead)){
            e.cause=Unreadable;return;
        }
        proof=back!=k.handle?LinkMismatch:gen!=k.generation?GenerationMismatch:who!=k.id?EntityMismatch:look!=l.look?SkinMismatch:Passed;
        if(proof!=Passed){e.cause=Reuse;e.would=Reject;return;}
        const auto alive=enemy_death::retail::ReadBound(image.load(),body,k.id,k.generation);
        if(alive==enemy_death::Life::Dead){proof=Died;e.cause=Dead;e.would=Reject;return;}
        if(alive==enemy_death::Life::Unknown&&image.load())e.sampleFailed=true;
        if(!Get(k.handle+8,again,FinalRead)||again!=body||registrations[e.slot].binding.load()!=e.binding){
            if(proof!=FinalRead)proof=again!=body?FinalMismatch:BindingChanged;
            e.cause=e.sampleFailed?Unreadable:Reuse;return;
        }
        proof=alive==enemy_death::Life::Unknown?LifeUnknown:e.failed>=Epoch&&e.failed<=Rebound?Conflict:Passed;
        if(!moved){
            e.would=NA;
            e.cause=e.failed==Removed?Dead:e.ReadFailed()?Unreadable:!inspected?Other:differences>1?Multiple:
                controller?ControlOnly:model?ModelOnly:hierarchy?HierarchyOnly:Other;
            return;
        }
        if(alive!=enemy_death::Life::Alive){e.cause=Other;return;}
        e.cause=Move;
        // A failed override read is not evidence of a null override.
        e.would=Unknown;
        Id visible{},same{};unsigned generation{};
        if(!instance||!Get(instance+0x1b0,visible)){e.would=Reject;return;}
        if(!visible)visible=resource;
        if(!visible||!Get(visible+0x34,e.visible)||!e.visible||
           !Get(k.handle+8,same)||!Get(body+0x94,generation)){e.would=Reject;return;}
        verified=same==body&&generation==k.generation;
        if(!e.sender)return;
        if(verified&&e.visible==e.sender)verified=registrations[e.slot].binding.load()==e.binding;
        e.would=verified&&e.visible==e.sender?Allow:Reject;
    }
};
inline void Bind(unsigned slot,Id epoch,Key key,Id actor,Id look){
    if(slot>=registrations.size())return;
    Event e{};
    const auto error=GetLastError();
    Sample{e}.Inspect(actor);
    SetLastError(error);
    const auto life=journal.Enroll(key,look,e.observed);
    auto& r=registrations[slot];
    if(ih::Active())ih::owners[slot]=ih::Owner(life,epoch);
    r.binding=0;r.actor=actor;r.life=life;r.binding=epoch;
}
inline void Begin(Event& e,unsigned slot,Id epoch,Id now){
    if(slot>=registrations.size()||!epoch)return;
    if(e.draw&&e.binding&&(e.binding!=epoch||e.slot!=slot)){
        e.multipleCandidates=true;e.ResetCheck();e.life=0;
    }
    auto& r=registrations[slot];
    if(r.binding.load()!=epoch)return;
    e.slot=slot;e.binding=epoch;e.registered=r.actor;e.life=r.life;
    if(r.binding.load()!=epoch)e.life=0;
    if(e.life&&ih::Active())e.history.Begin(slot,ih::Owner(e.life,epoch));
    e.frame=ordinary_transition::Frame();e.tick=now;
}
inline void Commit(Event& e){
    const auto error=GetLastError();
    e.Stamp();
    Sample sample{e};sample.Diagnose();
    if(e.life&&e.history.owner&&ih::Active()){
        const bool current=registrations[e.slot].binding==e.binding;
        auto& due=followHierarchy[e.life][e.frame&1];Id expected=e.frame;
        if(e.frame&&due.load()==expected&&ordinary_transition::Frame()==expected&&due.compare_exchange_strong(expected,0))
            HierarchyRow(e.life,e.binding,e.frame,current?e.registered:0,e.current,sample.gen,
                (e.inspected?7u:sample.attempted?8u:9u)|(sample.resolved?16u:0u)|((current?sample.proof:Sample::BindingChanged)<<5));
        const bool live=e.inspected&&!e.sampleFailed&&current&&
            (sample.verified||(!e.failed&&e.current==e.registered&&(e.result==Stored||e.result==Host||e.result==Held)));
        ih::Layout layout{};
        if(live)layout={e.current,e.observed.control,sample.instance,e.observed.model,sample.verified?e.visible:0};
        const auto why=unsigned(e.failed)|(unsigned(e.result)<<8)|(e.holdReason<<16);
        const bool refused=!e.draw&&e.result!=Stored&&e.result!=Deferred;
        e.history.Finish(current?nr_replay::streamRevision[e.slot].load():0,e.frame,e.sequence,
            e.draw||refused?why|0x80000000u:0,e.draw,e.stock,e.result==Host,layout,e.cause==Move&&!live);
    }
    journal.Record(e,e.draw?DrawResult:e.result==Stored?Accepted:e.result==Deferred?Buffered:Refused);
    SetLastError(error);
}
struct Draw {
    Event e{};
    Scope scope{&e};
    Draw(Id ac,Id now){e.requestedControl=ac;e.draw=true;e.tick=now;e.result=Stock;}
    void Identify(unsigned slot){
        unidentified=true;
        if(slot>=registrations.size())return;
        if(e.life&&e.slot!=slot){e.ResetCheck();e.life=0;}
        Begin(e,slot,registrations[slot].binding.load(),e.tick);
        if(!e.ambiguousSearch&&e.searchSlot==slot&&e.binding==e.searchEpoch&&!e.failed){
            e.readAttempted=true;e.firstRead=e.searchRead;e.Fail(e.searchRead==SearchHandle?HandleRead:Read);
        }
    }
    void UnmatchedJob(){
        unidentified=e.life||e.searchRead||e.multipleCandidates;
        if(e.multipleCandidates)e.life=0;
        if(!e.life){
            e.ResetCheck();
            e.failed=Uncertain;
            if(!e.ambiguousSearch&&!e.multipleCandidates){e.readAttempted=e.searchRead!=NoRead;e.firstRead=e.searchRead;}
            e.would=Unknown;e.cause=Other;
        }
        e.result=Unmatched;
    }
    Id StockResult(Id answer){
        if(e.life||unidentified)e.Stamp();
        if(!answer)e.result=NoJob;
        e.stock=answer!=0;
        return answer;
    }
    ~Draw(){if(e.life||unidentified)Commit(e);}
    bool unidentified{};
};
}
