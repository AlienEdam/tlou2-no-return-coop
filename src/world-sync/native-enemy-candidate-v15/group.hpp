#pragma once
#include "lease.hpp"
#include <cstring>
namespace nr_enemy {
// dev4: how long each enemy spent in each state, and every change of reason, so a test shows why an enemy was or
// wasn't taken over. Value-only: names are the game's own hashes, plus distances and native flag bytes.
struct ReasonCount {const char* reason{};std::uint64_t ticks{};};
struct Transition {
    Clock at{};std::uint64_t spawner{};std::uint16_t occurrence{};const char* from{};const char* to{};
    unsigned mode{},flags{},priority{},perception{};float gap{-1},height{};bool lookSame{true},owns{};
};
class Transitions {
    SRWLOCK lock_=SRWLOCK_INIT;std::array<Transition,256> ring_{};std::size_t head_{},size_{};
public:
    std::atomic<std::uint64_t> recorded{},dropped{};
    void Push(const Transition& t){
        if(!TryAcquireSRWLockExclusive(&lock_)){++dropped;return;}
        if(size_==ring_.size()){++dropped;ReleaseSRWLockExclusive(&lock_);return;}
        ring_[(head_+size_)%ring_.size()]=t;++size_;++recorded;ReleaseSRWLockExclusive(&lock_);
    }
    template<class Out> void Drain(Out& out){
        AcquireSRWLockExclusive(&lock_);
        for(;size_;--size_){out.push_back(ring_[head_]);head_=(head_+1)%ring_.size();}
        ReleaseSRWLockExclusive(&lock_);
    }
};
class Group {
    struct Entry {Lease lease;Key selected{};Clock attempted{};const char* lastReason{};Clock missingSince{};bool restoringForVictim{};}; // r86 missingSince
    std::array<Entry,128> entries_{};Clock started_{};bool enabled_{};
    void Count(const char* reason){
        if(!reason)return;
        for(auto& r:reasons){if(r.reason&&!std::strcmp(r.reason,reason)){++r.ticks;return;}if(!r.reason){r.reason=reason;r.ticks=1;return;}}
        ++reasonOverflow;
    }
public:
    // Reacquiring an entry increments its serial. Relocating its existing lease preserves it.
    struct Acquisition {
        unsigned slot{};
        std::uint64_t serial{};
        bool operator==(const Acquisition&)const=default;
    };
    struct Row {Key key{};State state{};const char* reason{};bool owns{};unsigned mode{},flags{},priority{};bool guestHandoff{};};
    std::array<Row,128> rows{};unsigned rowCount{},ownedCount{};bool budgetEnded{};
    std::uint64_t acquisitions{},restores{},holds{},walks{},failures{},refusals{};
    std::uint64_t leashes{},leashFailures{},lookDiffers{},releasedDead{},authorityOff{},reasonOverflow{},relocations{},runs{},sprints{};
    // r86 (r85 play: entering a pause or world hold all three runner copies read as removed while their re-read failed; the
    // leases let go without handing them back, so they stayed in the controlled state and every later takeover refused them):
    // an owned enemy that cannot be read is kept for RemovalGraceMs before it counts as removed (removalGraces, session total);
    // readoptions = takeovers of a copy still in this lease's controlled state (per tick sum, as acquisitions).
    static constexpr Clock RemovalGraceMs=2000;std::uint64_t removalGraces{},readoptions{};
    // dev9: totals over the whole session (the per-tick sums above drop each enemy once it is retired), and how far each
    // followed copy was from P1's enemy on every tick: under 1 m, 1-3 m, 3-6 m, over 6 m.
    std::uint64_t totalWalks{},totalRuns{},totalSprints{},totalHoldRetries{},totalWalkRetries{};std::array<std::uint64_t,4> followGap{};
    std::array<ReasonCount,40> reasons{};
    Transitions* log{};
    bool Enabled()const{return enabled_;}
    // dev10: each copy this PC controls, for enemy pose sync.
    template<class F> void ForOwnedBindings(F&& f)const{for(const auto& e:entries_)if(e.lease.Owns()){
        if constexpr(requires{f(e.lease.OwnedKey(),e.lease.OwnedBinding(),e.lease.acquisitions);})f(e.lease.OwnedKey(),e.lease.OwnedBinding(),e.lease.acquisitions);
        else f(e.lease.OwnedKey(),e.lease.OwnedBinding());
    }}
    template<class F> void ForPreparedBindings(F&& f)const{
        for(unsigned i=0;i<entries_.size();++i){
            const auto& lease=entries_[i].lease;
            if(!lease.Owns()||!lease.PreparedRoot())continue;
            if constexpr(requires {f(lease.OwnedKey(),lease.OwnedBinding(),Acquisition{i,lease.acquisitions});})
                f(lease.OwnedKey(),lease.OwnedBinding(),Acquisition{i,lease.acquisitions});
            else f(lease.OwnedKey(),lease.OwnedBinding());
        }
    }
    template<class F> void ForOwned(F&& f)const{for(const auto& e:entries_)if(e.lease.Owns())f(e.lease.OwnedKey());}
    // A hit from P1's copy of this enemy lands only while this PC controls its copy (so its own AI isn't also attacking).
    bool Holds(std::uint64_t spawner,std::uint16_t occurrence,Key& key)const{
        for(const auto& e:entries_){const auto& k=e.lease.OwnedKey();
            if(e.lease.Owns()&&k.spawner==spawner&&k.occurrence==occurrence&&(e.lease.state==State::Following||e.lease.state==State::Held)){key=k;return true;}}
        return false;
    }
    template<class Book,class Stream,class Native> void Tick(const Link& link,Book& book,Stream& stream,Clock now,bool toggle,bool focused,bool paused,bool validWorld,Native& native,bool automatic=false,bool authority=true,bool parkUnpaired=false){
        if(automatic){
            if(!authority&&enabled_){enabled_=false;++authorityOff;}
            toggle=!enabled_&&authority&&validWorld&&focused&&!paused&&link.Fresh(now)&&!link.host;
        }
        if(toggle){enabled_=!enabled_;if(enabled_){started_=now;budgetEnded=false;
            for(auto& e:entries_)if(!e.lease.Owns()){e.lease.state=State::Idle;e.attempted=0;}}}
        if(enabled_&&!validWorld)enabled_=false;
        if(enabled_&&!automatic&&(now<started_||now-started_>=60000))budgetEnded=true;
        // Populate every current pair. Never recycle an entry that still owns a
        // native body, even when the pairing book or network session resets.
        if(enabled_&&!budgetEnded)for(unsigned i=0;i<128;++i){
            const auto v=book.TrialAt(i);if(!v.key||!v.alive||v.friendly||(!v.paired&&!parkUnpaired)||(v.paired&&!v.peerAlive))continue;
            Entry* free=nullptr;bool found=false;
            for(auto& e:entries_){const auto& k=e.lease.OwnedKey();
                if(e.selected==v.key||(e.lease.Owns()&&k.id==v.key.id&&k.spawner==v.key.spawner&&k.occurrence==v.key.occurrence
                    &&k.run==v.key.run&&k.encounter==v.key.encounter)){found=true;break;}
                if(!e.selected&&!free)free=&e;}
            if(!found&&free)free->selected=v.key;
        }
        rowCount=ownedCount=0;acquisitions=restores=holds=walks=failures=refusals=readoptions=0;leashes=leashFailures=lookDiffers=releasedDead=0;runs=sprints=0;
        std::array<Key,128> suppressed{};
        for(auto& e:entries_){
            if(!e.selected&&!e.lease.Owns())continue;
            const bool previouslyOwned=e.lease.Owns();auto oldBinding=e.lease.OwnedBinding();
            // dev9: look every controlled enemy up by id each tick. dev8 only did so once the old address read as removed,
            // but a moved enemy's old copy can still read intact for a while, and the lease then failed against it.
            if(e.lease.Owns()){const auto now_=native.Read(oldBinding.id);
                const bool moved=now_.valid&&now_.binding.actor!=oldBinding.actor;
                if(moved&&now_.binding.id==oldBinding.id&&now_.binding.generation==oldBinding.generation&&now_.binding.look==oldBinding.look){
                    native.Unprotect(oldBinding);native.Protect(now_.binding);e.lease.Relocated(now_.binding);oldBinding=now_.binding;++relocations;
                }else if(moved)e.lease.Removed();
            }
            if(e.lease.Owns()&&native.Removed(oldBinding)){
                // dev7: the game moves NPC data in memory, as movement dev33 sees for players (same handle and generation,
                // new address). In the dev17 test this ended nearly every takeover within 0.7 s. The same id, generation
                // and look at a new address is the same enemy: keep it under its new binding. Anything else is removal.
                const auto again=native.Read(oldBinding.id);
                if(again.valid&&again.binding.actor!=oldBinding.actor&&again.binding.id==oldBinding.id
                    &&again.binding.generation==oldBinding.generation&&again.binding.look==oldBinding.look){
                    native.Unprotect(oldBinding);native.Protect(again.binding);e.lease.Relocated(again.binding);oldBinding=again.binding;++relocations;
                    e.missingSince=0;
                }else if(!again.valid&&(!e.missingSince||(now>=e.missingSince&&now-e.missingSince<RemovalGraceMs))){
                    if(!e.missingSince){e.missingSince=now;++removalGraces;} // r86: unreadable is not removed; the lease holds meanwhile
                }else{e.missingSince=0;e.lease.Removed();}
            }else if(e.lease.Owns())e.missingSince=0;
            const auto key=e.lease.Owns()?e.lease.OwnedKey():e.selected;
            const auto view=book.TrialView(key.spawner,key.occurrence);
            bool localVictim=false;
            if constexpr(requires {native.GuestVictim(link,view,now);}){
                if(enabled_&&automatic&&authority&&validWorld&&!paused&&focused&&view.key==key)
                    localVictim=native.GuestVictim(link,view,now);
            }
            const bool guestHandoff=localVictim||e.restoringForVictim;
            if(!e.lease.Owns())e.restoringForVictim=false;
            if(localVictim&&e.lease.Owns())e.restoringForVictim=true;
            if(!enabled_||localVictim||e.restoringForVictim){
                // A refused mode change keeps restoration duty, even if P2 has since moved out of reach.
                if(e.lease.Owns()&&e.lease.End(native)){
                    if constexpr(requires {native.VictimHandoff();}){
                        if(e.restoringForVictim&&e.lease.state==State::Ended)native.VictimHandoff();
                    }
                    e.restoringForVictim=false;
                }
                if(localVictim)e.attempted=0;
            }else{
                const auto target=stream.IncomingFor(key.spawner,key.occurrence);
                const bool attempt=!budgetEnded&&!e.lease.Owns()&&e.lease.state!=State::Lost&&e.lease.state!=State::Faulted
                    &&(!e.attempted||now<e.attempted||now-e.attempted>=250); // r42: 250 ms (2000 ms: the first tick, still without a host sample,
                    // spent the attempt, so every copy was taken over ~2.1 s after it appeared and ran its own AI meanwhile)
                if(attempt)e.attempted=now;
                if(attempt&&parkUnpaired&&!view.paired&&focused&&!paused&&validWorld) e.lease.AwaitHost(link,view,now,native);
                const auto w0=e.lease.walks,r0=e.lease.runs,s0=e.lease.sprints,h0=e.lease.holdRetries,x0=e.lease.walkRetries;
                e.lease.Tick(link,view,target,now,attempt&&!e.lease.Owns(),focused,paused,validWorld,native,automatic);
                totalWalks+=e.lease.walks-w0;totalRuns+=e.lease.runs-r0;totalSprints+=e.lease.sprints-s0;totalHoldRetries+=e.lease.holdRetries-h0;totalWalkRetries+=e.lease.walkRetries-x0;
                if(e.lease.Owns()&&e.lease.state==State::Following&&e.lease.lastGap>=0)
                    ++followGap[e.lease.lastGap<1?0:e.lease.lastGap<3?1:e.lease.lastGap<6?2:3];
            }
            if(previouslyOwned&&oldBinding&&!e.lease.Owns())native.Unprotect(oldBinding);
            if constexpr(requires {native.FollowGuestRunner(link,view,now);}){
                if(localVictim&&!e.lease.Owns()&&e.lease.state!=State::Lost&&e.lease.state!=State::Faulted)
                    native.FollowGuestRunner(link,view,now);
            }
            if constexpr(requires {native.CheckInfectedRecovery(link,view,Binding{});}){
                if(enabled_&&automatic&&authority&&validWorld&&!paused&&focused&&view.key==key&&
                   (e.lease.Owns()||(localVictim&&e.lease.state!=State::Lost&&e.lease.state!=State::Faulted)))
                    native.CheckInfectedRecovery(link,view,e.lease.Owns()?e.lease.OwnedBinding():Binding{});
            }
            if(e.lease.Owns())suppressed[ownedCount++]=e.lease.OwnedKey();
            rows[rowCount++]={key,e.lease.state,e.lease.reason,e.lease.Owns(),e.lease.lastMode,e.lease.lastScriptFlags,e.lease.lastPriority,guestHandoff};
            Count(e.lease.reason);
            if(e.lease.reason!=e.lastReason&&(!e.lastReason||!e.lease.reason||std::strcmp(e.lease.reason,e.lastReason))){
                if(log)log->Push({now,key.spawner,key.occurrence,e.lastReason?e.lastReason:"none",e.lease.reason?e.lease.reason:"none",
                    e.lease.lastMode,e.lease.lastScriptFlags,e.lease.lastPriority,e.lease.lastPerception,e.lease.lastGap,e.lease.lastHeight,e.lease.lastLookSame,e.lease.Owns()});
                e.lastReason=e.lease.reason;
            }
            acquisitions+=e.lease.acquisitions;restores+=e.lease.restores;holds+=e.lease.holds;walks+=e.lease.walks;readoptions+=e.lease.readoptions;
            failures+=e.lease.failures;refusals+=e.lease.refusals;
            leashes+=e.lease.leashes;runs+=e.lease.runs;sprints+=e.lease.sprints;leashFailures+=e.lease.leashFailures;lookDiffers+=e.lease.lookDiffers;releasedDead+=e.lease.releasedDead;
            // Retire dead/old pairs only after their native restoration duty is
            // complete. Counters are preserved; a later encounter can reuse it.
            if(!e.lease.Owns()&&(!view.key||view.key!=key||!view.alive)){e.selected={};e.attempted=0;e.lease.state=State::Idle;e.lastReason=nullptr;}
        }
        book.TrialMovementLeases(suppressed);
    }
};
}
