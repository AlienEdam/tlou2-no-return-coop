#pragma once
#include "infected_binding_trace.hpp"
#include "enemy_death_native.hpp"

namespace standalone::infected_binding {
struct Registration {
    std::atomic<Id> binding{},actor{};
    std::atomic<unsigned> life{},fence{};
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
        if(!ok)e.readFailed=true;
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
        switch(e.failed){
        case FlagsRead:case IdRead:case GenRead:case LookRead:case BackRead:case HandleRead:case Read:e.readFailed=true;break;
        default:break;
        }
        auto& l=journal.At(e.life);
        const auto& k=l.key;
        // A cleared queue can retain a previous occupant's rig. Without a
        // submitted sequence use only a sender recorded for this enemy.
        if(e.draw&&!e.sequence)e.sender=l.sender.load();
        if(!k.handle||!Get(k.handle+8,e.current)||!e.current){
            e.Fail(e.readFailed?HandleRead:Occupant);e.cause=e.readFailed?Unreadable:Other;return;
        }
        const auto body=e.current;
        if(e.atCheck&&e.atCheck!=body){e.Fail(Changed);e.cause=Multiple;return;}
        const bool moved=body!=e.registered;
        if(moved)e.Fail(Occupant);
        const bool inspected=Inspect(body);e.instance=instance;
        const auto& s=e.observed;
        const bool controller=l.first.control&&l.first.control!=s.control;
        const bool model=l.first.model&&l.first.model!=s.model;
        const bool hierarchy=l.first.hierarchy&&l.first.hierarchy!=s.hierarchy;
        const unsigned differences=unsigned(controller)+unsigned(model)+unsigned(hierarchy);
        if(!inspected)e.Fail(e.readFailed?Read:Rig);
        else if(differences)e.Fail(differences>1?Changed:controller?Controller:model?Model:Hierarchy);
        if(!e.failed)return;
        Id back{},who{},look{},again{};unsigned gen{},flags{};
        if(!Get(body+0xc,flags)){e.cause=Unreadable;return;}
        if(flags&1){e.cause=Dead;return;}
        if(!Get(body+0x80,back)||!Get(body+0x94,gen)||!Get(body+0xc0,who)||!Get(body+0x180,look)){
            e.cause=Unreadable;return;
        }
        if(back!=k.handle||gen!=k.generation||who!=k.id||look!=l.look){e.cause=Reuse;return;}
        const auto alive=enemy_death::retail::ReadBound(image.load(),body,k.id,k.generation);
        if(alive==enemy_death::Life::Dead){e.cause=Dead;return;}
        if(alive==enemy_death::Life::Unknown&&image.load())e.readFailed=true;
        if(!Get(k.handle+8,again)||again!=body||registrations[e.slot].binding.load()!=e.binding){
            e.cause=e.readFailed?Unreadable:Reuse;return;
        }
        if(!moved){
            e.cause=(e.failed==Removed||e.terminal)?Dead:e.readFailed?Unreadable:!inspected?Other:differences>1?Multiple:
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
    const auto life=journal.Enroll(key,actor,look,e.observed);
    journal.At(life).reads+=e.reads;
    auto& r=registrations[slot];
    r.binding=0;r.actor=actor;r.life=life;r.fence=0;r.binding=epoch;
}
inline void Begin(Event& e,unsigned slot,Id epoch,Id now){
    if(slot>=registrations.size()||!epoch)return;
    auto& r=registrations[slot];
    if(r.binding.load()!=epoch)return;
    e.slot=slot;e.binding=epoch;e.registered=r.actor;e.fence=r.fence;e.life=r.life;
    if(r.binding.load()!=epoch)e.life=0;
    e.frame=ordinary_transition::Frame();e.tick=now;
}
inline void Commit(Event& e){
    const auto error=GetLastError();
    Sample{e}.Diagnose();
    journal.Record(e);
    SetLastError(error);
}
struct Draw {
    Event e{};
    Scope scope{&e};
    Draw(Id ac,Id now){e.requestedControl=ac;e.draw=true;e.tick=now;e.result=Stock;}
    void Identify(unsigned slot,Id body){
        unidentified=true;
        if(slot>=registrations.size())return;
        if(e.life&&e.slot!=slot){e.failed=None;e.life=0;}
        Begin(e,slot,registrations[slot].binding.load(),e.tick);
        e.requested=body?body:e.registered;
    }
    void UnmatchedJob(){
        const auto error=GetLastError();
        unidentified=true;
        const auto candidate=e.slot;
        e.life=0;
        // Only attribute a job if exactly one current handle names its controller.
        for(unsigned i=0;i<registrations.size();++i){
            auto& r=registrations[i];const auto epoch=r.binding.load();if(!epoch)continue;
            const auto life=r.life.load();const auto handle=journal.At(life).key.handle;
            Id body{},control{};
            if(!handle)continue;
            ++e.reads;if(!nr_replay::ReadQ(handle+8,body)||!body)continue;
            ++e.reads;if(!nr_replay::ReadQ(body+0x1b8,control)||
               control!=e.requestedControl||epoch!=r.binding.load())continue;
            if(e.life){e.life=0;break;}
            if(candidate!=i)e.failed=None;
            Begin(e,i,epoch,e.tick);e.requested=body;
        }
        SetLastError(error);
        e.result=Unmatched;e.Fail(e.requested!=e.registered?Occupant:Controller);
    }
    Id StockResult(Id answer){
        if(!answer)e.result=NoJob;
        e.stock=answer!=0;
        return answer;
    }
    ~Draw(){if(e.life||unidentified)Commit(e);}
    bool unidentified{};
};
}
