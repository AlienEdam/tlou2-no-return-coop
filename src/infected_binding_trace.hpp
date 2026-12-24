#pragma once
#include "result_trace.hpp"
#include "ordinary_frame.hpp"
#include "infected_continuity.hpp"
#include <windows.h>
#include <array>
#include <bit>
#include <atomic>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace standalone::infected_binding {
namespace ih=infected_history;
using Id=std::uint64_t;
enum class Storage { Unchecked, Ready, Full, Unavailable };
enum Check : unsigned { None, Epoch, Actor, Binding, FlagsRead, Removed, IdRead, Identity,
    GenRead, Generation, LookRead, Look, BackRead, Back, HandleRead, Occupant, Rebound,
    Controller, Model, Hierarchy, Rig, Lease, Death, Job, Read, Changed, Matcher, JointMismatch, Uncertain, CheckCount };
enum Cause : unsigned { Stable, Move, Dead, ControlOnly, ModelOnly, HierarchyOnly, Unreadable, Reuse, Multiple, Other, CauseCount };
enum Outcome : unsigned { Stored, Ownership, Duplicate, Payload, Clock, Deferred, Opening, Table, Decode,
    RigRefusal, DeathRefusal, Stock, NoJob, Host, Held, Matched, Protected, Unmatched, OutcomeCount };
enum Strict : unsigned { NA, Allow, Reject, Unknown };
enum ReadSite : unsigned { NoRead, Flags, BodyId, Gen, Appearance, BackPointer, HandleBody, Control,
    Instance, Override, Base, VisibleId, BodyHierarchy, JobSkeleton, JobHierarchy, JobHierarchyId, JobId, Joints, SearchHandle, SearchControl, VerifyHandle, VerifyAgain, SiteCount };
struct Key {
    Id scope{},spawner{},id{},handle{};
    unsigned occurrence{},generation{};
    bool operator==(const Key&)const=default;
};
struct State {Id control{},model{},hierarchy{};};
struct Event {
    Id binding{},registered{},current{},requestedControl{},frame{},tick{},serial{},atCheck{};
    State observed{};
    unsigned slot{32},life{},sequence{},sender{},visible{},reads{};
    Check failed{};
    Cause cause{};
    Outcome result{Ownership};
    Strict would{};
    unsigned components{},holdReason{};
    ReadSite firstRead{};
    bool readAttempted{},draw{},stock{},sampleFailed{},inspected{},recovered{};
    void ResetCheck(){failed=None;readAttempted=false;firstRead=NoRead;recovered=false;atCheck=0;}
    bool ReadFailed()const{return firstRead!=NoRead||sampleFailed;}
    void Fail(Check why);
    void Stamp();
    ReadSite searchRead{};
    unsigned searchSlot{32};
    Id searchEpoch{};
    bool ambiguousSearch{},multipleCandidates{};
    ih::Observation history{};
};
inline thread_local Event* active{};
struct Scope {
    Event* previous{active};
    explicit Scope(Event* e){active=e;}
    ~Scope(){active=previous;}
};
// Preserve the original short circuit and every original load, even when a
// later retry succeeds. Never repeat a gameplay read to guess what failed.
inline bool Observed(bool ok,ReadSite site){
    if(active&&!active->failed)active->readAttempted=true;
    if(!ok&&active&&!active->failed&&(!active->firstRead||active->recovered)){
        active->firstRead=site;active->recovered=false;
    }
    return ok;
}
// A failed search read alone does not identify the controller. Attach it
// only to a matching cache slot/epoch. Never infer a cause from a second scan.
inline bool Search(bool ok,unsigned slot,Id epoch,ReadSite site){
    if(!ok&&active&&active->draw){
        auto& e=*active;
        if(e.slot==slot&&e.binding==epoch){
            Observed(false,site);e.Fail(site==SearchHandle?HandleRead:Read);
        }else if(e.searchRead)e.ambiguousSearch=true;
        else{e.searchRead=site;e.searchSlot=slot;e.searchEpoch=epoch;}
    }
    return ok;
}
// A retry guard and a second probe are separate checks. Restore the initial
// site only when the guard passes but the admission changes, or on recovery.
struct Retry {
    Event* event{active&&!active->failed?active:nullptr};
    ReadSite initial{event?event->firstRead:NoRead};
    bool attempted{};
    Retry(){if(event){event->firstRead=NoRead;event->recovered=false;}}
    void Finish(bool success){
        attempted=true;
        if(event&&success&&initial){event->firstRead=initial;event->recovered=true;}
    }
    ~Retry(){if(event&&!attempted&&!event->failed)event->firstRead=initial;}
};
inline void Recovered(){if(active&&!active->failed&&active->firstRead)active->recovered=true;}
inline bool Test(bool ok,Check why){
    if(!ok&&active)active->Fail(why);
    return ok;
}
inline bool Refuses(bool refused,Check why){
    if(refused&&active)active->Fail(why);
    return refused;
}
inline bool OccupantMatches(Id current,Id actor){
    if(active&&!active->failed)active->atCheck=current;
    return Test(current==actor,Occupant);
}
inline void Fail(Check why){if(active)active->Fail(why);}
inline void Result(Outcome value){if(active)active->result=value;}
inline void Played(unsigned seq,bool held,unsigned reason){
    if(active){active->sequence=seq;active->result=held?Held:Host;active->holdReason=reason;}
}
// File v1. Little endian, no pointers. A life number is unique within this
// process, including when a scope or occurrence is reused. Zero is unknown.
enum Kind : unsigned char { Invalid, Accepted, Refused, DrawResult, RootWrite, Component, Terminal, RetiredArrival, Buffered, Limit };
// The upper nibble is the original HoldReason, including a retry that fell back to stock.
enum Flag : unsigned char { NativeStock=1, RecoveredRead=2, SampleError=4, OriginalRead=8 };
struct Fact {
    Id serial{},frame{},tick{},scope{},spawner{},actorId{};
    unsigned life{},occurrence{},generation{},sequence{},sender{},visible{};
    unsigned char kind{},outcome{},check{},site{},strict{},cause{},components{},flags{};
    Id seal{};
};
static_assert(sizeof(Fact)==88 && offsetof(Fact,seal)==80 && std::atomic<Id>::is_always_lock_free);
// Mix the ten little-endian payload words while the slot is exclusively
// owned. A distinct high bit separates this seal from old serial-only rows.
inline Id Seal(const Fact& row){
    const auto words=std::bit_cast<std::array<Id,11>>(row);
    Id hash=14695981039346656037ULL;
    for(unsigned i=0;i<10;++i)hash=(hash^words[i])*1099511628211ULL;
    return (hash^(hash>>32))&0x7fffffffffffffffULL;
}
struct Life {
    Key key{};
    Id look{};
    State first{};
    std::atomic<unsigned> sender{};
    std::atomic<Id> control{},model{},hierarchy{};
};
class Journal {
public:
    static constexpr unsigned Capacity=32768,MaxLives=1024;
private:
    // Only the owner of the busy stamp accesses the payload. No reader
    // can race a plain copy, and a late producer cannot replace a newer row.
    static constexpr Id Busy=Id{1}<<63;
    struct Slot { std::atomic<Id> stamp{};Fact value{}; };
    std::unique_ptr<Slot[]> slots_=std::make_unique<Slot[]>(Capacity);
    std::unique_ptr<Life[]> lives_=std::make_unique<Life[]>(MaxLives+1);
    std::atomic<unsigned> used_{},overflow_{};
    std::atomic<Id> issued_{},saved_{},dropped_{},writeErrors_{};
    std::vector<Fact> batch_; // status thread only, retained on a failed append
    Id pendingEnd_{};
    std::atomic<Id> limitFrom_{};
    std::atomic<Storage> stopped_{Storage::Ready};
    void Dropped(Id n){
        dropped_+=n;
        result_trace::Stats(result_trace::Binding).lost+=n;
    }
    void Publish(Fact row){
        auto& slot=slots_[row.serial%Capacity];
        auto old=slot.stamp.load();
        if(old>=row.serial||!slot.stamp.compare_exchange_strong(old,Busy|row.serial))return;
        row.seal=Seal(row);
        slot.value=row;
        slot.stamp.store(row.serial,std::memory_order_release);
    }
    bool Copy(Id serial,Fact& row){
        auto& slot=slots_[serial%Capacity];
        auto expected=serial;
        if(!slot.stamp.compare_exchange_strong(expected,Busy|serial))return false;
        row=slot.value;
        slot.stamp.store(serial,std::memory_order_release);
        return row.serial==serial&&row.seal==Seal(row);
    }
    friend struct JournalFixture;
public:
    Id Claim(){return issued_.fetch_add(1)+1;}
    // Single roster writer, immutable key and baseline after publication.
    unsigned Enroll(Key key,Id look,State first){
        const auto n=used_.load();
        for(unsigned i=n;i;--i)if(lives_[i].key==key)return i;
        if(n==MaxLives){++overflow_;return 0;}
        auto& l=lives_[n+1];l.key=key;l.first=first;l.look=look;
        l.control=first.control;l.model=first.model;l.hierarchy=first.hierarchy;
        used_.store(n+1,std::memory_order_release);
        return n+1;
    }
    Life& At(unsigned i){return lives_[i];}
    void Record(const Event& e,Kind kind){
        if(result_trace::Closing())return;
        auto& l=At(e.life);const auto& k=l.key;
        Fact row{e.serial?e.serial:Claim(),e.frame,e.tick,k.scope,k.spawner,k.id,e.life,k.occurrence,
            k.generation,e.sequence,e.sender,e.visible,kind};
        row.outcome=static_cast<unsigned char>(e.result);
        row.check=static_cast<unsigned char>(e.failed);
        row.site=static_cast<unsigned char>(e.firstRead);
        row.strict=static_cast<unsigned char>(e.would);
        row.cause=static_cast<unsigned char>(e.cause);
        row.components=static_cast<unsigned char>(e.components);
        row.flags=static_cast<unsigned char>((e.stock?NativeStock:0)|(e.recovered?RecoveredRead:0)|(e.sampleFailed?SampleError:0)|
            (e.readAttempted?OriginalRead:0)|(e.holdReason<<4));
        Publish(row);
        // A component observation is independent of acceptance or playback.
        if(e.life&&e.inspected){
            const auto& s=e.observed;
            const bool control=l.control.exchange(s.control)!=s.control;
            const bool model=l.model.exchange(s.model)!=s.model;
            const bool hierarchy=l.hierarchy.exchange(s.hierarchy)!=s.hierarchy;
            if(!control&&!model&&!hierarchy)return;
            row.components=static_cast<unsigned char>(unsigned(control)+2*unsigned(model)+4*unsigned(hierarchy));
            row.serial=Claim();row.kind=Component;
            row.check=row.site=row.strict=row.flags=row.outcome=0;
            Publish(row);
        }
    }
    void Retired(unsigned life,bool terminal,Id now,unsigned sequence){
        Event e{};e.life=life;e.frame=ordinary_transition::Frame();e.tick=now;e.sequence=sequence;
        Record(e,terminal?Terminal:RetiredArrival);
    }
    void Root(Id scope,Id id,unsigned gen,Id frame){
        for(unsigned i=used_.load();i;--i){
            const auto& k=lives_[i].key;
            if(k.scope==scope&&k.id==id&&k.generation==gen){
                Event e{};e.life=i;e.frame=frame;e.tick=GetTickCount64();
                Record(e,RootWrite);return;
            }
        }
    }
    // Single consumer. A missing or still-claimed serial is invalid, never
    // reconstructed from another turn of the ring. Coalesce a lost prefix.
    void StopStorage(Storage reason){stopped_=reason;}
    void Capped(Id firstMissing){limitFrom_=firstMissing;}
    template<class Append>void Drain(Append append){
        if(limitFrom_.load()||stopped_.load()!=Storage::Ready)return;
        if(batch_.empty()){
            pendingEnd_=issued_.load();
            Id next=saved_.load()+1;
            if(next>pendingEnd_)return;
            batch_.reserve(Capacity+1);
            if(pendingEnd_-next>=Capacity){
                Fact lost{};lost.serial=pendingEnd_-Capacity;lost.seal=Seal(lost);
                Dropped(lost.serial-next+1);next=lost.serial+1;batch_.push_back(lost);
            }
            for(;next<=pendingEnd_;++next){
                Fact row{};
                if(!Copy(next,row)){
                    row={};row.serial=next;row.seal=Seal(row);Dropped(1);
                }
                batch_.push_back(row);
            }
        }
        if(!append(batch_)){
            if(stopped_.load()==Storage::Ready)++writeErrors_;
            else batch_.clear();
            return;
        }
        const auto limit=limitFrom_.load();
        saved_=limit?limit-1:pendingEnd_;batch_.clear();
    }
    std::string Json()const{
        const auto limit=limitFrom_.load(),issued=issued_.load();
        const auto reason=stopped_.load();
        return "{\"format\":1,\"rowBytes\":88,\"issued\":"+std::to_string(issued)+
            (reason==Storage::Full?",\"stopped\":\"storage full\"":
             reason==Storage::Unavailable?",\"stopped\":\"storage unavailable\"":"")+
            ",\"capped\":"+(limit?"true":"false")+",\"lostAfterCap\":"+std::to_string(limit?issued-limit+1:0)+
            ",\"drainedThrough\":"+std::to_string(saved_.load())+",\"dropped\":"+std::to_string(dropped_.load())+
            ",\"lifeOverflow\":"+std::to_string(overflow_.load())+",\"writeErrors\":"+std::to_string(writeErrors_.load())+"}";
    }
};
inline Journal journal;
inline void Event::Stamp(){
    if(!serial){serial=journal.Claim();frame=ordinary_transition::Frame();tick=GetTickCount64();}
}
inline void Event::Fail(Check why){
    if(failed)return;
    failed=why;
    if(life&&!draw&&active==this)Stamp();
}
}
