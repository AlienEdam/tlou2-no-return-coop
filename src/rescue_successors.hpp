#pragma once
#include "grapple_rescue.hpp"
#include <sstream>

namespace standalone::grapple_rescue::successors {
struct Action {
    Id instance{},move{};
    unsigned generation{};
    std::array<Id,4> participants{};
    std::array<unsigned,4> generations{};
    std::array<Id,4> slots{};
};
struct Sample { Id ms{},actor{},clip{}; float phase{}; };
struct Row {
    unsigned visits{},dispatches{},requests{},commits{},stockConstructors{};
    Id constructorReturn{};
    const char* gate{};
    const char* pendingGate{};
    Id firstDispatchMs{},allocationMs{};
    bool returned{},accepted{},handlerReturned{},victimRefused{};
    Action allocation{},localAllocation{};
    const char* sourceGate{};
    const char* parentAtCommit{};
    unsigned selectionMoves{};
    Id actorNameBefore{},actorNameAfter{};
    const char* actorLookup{};
    VictimCheck victimCheck{},presentationCheck{};
    Id presentationAllocation{},retryAge{};
    const char* retryPredicate{};
    bool afterRemoval{};
    const char* presentationGate{};
    const char* firstPresentationGate{};
    Id presentationMove{},presentationResult{};
    unsigned presentationAttempts{};
    unsigned retiredSamples{};
    std::array<Sample,3> samples{};
};
struct Intro {
    Id serial{},scope{},entry{},move{},press{},grab{},ended{};
    unsigned generation{};
    Id initialDrops{};
    Id otherMove{},otherAt{};
    unsigned otherRoles{};
    bool guestPresentation{},victimHost{};
    std::array<Id,3> cast{};
    std::array<Row,2> rows{};
};
inline const Move* FamilyFor(Id name){
    for(const auto& m:Moves)if(m.entry==name)return &m;
    return nullptr;
}
struct Event { Id serial{}; unsigned row{}; };
class Records {
    static constexpr size_t Capacity=32;
    std::array<Intro,Capacity> intros{};
    mutable std::mutex mutex;
    Id total{};
    std::atomic<Id> missed{};
    Intro& New(){
        const auto n=++total;
        auto& i=intros[(n-1)%Capacity];i={};i.serial=n;i.initialDrops=missed.load();return i;
    }
public:
    // Stock generations survive relocation of the instance. Scope separates encounter epochs.
    Id Stock(Id scope,Id instance,unsigned generation,Id move,Id helper=0,Id infected=0){
        if(!generation||!FamilyFor(move))return 0;
        std::unique_lock lock(mutex,std::try_to_lock);if(!lock){++missed;return 0;}
        for(auto& i:intros)if(i.serial&&i.scope==scope&&i.generation==generation&&i.move==move&&
            (!i.cast[0]||!helper||i.cast[0]==helper)&&(!i.cast[2]||!infected||i.cast[2]==infected))return i.serial;
        auto& i=New();i.scope=scope;i.entry=instance;i.generation=generation;i.move=move;
        i.cast={helper,0,infected};return i.serial;
    }
    // First non-rescue action touching this cast while the owner still
    // holds the intro or is waiting for its last sample. Never wait on a hook.
    void Competing(Id scope,Id grab,Id press,unsigned generation,Id move,Id now,unsigned roles){
        std::unique_lock lock(mutex,std::try_to_lock);if(!lock){++missed;return;}
        for(auto& i:intros)if(i.serial&&i.scope==scope&&i.grab==grab&&i.press==press&&
            !i.guestPresentation&&i.generation==generation&&!i.otherMove){
            i.otherMove=move;i.otherAt=now;i.otherRoles=roles;return;
        }
    }
    template<class F> void Edit(Id n,F fn){
        if(!n)return;
        std::unique_lock lock(mutex,std::try_to_lock);if(!lock){++missed;return;}
        auto& i=intros[(n-1)%Capacity];if(i.serial==n)fn(i);else ++missed;
    }
    template<class F> void Update(Event e,F fn){if(e.row<2)Edit(e.serial,[&](Intro& i){fn(i.rows[e.row]);});}
    Id Presentation(Id scope,const Attempt& id,const Move& move,const std::array<Id,3>& actors){
        std::unique_lock lock(mutex,std::try_to_lock);if(!lock){++missed;return 0;}
        for(auto& i:intros)if(i.guestPresentation&&i.scope==scope&&i.grab==id.grab.token&&i.press==id.press){
            if(!i.cast[1]&&actors[1])i.cast=actors;
            return i.serial;
        }
        auto& i=New();i.scope=scope;i.move=move.entry;i.press=id.press;i.grab=id.grab.token;
        i.cast=actors;i.victimHost=id.grab.victimHost;i.guestPresentation=true;
        for(auto& row:i.rows)row.gate="signed presentation on this seat";
        return i.serial;
    }
    void VictimPresentation(Id serial,const char* reason,Id move,Id result=0,bool attempted=false){
        Update({serial,0},[&](Row& r){
            if(!r.firstPresentationGate)r.firstPresentationGate=reason;
            r.presentationGate=reason;r.presentationMove=move;
            if(attempted){++r.presentationAttempts;r.presentationResult=result;}
        });
    }
    void End(Id n,Id ms){Edit(n,[&](Intro& i){i.ended=ms;
        for(auto& r:i.rows)if(!r.visits&&!r.dispatches&&missed.load()==i.initialDrops)r.gate="intro removed before row evaluation";});}
    void Measured(Id scope,const Attempt& id,const Move& move,unsigned role,const Action& action,Sample sample,bool presentation){
        if(role>=3||sample.clip!=move.clips[role])return;
        std::unique_lock lock(mutex,std::try_to_lock);if(!lock){++missed;return;}
        for(auto& i:intros){
            if(!i.serial||i.scope!=scope||i.move!=move.entry||i.press!=id.press||i.grab!=id.grab.token||
               i.guestPresentation!=presentation||i.cast[role]!=sample.actor)continue;
            auto& row=i.rows[role==1?0:1];auto& a=row.allocation;
            if(!presentation&&(!a.instance||a.move!=action.move||!a.generation||a.generation!=action.generation))continue;
            if(!row.samples[role].ms)row.samples[role]=sample;
        }
    }
    struct Probe { Event e;unsigned role;Id slot;unsigned actorGen;Id actor,clip,instance,move;unsigned generation; };
    std::atomic<bool> pendingSamples{};
    using ProbesBuffer=std::array<Probe,Capacity*3>;
    size_t Probes(Id scope,ProbesBuffer& output){
        if(!pendingSamples.load(std::memory_order_relaxed))return 0;
        std::unique_lock lock(mutex,std::try_to_lock);if(!lock)return 0;
        size_t count{};
        for(const auto& i:intros){
            if(!i.serial||i.scope!=scope)continue;
            const auto& m=*FamilyFor(i.move);
            for(unsigned role=0;role<3;++role){
                const unsigned j=role==1?0:1,slot=role==2?1:0;
                const auto& r=i.rows[j];
                const bool local=role==1&&r.localAllocation.instance;
                if(i.guestPresentation&&!local)continue;
                const auto& a=local?r.localAllocation:r.allocation;
                if(r.samples[role].ms||(r.retiredSamples&(1u<<role))||!a.generation||!a.slots[slot]||
                    a.move!=(j?m.sync:m.victim))continue;
                output[count++]={{i.serial,j},role,a.slots[slot],a.generations[slot],a.participants[slot],
                    m.clips[role],a.instance,a.move,a.generation};
            }
        }
        if(!count)pendingSamples.store(false,std::memory_order_relaxed);
        return count;
    }
    std::string Json() const {
        decltype(intros) copy;Id count{};
        {std::lock_guard lock(mutex);copy=intros;count=total;}
        std::ostringstream o;o<<"{\"total\":"<<count<<",\"droppedEdges\":"<<missed.load()<<",\"intros\":[";
        const Id first=count>Capacity?count-Capacity:0;
        for(Id n=first;n<count;++n){
            const auto& i=copy[n%Capacity];if(n!=first)o<<',';
            o<<"{\"scope\":"<<i.scope<<",\"press\":"<<i.press<<",\"grab\":"<<i.grab<<",\"entry\":"<<i.entry
             <<",\"generation\":"<<i.generation<<",\"move\":"<<i.move<<",\"victimHost\":"<<int(i.victimHost)
             <<",\"path\":\""<<(i.guestPresentation?"signed presentation":"native")<<"\",\"removedMs\":"<<i.ended
             <<",\"otherMove\":"<<i.otherMove<<",\"otherMoveMs\":"<<i.otherAt<<",\"otherRoles\":"<<i.otherRoles
             <<",\"cast\":["<<i.cast[0]<<','<<i.cast[1]<<','<<i.cast[2]<<"],\"events\":[";
            const auto& m=*FamilyFor(i.move);
            for(unsigned j=0;j<2;++j){
                auto& r=i.rows[j];if(j)o<<',';
                o<<"{\"row\":"<<4+j<<",\"target\":"<<(j?m.sync:m.victim)<<",\"dispatch\":\""
                 <<(r.dispatches?"dispatched":r.gate?"skipped":i.ended?"unobserved":"pending")<<"\",\"gate\":";
                if(r.gate)o<<'"'<<r.gate<<'"';else o<<"null";
                o<<",\"visits\":"<<r.visits<<",\"dispatches\":"<<r.dispatches<<",\"firstDispatchMs\":"<<r.firstDispatchMs<<",\"allocationMs\":"<<r.allocationMs<<",\"handlerReturnedVoid\":"<<int(r.handlerReturned)
                 <<",\"requests\":"<<r.requests<<",\"stockReturn\":"<<(r.returned?(r.accepted?"true":"false"):"null")
                 <<",\"stockConstructorCalls\":"<<r.stockConstructors<<",\"stockConstructorReturn\":";
                if(r.stockConstructors)o<<r.constructorReturn;else o<<"null";
                o<<",\"commitCalls\":"<<r.commits<<",\"allocation\":";
                const auto& a=r.allocation;
                if(a.instance){
                    o<<"{\"id\":"<<a.instance<<",\"move\":"<<a.move<<",\"generation\":"<<a.generation<<",\"participants\":[";
                    for(unsigned k=0;k<4;++k){if(k)o<<',';o<<'['<<a.participants[k]<<','<<a.generations[k]<<']';}o<<"]}";
                }else o<<"null";
                o<<",\"failure\":";
                if(!a.instance&&r.victimRefused)o<<'"'<<(r.victimCheck.gate?r.victimCheck.gate:"victim check unavailable")<<'"';
                else if(!a.instance&&r.stockConstructors)o<<"\"stock constructor returned null\"";
                else if(!a.instance&&r.commits)o<<"\"continuation declined before stock constructor\"";
                else if(!a.instance&&r.returned&&!r.accepted)o<<"\"stock request declined\"";
                else if(!a.instance&&r.handlerReturned&&!r.requests)o<<"\"handler returned before stock request\"";
                else if(!a.instance&&r.returned)o<<"\"request returned without observed allocation\"";else o<<"null";
                if(j==0){
                    const auto& v=r.victimCheck;
                    const auto label=[&](const char* value){if(value)o<<'"'<<value<<'"';else o<<"null";};
                    o<<",\"selectionMovedMask\":"<<r.selectionMoves;
                    o<<",\"sourceCheck\":";label(r.sourceGate);
                    o<<",\"introCheckAtConstructor\":";label(r.parentAtCommit);
                    o<<",\"stockActorName\":"<<r.actorNameBefore<<",\"boundActorName\":"<<r.actorNameAfter;
                    if(r.actorLookup){o<<",\"savedPlayerLookup\":";label(r.actorLookup);}
                    o<<",\"constructorCheck\":";label(v.gate);
                    o<<",\"expectedVictim\":["<<v.expected<<','<<v.expectedGen<<"],\"selectedMove\":"<<v.selected
                     <<",\"selectedPerformer\":["<<v.performer<<','<<v.performerGen<<"],\"selectedGrabber\":["<<v.target<<','<<v.targetGen<<']';
                    o<<",\"retryAgeMs\":"<<r.retryAge<<",\"afterRemoval\":"<<r.afterRemoval<<",\"retryPredicate\":";label(r.retryPredicate);
                    o<<",\"firstLocalVictimStage\":";label(r.firstPresentationGate);
                    o<<",\"localVictimStage\":";label(r.presentationGate);
                    o<<",\"localVictimConstructorCheck\":";label(r.presentationCheck.gate);
                    o<<",\"localVictimAllocation\":"<<r.presentationAllocation<<",\"localVictimGeneration\":"<<r.localAllocation.generation<<",\"localVictimPerformer\":"<<r.presentationCheck.performer;
                    o<<",\"localVictimMove\":"<<r.presentationMove<<",\"localVictimStartCalls\":"<<r.presentationAttempts
                     <<",\"localVictimScriptReturn\":"<<r.presentationResult;
                }
                o<<",\"firstSamples\":[";
                for(unsigned k=0;k<3;++k){if(k)o<<',';const auto& s=r.samples[k];if(!s.ms)o<<"null";
                    else o<<"{\"ms\":"<<s.ms<<",\"actor\":"<<s.actor<<",\"clip\":"<<s.clip<<",\"phase\":"<<s.phase<<'}';}
                o<<"]}";
            }o<<"]}";
        }o<<"]}";return o.str();
    }
};
inline Records records;
}
