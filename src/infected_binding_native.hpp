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
struct Sample {
    Event& e;
    template<class T>bool Get(Id at,T& v){
        ++e.reads;
        const bool ok=[&]{
            if constexpr(sizeof(T)==8)return nr_replay::ReadQ(at,v);
            else return nr_replay::ReadD(at,v);
        }();
        if(!ok)e.sampleFailed=true;
        return ok;
    }
    Id instance{},resource{};
    bool Inspect(Id body){
        auto& s=e.observed;
        return body&&Get(body+0x1b8,s.control)&&Get(body+0x1b0,s.model)&&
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
        if(!k.handle||!Get(k.handle+8,e.current)||!e.current){
            e.cause=e.sampleFailed?Unreadable:Other;return;
        }
        const auto body=e.current;
        if(e.atCheck&&e.atCheck!=body){e.cause=Multiple;return;}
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
        Id back{},who{},look{},again{};unsigned gen{},flags{};
        if(!Get(body+0xc,flags)){e.cause=Unreadable;return;}
        if(flags&1){e.cause=Dead;e.would=Reject;return;}
        if(!Get(body+0x80,back)||!Get(body+0x94,gen)||!Get(body+0xc0,who)||!Get(body+0x180,look)){
            e.cause=Unreadable;return;
        }
        if(back!=k.handle||gen!=k.generation||who!=k.id||look!=l.look){e.cause=Reuse;e.would=Reject;return;}
        const auto alive=enemy_death::retail::ReadBound(image.load(),body,k.id,k.generation);
        if(alive==enemy_death::Life::Dead){e.cause=Dead;e.would=Reject;return;}
        if(alive==enemy_death::Life::Unknown&&image.load())e.sampleFailed=true;
        if(!Get(k.handle+8,again)||again!=body||registrations[e.slot].binding.load()!=e.binding){
            e.cause=e.sampleFailed?Unreadable:Reuse;return;
        }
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
        if(!e.sender)return;
        e.would=same==body&&generation==k.generation&&e.visible==e.sender&&e.visible&&
            registrations[e.slot].binding.load()==e.binding?Allow:Reject;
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
    r.binding=0;r.actor=actor;r.life=life;r.binding=epoch;
    auto& rec=ih::receivers[slot];rec.life=life;rec.epoch=epoch;ih::guests.fetch_or(1u<<slot);
    ih::Put(ih::Enroll,life,{slot,epoch,key.scope,key.spawner,key.occurrence,key.id,key.generation,ih::Token(key.handle),
        ih::Token(actor),ih::Token(e.observed.control),ih::Token(e.observed.model),ih::Token(e.observed.hierarchy),ih::Token(look)});
}
inline void Begin(Event& e,unsigned slot,Id epoch,Id now){
    if(slot>=registrations.size()||!epoch)return;
    if(e.draw&&e.binding&&(e.binding!=epoch||e.slot!=slot)){
        e.multipleCandidates=true;e.ResetCheck();e.life=0;
    }
    auto& r=registrations[slot];
    if(r.binding.load()!=epoch)return;
    e.slot=slot;e.binding=epoch;e.registered=r.actor;e.life=r.life;
    e.history.Begin(slot);
    if(r.binding.load()!=epoch)e.life=0;
    e.frame=ordinary_transition::Frame();e.tick=now;
}
inline void Commit(Event& e){
    const auto error=GetLastError();
    e.Stamp();
    Sample sample{e};sample.Diagnose();
    if(ih::enabled&&e.life&&e.slot<ih::receivers.size()){
        auto& h=e.history;auto& d=h.decision;auto& s=e.observed;
        const Id instance=sample.instance,resource=sample.resource;
        Id locals{},models{},visible{},again{},check{};unsigned skeleton{},hier{},joints{},overrideId{};
        const bool valid=e.inspected&&nr_replay::ReadQ(instance+0xe0,locals)&&nr_replay::ReadQ(instance+0xf0,models)&&
            nr_replay::ReadD(resource+0x34,skeleton)&&nr_replay::ReadD(resource+0x48,joints)&&nr_replay::ReadD(s.hierarchy+4,hier)&&
            nr_replay::ReadQ(instance+0x1b0,visible)&&(!visible||nr_replay::ReadD(visible+0x34,overrideId))&&
            nr_replay::ReadQ(e.current+0x1c0,again)&&again==instance&&nr_replay::ReadQ(journal.At(e.life).key.handle+8,check)&&check==e.current&&
            nr_replay::ReadQ(e.current+0x1b8,again)&&again==s.control&&nr_replay::ReadQ(e.current+0x1b0,again)&&again==s.model&&
            registrations[e.slot].binding.load()==e.binding;
        ih::Put(ih::Body,e.life,{h.id,e.serial,e.frame,ih::Token(e.registered),ih::Token(e.current),ih::Token(s.control),ih::Token(instance),
            ih::Token(s.model),ih::Token(resource),ih::Token(s.hierarchy),skeleton,hier,joints,ih::Token(locals),ih::Token(models),valid,
            ih::Token(visible),visible?overrideId:skeleton});
        if(e.draw)ih::Put(ih::Job,e.life,{h.id,e.serial,e.frame,e.slot,e.binding,ih::Token(e.requestedControl),h.stamp,h.post,h.gate,h.until,
            ih::Pair(d.stream,unsigned(h.pose)),ih::Pair(e.failed,e.firstRead),ih::Pair(d.check,d.gap),ih::Pair(e.result,e.stock),
            e.sequence,h.route,h.failure,h.effect});
        if(e.draw)ih::Put(ih::Attempt,e.life,{h.id,h.source,e.tick,ih::Token(e.atCheck),e.cause,e.would,e.reads,e.recovered,
            nr_replay::streamRevision[e.slot],nr_replay::poseRevision[e.slot],nr_replay::permission[e.slot].until,ih::receivers[e.slot].stamp});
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
        if(!e.life&&e.result==Unmatched&&ih::guests&&ih::enabled)
            ih::Put(ih::Unbound,0,{ih::Start(),ordinary_transition::Frame(),ih::Token(e.requestedControl),e.tick,answer!=0,e.searchSlot,e.searchEpoch,e.searchRead});
        if(!answer)e.result=NoJob;
        e.stock=answer!=0;
        return answer;
    }
    ~Draw(){if(e.life||unidentified)Commit(e);}
    bool unidentified{};
};
}
