#pragma once
#include "wave_templates.hpp"
#include "wave_identity.hpp"
#include "wave_trace.hpp"
#include "session_evidence.hpp"
#include <atomic>
#include <bit>
#include <cmath>
#include <mutex>
#include <span>
#include <deque>
#include <string>

namespace standalone::wave_spawns {
constexpr unsigned Capacity=128, LegacyClaimSlots=64, ClaimSlots=Capacity;
constexpr Id OpeningWaitMs=800, LaterWaitMs=125, BodyWaitMs=250, RepairGraceMs=1200, PendingMs=8000;

struct Scope {
    Id host{},guest{};
    std::uint32_t run{},encounter{};
    bool operator==(const Scope&) const=default;
    explicit operator bool() const{return host&&guest&&host!=guest&&run&&encounter;}
};
struct Birth {
    Id spawner{},location{},hostId{};
    std::uint16_t slot{},occurrence{}; // slot is one-based on disk and wire
    Point point{};
    bool hasPoint{};
    std::array<float,4> rotation{}; // Empty for a position-only peer or an unreadable birth frame.
    bool operator==(const Birth&) const=default;
};
inline std::array<Id,5> ConstructorArgs(std::array<Id,5> args,const Birth& birth){
    args[0]=birth.spawner;args[1]=birth.location;return args;
}
struct Message {
    Scope scope{}; Birth birth{};
    std::uint16_t total{};
    bool terminal{},active{},claim{};
    Signature signature{};
    bool expectSignature{};
};
inline bool NearSignedBirth(const Point& observed,const Point& signedPoint){
    if(!ValidPoint(observed)||!ValidPoint(signedPoint))return false;
    float square{};for(unsigned i=0;i<3;++i){const float d=observed[i]-signedPoint[i];square+=d*d;}
    return square<=0.30f*0.30f;
}
inline bool BirthRotation(const std::array<float,4>& q){
    float norm{};
    for(float v:q)norm+=v*v;
    return std::isfinite(norm)&&norm>=.98f&&norm<=1.02f;
}
inline bool Valid(const Message& m){
    if(m.birth.rotation!=std::array<float,4>{}&&
       (!m.birth.hasPoint||m.claim||!BirthRotation(m.birth.rotation)))return false;
    if(m.expectSignature&&(m.signature||!m.birth.slot||m.claim))return false;
    if(m.signature!=Signature{}&&(!m.signature||!m.birth.slot||m.claim))return false;
    if(m.claim){
        const auto& b=m.birth;
        return m.scope&&b.slot&&b.slot<=ClaimSlots&&m.total==b.slot&&m.active&&!m.terminal&&
               WaveTemplate(b.spawner)&&b.hasPoint&&ValidPoint(b.point)&&!b.hostId&&!b.location&&!b.occurrence;
    }
    if(!m.birth.slot)return m.scope&&m.birth==Birth{}&&!m.total&&!m.terminal&&m.active;
    return m.scope&&m.birth.slot<=m.total&&m.total<=Capacity&&m.birth.occurrence<Capacity&&
           WaveTemplate(m.birth.spawner)&&m.birth.hostId&&ValidPoint(m.birth.point)&&(m.birth.hasPoint||m.birth.point==Point{});
}
inline constexpr std::uint32_t Magic=0x32505357u; // WSP2
inline constexpr std::size_t PayloadSize=92, WireSize=PayloadSize+32;
using Payload=std::array<std::uint8_t,PayloadSize>;
inline bool Marker(std::span<const std::uint8_t> b){return b.size()>=4&&b[0]=='W'&&b[1]=='S'&&b[2]=='P'&&b[3]=='2';}
inline Payload Encode(const Message& m){
    Payload data{};std::size_t at{};
    auto put=[&](Id v,unsigned n){for(unsigned i=0;i<n;++i)data[at++]=static_cast<std::uint8_t>(v>>(8*i));};
    const auto flags=(m.birth.hasPoint?1u:0u)|(m.terminal?2u:0u)|(m.active?4u:0u)|(m.claim?8u:0u)|(m.expectSignature?16u:0u);
    put(Magic,4);put(flags,1);put(0,1);put(m.total,2);
    put(m.scope.host,8);put(m.scope.guest,8);put(m.scope.run,4);put(m.scope.encounter,4);
    put(m.birth.slot,2);put(m.birth.occurrence,2);put(m.birth.spawner,8);put(m.birth.location,8);put(m.birth.hostId,8);
    for(float v:m.birth.point)put(std::bit_cast<std::uint32_t>(v),4);
    put(m.signature.npcClass,4);put(m.signature.sourceId,8);put(m.signature.archetype,8);
    return data;
}
inline bool Decode(std::span<const std::uint8_t> data,Message& m){
    if(data.size()!=PayloadSize||!Marker(data)||data[4]>31||data[5])return false;
    std::size_t at=6;
    auto get=[&](unsigned n){Id v{};for(unsigned i=0;i<n;++i)v|=Id{data[at++]}<<(8*i);return v;};
    Message v{};v.expectSignature=(data[4]&16)!=0;v.birth.hasPoint=(data[4]&1)!=0;v.terminal=(data[4]&2)!=0;v.active=(data[4]&4)!=0;v.claim=(data[4]&8)!=0;v.total=static_cast<std::uint16_t>(get(2));
    v.scope.host=get(8);v.scope.guest=get(8);v.scope.run=static_cast<std::uint32_t>(get(4));v.scope.encounter=static_cast<std::uint32_t>(get(4));
    v.birth.slot=static_cast<std::uint16_t>(get(2));v.birth.occurrence=static_cast<std::uint16_t>(get(2));
    v.birth.spawner=get(8);v.birth.location=get(8);v.birth.hostId=get(8);
    for(auto& x:v.birth.point)x=std::bit_cast<float>(static_cast<std::uint32_t>(get(4)));
    v.signature.npcClass=static_cast<std::uint32_t>(get(4));v.signature.sourceId=get(8);v.signature.archetype=get(8);
    if(!Valid(v))return false;
    m=v;return true;
}

// Capability 21 appends the host's four rotation lanes to the authenticated birth payload.
using TransformPayload=std::array<std::uint8_t,PayloadSize+16>;
inline TransformPayload EncodeTransform(const Message& m){
    TransformPayload out{};
    const auto base=Encode(m);
    std::copy(base.begin(),base.end(),out.begin());
    std::size_t at=base.size();
    for(float v:m.birth.rotation){
        const auto bits=std::bit_cast<std::uint32_t>(v);
        for(unsigned i=0;i<4;++i)out[at++]=static_cast<std::uint8_t>(bits>>(8*i));
    }
    return out;
}
inline bool DecodePayload(std::span<const std::uint8_t> data,bool transforms,Message& out){
    if(data.size()==PayloadSize)return Decode(data,out);
    Message m{};
    if(!transforms||data.size()!=sizeof(TransformPayload)||!Decode(data.first(PayloadSize),m)||
       !m.birth.slot||!m.birth.hasPoint||m.claim)return false;
    std::size_t at=PayloadSize;
    for(float& v:m.birth.rotation){
        std::uint32_t bits{};
        for(unsigned i=0;i<4;++i)bits|=std::uint32_t{data[at++]}<<(8*i);
        v=std::bit_cast<float>(bits);
    }
    if(!BirthRotation(m.birth.rotation))return false;
    out=m;
    return true;
}

struct LocalBody {
    Id id{},actor{};std::uint32_t generation{};Id handle{};
    explicit operator bool()const{return id&&actor;}
    bool operator==(const LocalBody&)const=default;
};
struct Choice {
    Birth birth{}; LocalBody body{}; bool terminal{};Signature signature{};
    explicit operator bool()const{return birth.slot!=0;}
};
struct PlacementReadback {
    Id tick{};
    Point actual{};
    bool corrected{},fromCurrentHost{};
};
struct Stamp {Id frame{},tick{};};
struct BirthTimes {Stamp constructor{},replacement{},binding{},visible{};bool priorGone{},replacementTried{};};
struct Pending {
    LocalBody body{};Id spawner{},at{};std::uint16_t claim{};
    Point point{},observed{};Id sent{};bool hasPoint{},readBack{};
    std::uint16_t reservedFor{};
    Id frame{},evidenceScope{};
};
enum class Job {None,Pair,Resolve,Backfill,Retire};
struct ClaimContact {
    unsigned attack{};Id weapon{};float nominal{},before{-1},after{-1};
    std::uint16_t slot{};
};
struct Work {Job job{};Choice choice{};Pending pending{};bool repairDue{};};
struct Counters {unsigned published{},received{},conflicts{},substituted{},placed{},early{},pairedEarly{},backfills{},adopted{},retired{},suppressed{},claimsReceived{},claimsApplied{};};

class Ledger {
    enum class Source {None,HostBirth,HostRoster};
    enum class Delivery {Pending,Natural,Adopted,Early,HostEnded,LocalEnded,FirstBody};
    struct LocalClaim {
        Point point{},observed{};bool hasPoint{},readBack{};
        Id stockId{},spawner{},at{},checkedAt{};
        const char* check{"not evaluated"};
        LocalBody expected{},observedBody{};Id mismatchAt{};const char* mismatch{"none"};
    };
    struct Pairing {std::uint16_t earlySlot{};Rank rank{};};
    struct Entry {
        Birth birth{}; LocalBody body{},acceptedClaim{};Id createdGuestId{},seen{},retry{},sent{},requested{};bool expectSignature{};
        Signature signature{};Pairing pairing{};LocalClaim claim{};
        Point observed{},earlyPoint{};bool returned{},terminal{},placed{},readBack{},guestPoint{},earlyPointKnown{};
        Source closedBy{};Delivery delivery{};bool bodyDeferred{},registeredByRepair{};
        PlacementReadback birthRoot{};
        Id lastPlacementTry{};bool constructorBusy{},unregisteredReturn{};
        BirthTimes times{};
    };
    struct Row {
        Birth birth{};Id guestId{},requested{},acceptedId{};Signature signature{};Pairing pairing{};LocalClaim claim{};
        Point observed{},earlyPoint{};bool placed{},readBack{},terminal{},guestPoint{},earlyPointKnown{};
        Source closedBy{};Delivery delivery{};bool bodyDeferred{},registeredByRepair{};
        PlacementReadback birthRoot{};
        BirthTimes times{};
    };
    struct Report {
        Scope scope{};Counters counts{};bool host{};unsigned count{};
        std::array<Row,Capacity> rows{};
        Id contacts{};std::array<ClaimContact,32> recent{};
    };
    mutable std::mutex mutex_;
    Report lastEncounter_{};
    struct HistoricBirth {Scope room; Id spawner,host,guest,archetype; unsigned occurrence;};
    std::deque<HistoricBirth> history_;
    Id historyDropped_{};
    std::atomic<unsigned> awaitingDraw_{};
    Id contacts_{};std::array<ClaimContact,32> recent_{};
    Scope scope_{}; bool host_{};Id traceScope_{};
    std::array<Entry,Capacity> slots_{};
    std::array<Pending,Capacity> pending_{};
    struct EarlyClaim {Birth birth{};Id receivedAt{};};
    std::array<EarlyClaim,ClaimSlots> claims_{};
    unsigned claimLimit_{LegacyClaimSlots};
    unsigned total_{},contiguous_{},sendCursor_{},pendingCursor_{},placementCursor_{},waitSlot_{},missedWatermark_{};
    Id waitSince_{},peerAt_{},nextMaintenance_{},hostSample_{},emptySent_{};
    Counters counts_{};
    bool Guest(Scope s)const{return bool(s)&&s==scope_&&!host_;}
    unsigned NextSlot(unsigned i=0)const{
        while(i<contiguous_&&slots_[i].returned)++i;
        return i;
    }
    unsigned GuestSlotsUsed()const{
        unsigned used=NextSlot();
        for(const auto& p:pending_)if(p.body)used=(std::max)(used,unsigned(p.claim));
        return (std::min)(used,Capacity);
    }
    struct ConstructorWait { Id frame{}, spawner{}, since{}; };
    std::array<ConstructorWait, Capacity> constructorWaits_{};
    // Missing slots are serialized at the contiguous frontier. The ordinary
    // wait can be cleared by a stock return or repair, so keep this deadline
    // separately. Only a new birth advances the progress latch.
    struct Later {
        static constexpr Id limit=2000;
        unsigned slot{};
        Id first{},budget{},groupStart{},lastFrame{};
        bool stalled{};
        std::array<bool,Templates.size()> conflict{};
        struct Lane {Id vm{},recipe{},frame{};};
        std::array<Lane,Capacity> callers{};
        void Prune(Id caller,Id recipe,Id frame){
            bool expired=false,live=false;
            for(auto& lane:callers)if(lane.vm){
                if(!wave_trace::RecentFrame(lane.frame,frame)||
                   (lane.vm==caller&&recipe&&lane.recipe!=recipe)){
                    lane={};expired=true;
                }else live=true;
            }
            // Never reopen the same missing slot. A later slot after progress
            // may start a new group once no overlapping caller remains.
            if(expired&&!live){budget=LaterWaitMs;groupStart=0;}
        }
        bool Human(Id recipe)const{
            if(!HumanWaveTemplate(recipe))return false;
            return !conflict[std::lower_bound(Templates.begin(),Templates.end(),recipe)-Templates.begin()];
        }
        bool Release(Id caller,Id frame){
            if(!caller)return false;
            for(auto& lane:callers)if(lane.vm==caller){lane={};lastFrame=frame;return true;}
            return false;
        }
        void Begin(unsigned next,Id now,Id frame,bool eligible){
            if(slot==next)return;
            slot=next;first=now;budget=LaterWaitMs;
            if(!eligible||stalled||!frame)return;
            // A VM address can be reused after a completed call. Keep the
            // group through its return frame and while any caller is pending.
            if(!groupStart||(frame>lastFrame&&std::none_of(callers.begin(),callers.end(),[](const Lane& v){return v.vm!=0;})))
                groupStart=now;
            if(now>=groupStart&&now-groupStart<limit)
                budget=(std::max)(LaterWaitMs,limit-(now-groupStart));
        }
        void Join(Id caller,Id recipe,Id frame){
            lastFrame=frame;
            Lane* free=nullptr;
            for(auto& lane:callers){
                if(lane.vm==caller){lane.frame=frame;return;}
                if(!lane.vm&&!free)free=&lane;
            }
            if(free)*free={caller,recipe,frame};
            else budget=LaterWaitMs;
        }
    } later_;
    bool HostActive(Id now)const{return peerAt_&&now>=peerAt_&&now-peerAt_<=1500;}
    void ClearWait(){waitSlot_=0;waitSince_=0;}
    bool Open(const Birth& b)const{
        if(!b.slot||b.slot>contiguous_)return false;
        const auto& e=slots_[b.slot-1];
        return e.birth==b&&!e.body&&!e.returned&&!e.terminal;
    }
    static bool Available(const Pending& p,unsigned slot){
        return p.body&&(!p.reservedFor||p.reservedFor==slot);
    }
    // An accepted constructor can be a different actor from the winner of combat binding.
    // Once the slot is settled that constructor belongs to the local game.
    void FinishClaim(const Entry& e){
        if(!e.acceptedClaim)return;
        for(auto& p:pending_)if(p.reservedFor==e.birth.slot&&p.body==e.acceptedClaim){p={};return;}
    }
    unsigned SeparateSlot(LocalBody body)const{
        if(!body||!body.handle||!body.generation)return 0;
        for(unsigned i=0;i<contiguous_;++i){
            const auto& e=slots_[i];
            if(e.acceptedClaim==body&&e.createdGuestId&&e.createdGuestId!=body.id)return i+1;
        }
        return 0;
    }
    bool Surplus(const Pending& p,Id now)const{
        if(!p.body||now<p.at||now-p.at<PendingMs)return false;
        if(p.claim&&p.claim<=contiguous_){
            const auto& e=slots_[p.claim-1];
            if(e.acceptedClaim==p.body||(!e.returned&&!e.body&&!e.terminal&&e.birth.spawner==p.spawner))return false;
        }
        return true;
    }
    void BoundAt(Entry& e,Stamp stamp){
        if(!e.times.binding.tick&&stamp.tick){e.times.binding=stamp;++awaitingDraw_;}
    }
    void KeepEarly(Entry& e,Pending& p,Rank rank,Stamp stamp={}){
        e.times.constructor={p.frame,p.at};BoundAt(e,stamp);
        e.pairing={p.claim,rank};e.earlyPoint=p.point;e.earlyPointKnown=p.hasPoint;
        e.observed=p.observed;e.readBack=p.readBack;
        e.body=p.body;e.createdGuestId=p.body.id;e.returned=true;e.delivery=Delivery::Early;
        if(p.evidenceScope){
            const auto point=p.readBack?evidence::Point::From(p.observed):evidence::Point{};
            evidence::spawns.Constructor({p.evidenceScope,e.birth.spawner,e.birth.occurrence,
                e.birth.hostId,p.body.id,p.at,0,false,point},false);
        }
        wave_trace::Bound(scope_,e.birth,p.body,stamp.tick,static_cast<unsigned>(rank.kind),false,traceScope_);
        p={};FinishClaim(e);++counts_.pairedEarly;ClearWait();
    }
    void Snapshot(Report& report)const{
        report.scope=scope_;report.host=host_;report.counts=counts_;report.count=total_;report.contacts=contacts_;report.recent=recent_;
        for(unsigned i=0;i<total_;++i){const auto& e=slots_[i];
            report.rows[i]={e.birth,e.createdGuestId,e.requested,e.acceptedClaim.id,e.signature,e.pairing,e.claim,e.observed,e.earlyPoint,e.placed,e.readBack,e.terminal,e.guestPoint,e.earlyPointKnown,e.closedBy,e.delivery,e.bodyDeferred,e.registeredByRepair,e.birthRoot,e.times};
        }
    }
public:
    void Link(Scope s,bool host,bool fullClaims=false,Id traceScope=0){
        std::lock_guard guard(mutex_);
        traceScope_=traceScope;
        claimLimit_=fullClaims?ClaimSlots:LegacyClaimSlots;
        if(scope_==s&&host_==host)return;
        if(scope_&&(total_||counts_.early)){
            Snapshot(lastEncounter_);
            for(unsigned i=0;i<total_;++i){
                const auto& e=slots_[i];
                if(!e.birth.hostId||!e.createdGuestId||!e.signature.archetype)continue;
                if(history_.size()==Capacity*8){history_.pop_front();++historyDropped_;}
                history_.push_back({scope_,e.birth.spawner,e.birth.hostId,e.createdGuestId,e.signature.archetype,e.birth.occurrence});
            }
        }
        later_={};scope_=s;host_=host;constructorWaits_={};awaitingDraw_=0;slots_={};pending_={};claims_={};counts_={};contacts_=0;
        total_=contiguous_=sendCursor_=pendingCursor_=placementCursor_=missedWatermark_=0;peerAt_=nextMaintenance_=hostSample_=emptySent_=0;ClearWait();
    }
    bool Active(Scope s,bool host)const{std::lock_guard guard(mutex_);return bool(s)&&s==scope_&&host_==host;}
    bool TryActiveHost(Scope s)const{
        std::unique_lock guard(mutex_,std::try_to_lock);
        return guard&&s&&s==scope_&&host_;
    }
    void Gameplay(Scope s,Id tick){
        std::lock_guard guard(mutex_);if(host_&&scope_==s)hostSample_=tick;
    }
    bool GuestPoint(Scope scope,Id spawner,Id now,Point& point)const{
        std::lock_guard guard(mutex_);
        if(!host_||!scope||scope!=scope_||total_>=claimLimit_)return false;
        const auto& claim=claims_[total_];
        if(!claim.birth.slot||claim.birth.spawner!=spawner||now<claim.receivedAt||now-claim.receivedAt>=PendingMs)return false;
        point=claim.birth.point;
        return true;
    }
    unsigned ClaimLimit(Scope s)const{std::lock_guard guard(mutex_);return s&&s==scope_?claimLimit_:0;}
    unsigned SlotsUsed(Scope s)const{
        std::lock_guard guard(mutex_);return s&&s==scope_?(host_?total_:GuestSlotsUsed()):0;
    }
    unsigned Contiguous(Scope s)const{std::lock_guard guard(mutex_);return s&&s==scope_?contiguous_:0;}
    bool Publish(Scope scope,Birth birth,const Point* observed=nullptr,bool guestPointApplied=false,Signature signature={},bool expectSignature=false,unsigned* publishedSlot=nullptr){
        std::lock_guard guard(mutex_);
        if(!host_||scope!=scope_||total_>=Capacity)return false;
        birth.slot=static_cast<std::uint16_t>(total_+1);
        if(!Valid({scope,birth,birth.slot,false,false,false,signature,expectSignature}))return false;
        for(unsigned i=0;i<total_;++i)if(slots_[i].birth.hostId==birth.hostId||
               (slots_[i].birth.spawner==birth.spawner&&slots_[i].birth.occurrence==birth.occurrence))return false;
        auto& e=slots_[total_++];e.birth=birth;e.signature=signature;e.expectSignature=expectSignature;
        if(guestPointApplied&&birth.slot<=claimLimit_){
            const auto& claim=claims_[birth.slot-1].birth;
            e.guestPoint=claim.slot==birth.slot&&claim.spawner==birth.spawner&&birth.hasPoint&&claim.point==birth.point;
            if(e.guestPoint)++counts_.claimsApplied;
        }
        if(observed&&ValidPoint(*observed)){e.observed=*observed;e.readBack=true;}
        contiguous_=total_;++counts_.published;if(publishedSlot)*publishedSlot=birth.slot;return true;
    }
    bool NeedsSignature(Scope s,Id id)const{
        std::lock_guard guard(mutex_);
        if(!host_||s!=scope_||!id)return false;
        for(unsigned i=0;i<total_;++i)if(slots_[i].birth.hostId==id)return !slots_[i].signature;
        return false;
    }
    void SupplySignature(Scope s,Id id,Signature signature){
        if(!signature)return;
        std::lock_guard guard(mutex_);
        if(!host_||s!=scope_)return;
        for(unsigned i=0;i<total_;++i){auto& e=slots_[i];
            if(e.birth.hostId==id&&!e.signature){e.signature=signature;e.expectSignature=false;e.sent=0;return;}
        }
    }
    // Deliver every new record first. Cycle the immutable history for late arrivals or lost packets.
    bool NextMessage(Scope s,Id now,Message& out){
        std::lock_guard guard(mutex_);
        if(s!=scope_||!s||!now)return false;
        if(!host_){
            for(auto& p:pending_){
                if(!p.body||!p.hasPoint||!p.claim||p.claim>claimLimit_||slots_[p.claim-1].birth.slot||
                   now<p.at||now-p.at>=PendingMs||(p.sent&&(now<p.sent||now-p.sent<300)))continue;
                out={s,{p.spawner,0,0,p.claim,0,p.point,true},p.claim,false,true,true};
                p.sent=now;return true;
            }
            return false;
        }
        const bool active=hostSample_&&now>=hostSample_&&now-hostSample_<=500;
        if(!total_){
            if(!active||(emptySent_&&now-emptySent_<300))return false;
            out={s,{},0,false,true};emptySent_=now;return true;
        }
        unsigned index=0;while(index<total_&&slots_[index].sent)++index;
        if(index==total_){
            index=sendCursor_%total_;const auto sent=slots_[index].sent;
            if(now<sent||now-sent<300)return false;
            ++sendCursor_;
        }
        auto& e=slots_[index];e.sent=now;
        out={s,e.birth,static_cast<std::uint16_t>(total_),false,active,false,e.signature,e.expectSignature};return true;
    }
    bool Receive(const Message& m,Id now,bool precedesCombat=false){
        if(!Valid(m)||!now)return false;
        std::lock_guard guard(mutex_);
        if(m.claim){
            if(!host_||m.scope!=scope_||m.birth.slot>claimLimit_)return false;
            auto& claim=claims_[m.birth.slot-1];
            if(claim.birth.slot)return claim.birth==m.birth;
            if(m.birth.slot<=total_)return false;
            claim={m.birth,now};++counts_.claimsReceived;return true;
        }
        if(!Guest(m.scope))return false;
        if(!m.birth.slot){if(!total_)peerAt_=now;return true;}
        auto& e=slots_[m.birth.slot-1];
        if(e.birth.slot&&(e.birth!=m.birth||(e.signature&&m.signature&&e.signature!=m.signature))){++counts_.conflicts;return false;}
        if(!e.birth.slot){
            for(const auto& old:slots_)if(old.birth.slot&&(old.birth.hostId==m.birth.hostId||
               (old.birth.spawner==m.birth.spawner&&old.birth.occurrence==m.birth.occurrence))){++counts_.conflicts;return false;}
            e.birth=m.birth;e.seen=now;++counts_.received;later_.stalled=false;
            for(const auto& p:pending_)if(p.claim==m.birth.slot&&p.spawner==m.birth.spawner&&p.body){e.times.constructor={p.frame,p.at};break;}
            if(precedesCombat&&!m.terminal)for(auto& p:pending_){
                if(p.body&&p.at<=now&&p.claim==m.birth.slot&&p.spawner==m.birth.spawner&&!p.reservedFor){
                    p.reservedFor=m.birth.slot;break;
                }
            }
        }
        if(!e.signature)e.expectSignature|=m.expectSignature;
        if(m.signature){e.signature=m.signature;e.expectSignature=false;}
        if(m.terminal&&!e.terminal){if(e.times.binding.tick&&!e.times.visible.tick)--awaitingDraw_;e.terminal=true;e.closedBy=Source::HostBirth;FinishClaim(e);}
        total_=(std::max)(total_,static_cast<unsigned>(m.total));peerAt_=m.active?now:0;
        // Reports can arrive out of order between VM checks. Begin only
        // grants a new budget after the missing slot changes.
        if(!m.active&&later_.slot>contiguous_)later_.budget=LaterWaitMs;
        while(contiguous_<total_&&slots_[contiguous_].birth.slot)++contiguous_;
        return true;
    }
    Choice Peek(Scope s,unsigned afterSlot=0)const{
        std::lock_guard guard(mutex_);const auto i=NextSlot(afterSlot);
        if(!Guest(s)||i>=contiguous_)return {};
        const auto& e=slots_[i];return {e.birth,e.body,e.terminal,e.signature};
    }
    void TraceFrontier(Scope s,wave_trace::Row& row)const{
        std::unique_lock guard(mutex_,std::try_to_lock);
        if(!guard){wave_trace::journal.Lost();return;}
        if(Guest(s))row.frontier=contiguous_;
    }
    void Conflict(Scope s,Id recipe){
        const auto it=std::lower_bound(Templates.begin(),Templates.end(),recipe);
        if(it==Templates.end()||*it!=recipe)return;
        std::lock_guard guard(mutex_);
        if(Guest(s))later_.conflict[it-Templates.begin()]=true;
    }
    void RefusedInspection(Scope s,Id caller,Id frame){
        std::lock_guard guard(mutex_);
        if(!Guest(s)||!later_.Release(caller,frame))return;
        if(later_.slot>contiguous_&&std::none_of(later_.callers.begin(),later_.callers.end(),
                [](const auto& lane){return lane.vm!=0;}))later_.budget=LaterWaitMs;
    }
    void CancelLater(Scope s,Id caller){
        std::lock_guard guard(mutex_);
        if(!Guest(s)||!later_.slot)return;
        later_.Release(caller,later_.lastFrame);
        if(later_.slot>contiguous_)later_.budget=LaterWaitMs;
    }
    bool Wait(Scope s,Id now,bool lookMissing,LocalBody unavailable={},wave_trace::Row* trace=nullptr,
              Id confirmedRecipe=0,Id caller=0,Id frame=0){
        std::lock_guard guard(mutex_);if(!Guest(s))return false;
        const auto i=NextSlot();
        later_.Prune(caller,confirmedRecipe,frame);
        if(i>=Capacity)later_.Release(caller,frame);
        if(i>=Capacity)return false;
        const bool awaitingBody=i<contiguous_&&unavailable&&slots_[i].body==unavailable&&!slots_[i].terminal;
        if(trace){trace->frontier=contiguous_;trace->gateSlot=i+1;}
        if(awaitingBody)slots_[i].bodyDeferred=true;
        if(i<contiguous_&&!awaitingBody&&(slots_[i].body||slots_[i].terminal||!lookMissing)){later_.Release(caller,frame);ClearWait();return false;}
        if(trace)trace->reason=awaitingBody?"unreadable body":i<contiguous_?"look":total_?"missing birth":"opening";
        if(i>=contiguous_&&total_&&missedWatermark_==contiguous_+1){
            later_.Release(caller,frame);
            if(trace)trace->end="expired frontier";
            return false;
        }
        if(waitSlot_!=i+1){waitSince_=now;waitSlot_=i+1;}
        if(i>=contiguous_&&total_&&i){
            const bool eligible=confirmedRecipe&&caller&&frame&&HostActive(now)&&later_.Human(confirmedRecipe);
            later_.Begin(i+1,waitSince_,frame,eligible);
            if(!eligible)later_.budget=LaterWaitMs;
            if(eligible)later_.Join(caller,confirmedRecipe,frame);
            else later_.Release(caller,frame);
            if(trace){trace->firstWait=later_.first;trace->deadline=later_.first+later_.budget;}
            if(now>=later_.first&&now-later_.first<later_.budget)return true;
            later_.Release(caller,frame);
            later_.stalled=true;missedWatermark_=contiguous_+1;
            if(trace)trace->end="timeout";
            return false;
        }
        const auto budget=awaitingBody?BodyWaitMs:total_?LaterWaitMs:OpeningWaitMs;
        if(trace){trace->firstWait=waitSince_;trace->deadline=waitSince_+budget;}
        if(now<waitSince_||now-waitSince_<budget)return true;
        later_.Release(caller,frame);
        if(trace)trace->end="timeout";
        if(i>=contiguous_&&total_)missedWatermark_=contiguous_+1;
        return false;
    }
    // A coroutine owns its deadline even when another VM lane consumes a slot.
    // The coordinator can deliver birth, signature and look on different passes.
    bool Wait(Scope scope, Id now, Id vmFrame, Id spawner, bool missing, Id budget) {
        std::lock_guard guard(mutex_);
        if (!Guest(scope) || !vmFrame || !spawner) return false;
        ConstructorWait* free = nullptr;
        for (auto& entry : constructorWaits_) {
            if (entry.frame == vmFrame && entry.spawner == spawner) {
                if (missing && now >= entry.since && now - entry.since < budget) return true;
                entry = {};
                return false;
            }
            if (!entry.frame || (now >= entry.since && now - entry.since > 60000)) free = &entry;
        }
        if (!missing || !free) return false;
        *free = {vmFrame, spawner, now};
        return true;
    }
    bool RememberEarly(Scope s,Id spawner,LocalBody body,Id now,const Point* point=nullptr,const Point* observed=nullptr,Id frame=0,Id evidenceScope=0){
        if(!body||!WaveTemplate(spawner))return false;
        std::lock_guard guard(mutex_);if(!Guest(s))return false;
        for(unsigned i=0;i<contiguous_;++i)if(slots_[i].acceptedClaim==body||slots_[i].body==body)return false;
        for(const auto& p:pending_)if(p.body&&p.body.id==body.id)return false;
        const unsigned claim=GuestSlotsUsed()+1;
        for(auto& p:pending_)if(!p.body){
            p={body,spawner,now,static_cast<std::uint16_t>((std::min)(claim,Capacity+1))};
            if(point&&ValidPoint(*point)){p.point=*point;p.hasPoint=true;}
            if(observed&&ValidPoint(*observed)){p.observed=*observed;p.readBack=true;}
            p.frame=frame;p.evidenceScope=evidenceScope;
            if(p.claim&&p.claim<=Capacity)slots_[p.claim-1].claim={p.point,p.observed,p.hasPoint,p.readBack,body.id,spawner,now};
            ClearWait();++counts_.early;return true;
        }
        return false;
    }
    void NoteCandidate(Scope s,const Choice& choice,LocalBody body,Id now,const char* check,const LocalBody* observed=nullptr){
        std::lock_guard guard(mutex_);
        if(!Guest(s)||!Open(choice.birth))return;
        auto& claim=slots_[choice.birth.slot-1].claim;
        if(body.id&&body.id==claim.stockId){claim.check=check;claim.checkedAt=now;
            if(observed){claim.expected=body;claim.observedBody=*observed;claim.mismatchAt=now;claim.mismatch=check;}
        }
    }
    void ConstructorSeen(Scope s,const Birth& b,Stamp stamp){
        std::lock_guard guard(mutex_);
        if(Guest(s)&&Open(b)&&!slots_[b.slot-1].times.constructor.tick)slots_[b.slot-1].times.constructor=stamp;
    }
    bool AwaitingSignature(Scope s,const Choice& choice,Id now)const{
        std::lock_guard guard(mutex_);
        if(!Guest(s)||!Open(choice.birth))return false;
        const auto& e=slots_[choice.birth.slot-1];
        if(!e.expectSignature||now<e.seen||now-e.seen>=RepairGraceMs)return false;
        return std::any_of(pending_.begin(),pending_.end(),[&](const Pending& p){return Available(p,choice.birth.slot)&&p.spawner==choice.birth.spawner;});
    }
    // The spawn thread owns the native actors. Copy handles here, then read the game with the ledger unlocked.
    LocalBody ReserveExact(Scope s,const Birth& birth){
        std::lock_guard guard(mutex_);
        if(!Guest(s)||!Open(birth))return {};
        for(auto& pending:pending_){
            if(pending.body.id!=birth.hostId||pending.spawner!=birth.spawner||!Available(pending,birth.slot))continue;
            pending.reservedFor=birth.slot;
            return pending.body;
        }
        return {};
    }
    unsigned Candidates(Scope s,const Choice& choice,std::array<LocalBody,Capacity>& out,LocalBody* reserved=nullptr)const{
        std::lock_guard guard(mutex_);
        if(!Guest(s)||!Open(choice.birth)||!choice.signature||slots_[choice.birth.slot-1].signature!=choice.signature)return 0;
        unsigned count{};
        if(reserved)*reserved={};
        for(const auto& p:pending_)if(Available(p,choice.birth.slot)){
            out[count++]=p.body;
            if(reserved&&p.reservedFor==choice.birth.slot)*reserved=p.body;
        }
        return count;
    }
    LocalBody ReserveNominal(Scope s,const Choice& choice){
        std::lock_guard guard(mutex_);
        if(!Guest(s)||!Open(choice.birth)||!choice.signature||slots_[choice.birth.slot-1].signature!=choice.signature)return {};
        for(auto& p:pending_)if(Available(p,choice.birth.slot)&&p.claim==choice.birth.slot&&p.spawner==choice.birth.spawner){
            p.reservedFor=choice.birth.slot;
            return p.body;
        }
        return {};
    }
    bool ConfirmClaim(Scope s,const Choice& choice,LocalBody original,LocalBody current,Signature type){
        if(!original||original.id!=current.id||!current.handle||!current.generation||
           (original.actor!=current.actor&&(!original.handle||!original.generation))||
           (original.handle&&original.handle!=current.handle)||(original.generation&&original.generation!=current.generation)||
           !type||type.npcClass!=choice.signature.npcClass||type.archetype!=choice.signature.archetype)return false;
        std::lock_guard guard(mutex_);
        if(!Guest(s)||!Open(choice.birth))return false;
        auto& e=slots_[choice.birth.slot-1];
        if(e.signature!=choice.signature)return false;
        for(auto& p:pending_)if(p.body==original&&(p.at<=e.seen||(p.body.id==choice.birth.hostId&&p.spawner==choice.birth.spawner))&&p.reservedFor==choice.birth.slot){
            e.acceptedClaim=p.body=current;return true;
        }
        return false;
    }
    bool ReleaseExact(Scope s,const Choice& choice,LocalBody prior){
        std::lock_guard guard(mutex_);
        if(!Guest(s)||!Open(choice.birth)||prior.id!=choice.birth.hostId)return false;
        auto& e=slots_[choice.birth.slot-1];
        for(auto& p:pending_)if(p.body==prior&&p.spawner==choice.birth.spawner&&p.reservedFor==choice.birth.slot){
            e.times.constructor={p.frame,p.at};e.times.priorGone=true;
            if(e.acceptedClaim==prior)e.acceptedClaim={};
            p={};return true;
        }
        return false;
    }
    bool RefreshBound(Scope s,const Choice& choice,LocalBody live){
        std::lock_guard guard(mutex_);
        if(!Guest(s)||!choice.birth.slot||choice.birth.slot>contiguous_||!live||!live.handle||!live.generation)return false;
        auto& e=slots_[choice.birth.slot-1];
        if(e.terminal||e.returned||e.birth!=choice.birth||e.body!=choice.body||e.body.id!=live.id||
           live.handle!=e.body.handle||live.generation!=e.body.generation)return false;
        e.body=live;return true;
    }
    bool NeedsReplacement(Scope s,const Birth& b)const{
        std::lock_guard guard(mutex_);
        return Guest(s)&&Open(b)&&slots_[b.slot-1].times.priorGone;
    }
    bool BeginConstructor(Scope s,const Birth& b,bool freshHost,Stamp stamp={}){
        std::lock_guard guard(mutex_);
        if(!Guest(s)||!Open(b))return false;
        auto& e=slots_[b.slot-1];auto& t=e.times;
        if(e.constructorBusy||e.unregisteredReturn)return false;
        if(t.priorGone){
            if(!freshHost||!b.hasPoint||t.replacementTried)return false;
            t.replacementTried=true;t.replacement=stamp;
        }
        e.constructorBusy=true;return true;
    }
    void EndConstructor(Scope s,const Birth& b,bool unregisteredReturn){
        std::lock_guard guard(mutex_);
        if(!Guest(s)||!b.slot||b.slot>contiguous_)return;
        auto& e=slots_[b.slot-1];
        if(e.birth==b){e.constructorBusy=false;e.unregisteredReturn|=unregisteredReturn;}
    }
    bool WantsDraw()const{return awaitingDraw_.load(std::memory_order_relaxed)!=0;}
    bool VisibleDraw(Scope s,Id spawner,unsigned occurrence,LocalBody body,Stamp stamp){
        std::lock_guard guard(mutex_);
        if(!Guest(s)||!body.handle||!body.generation||!stamp.frame||!stamp.tick)return false;
        for(unsigned i=0;i<contiguous_;++i){
            auto& e=slots_[i];
            if(e.birth.spawner!=spawner||e.birth.occurrence!=occurrence)continue;
            if(!e.terminal&&e.body.id==body.id&&e.body.handle==body.handle&&e.body.generation==body.generation&&
               e.times.binding.tick&&stamp.tick>=e.times.binding.tick&&stamp.frame>=e.times.binding.frame&&!e.times.visible.tick){
                e.times.visible=stamp;--awaitingDraw_;return true;
            }
            return false;
        }
        return false;
    }
    unsigned SeparateClaim(Scope s,LocalBody body)const{
        std::lock_guard guard(mutex_);return Guest(s)?SeparateSlot(body):0;
    }
    void NoteClaimContact(Scope s,LocalBody body,ClaimContact contact){
        std::lock_guard guard(mutex_);
        if(!Guest(s)||!contact.slot||SeparateSlot(body)!=contact.slot)return;
        recent_[contacts_++%recent_.size()]=contact;
    }
    template<class Record>
    bool Bind(Scope s,const Choice& choice,LocalBody winner,Rank rank,Record record,Stamp stamp={}){
        std::lock_guard guard(mutex_);
        if(!Guest(s)||!Open(choice.birth)||!choice.signature||slots_[choice.birth.slot-1].signature!=choice.signature||
           !winner||rank.kind==Match::None)return false;
        for(auto& p:pending_)if(Available(p,choice.birth.slot)&&p.body==winner){
            if(!record())return false;
            KeepEarly(slots_[choice.birth.slot-1],p,rank,stamp);
            return true;
        }
        return false;
    }
    template<class Record>
    bool BindOrdinal(Scope s,const Choice& choice,LocalBody body,Id now,Record record,Id frame=0){
        std::lock_guard guard(mutex_);
        if(!Guest(s)||!Open(choice.birth))return false;
        const auto& e=slots_[choice.birth.slot-1];
        if(e.signature||(e.expectSignature&&(now<e.seen||now-e.seen<RepairGraceMs)))return false;
        for(auto& p:pending_)if(p.body==body&&p.claim==choice.birth.slot&&p.spawner==choice.birth.spawner){
            if(!record())return false;
            KeepEarly(slots_[choice.birth.slot-1],p,{},{frame,now});
            return true;
        }
        return false;
    }
    enum class Use {Natural,Backfill,Early,Terminal};
    template<class Record>
    bool FinishAndRecord(Scope s,const Birth& b,LocalBody body,Use use,Record record,Id requested=0,bool placed=false,const Point* readBack=nullptr,Rank checked={},Stamp stamp={}){
        std::lock_guard guard(mutex_);
        if(!Guest(s)||!b.slot||b.slot>contiguous_)return false;
        auto& e=slots_[b.slot-1];
        if(e.birth!=b||e.returned||((!body||e.terminal)&&use!=Use::Terminal)||
           (e.body&&e.body!=body&&use!=Use::Terminal))return false;
        if(use==Use::Terminal&&(!e.terminal||body!=LocalBody{}))return false;
        if(use==Use::Backfill&&e.body)return false;
        if(use!=Use::Early&&!record())return false;
        if(use==Use::Natural){
            e.delivery=e.body?Delivery::Adopted:Delivery::Natural;
            if(e.body)++counts_.adopted;
            else if(requested!=b.spawner)++counts_.substituted;
        }
        if(use==Use::Early){
            auto p=std::find_if(pending_.begin(),pending_.end(),[&](const Pending& x){return x.body==body&&x.claim==b.slot&&x.spawner==b.spawner;});
            if(e.signature||p==pending_.end()||!record())return false;
            KeepEarly(e,*p,{},stamp);
        }
        if(use==Use::Backfill){++counts_.backfills;e.registeredByRepair=true;e.pairing={0,checked};}
        if(use==Use::Terminal){++counts_.suppressed;e.delivery=Delivery::HostEnded;}
        if(placed){++counts_.placed;e.placed=true;}
        if(requested)e.requested=requested;
        if(readBack&&ValidPoint(*readBack)){e.observed=*readBack;e.readBack=true;}
        if(body){
            if(!e.times.constructor.tick)e.times.constructor=stamp;
            BoundAt(e,stamp);e.createdGuestId=body.id;
        }
        if(body&&use!=Use::Early)wave_trace::Bound(s,b,body,stamp.tick,static_cast<unsigned>(e.pairing.rank.kind),
            e.registeredByRepair,traceScope_,use==Use::Natural&&bool(e.body));
        e.body=body;e.returned=use!=Use::Backfill;FinishClaim(e);ClearWait();return true;
    }
    bool Finish(Scope s,const Birth& b,LocalBody body,Use use,Id requested=0,bool placed=false,const Point* readBack=nullptr,Stamp stamp={}){
        return FinishAndRecord(s,b,body,use,[]{return true;},requested,placed,readBack,{},stamp);
    }
    // A local body's disappearance cannot certify a remote death. A later
    // stock call may still acquire it after the game's handle becomes readable.
    void Unavailable(Scope s,const Choice& c,bool localEnded){
        std::lock_guard guard(mutex_);
        if(!Guest(s)||!c.body||!c.birth.slot||c.birth.slot>contiguous_)return;
        auto& e=slots_[c.birth.slot-1];
        if(e.birth!=c.birth||e.body!=c.body||e.returned||e.terminal)return;
        e.bodyDeferred=true;
        if(localEnded){e.returned=true;e.delivery=Delivery::LocalEnded;FinishClaim(e);ClearWait();}
    }
    void RetireUnassigned(Scope s,LocalBody body,Id spawner,Id now){
        std::lock_guard guard(mutex_);
        if(!Guest(s)||!body)return;
        for(const auto& p:pending_)if(p.body.id==body.id)return;
        for(auto& p:pending_)if(!p.body){
            p={body,spawner,now};p.reservedFor=Capacity+1;return;
        }
    }
    bool EmptyForFirstBody(Scope scope,const Birth& b)const{
        std::lock_guard guard(mutex_);
        if(!Guest(scope)||!Open(b))return false;
        const auto& e=slots_[b.slot-1];
        if(e.createdGuestId||e.acceptedClaim.actor)return false;
        return std::none_of(pending_.begin(),pending_.end(),[&](const Pending& p){
            return p.body.actor&&(p.body.id==b.hostId||p.reservedFor==b.slot||
                                  (p.spawner==b.spawner&&p.claim==b.slot));
        });
    }
    void RegisteredOriginal(Scope scope,const Birth& b,LocalBody body,bool firstBody=false,Stamp stamp={}){
        std::lock_guard guard(mutex_);
        if(!Guest(scope)||!b.slot||b.slot>Capacity||!body)return;
        auto& e=slots_[b.slot-1];
        if(e.birth!=b||e.returned||e.terminal||e.body)return;
        for(auto& p:pending_)if(p.body.id==body.id&&p.body.actor==body.actor&&
            (!p.body.handle||p.body.handle==body.handle)&&(!p.body.generation||p.body.generation==body.generation))p={};
        if(!e.times.constructor.tick)e.times.constructor=stamp;
        BoundAt(e,stamp);
        e.body=body;e.acceptedClaim=firstBody?LocalBody{}:body;e.createdGuestId=body.id;e.returned=true;e.delivery=Delivery::Natural;
        if(firstBody){e.delivery=Delivery::FirstBody;e.registeredByRepair=true;++counts_.backfills;}
        wave_trace::Bound(scope,b,body,stamp.tick,static_cast<unsigned>(e.pairing.rank.kind),firstBody,traceScope_);
        e.requested=b.spawner;ClearWait();
    }
    void DirectorConstructor(Scope s,const Birth& b,LocalBody body,bool imposed,const Point* actual){
        std::lock_guard guard(mutex_);
        if(!Guest(s)||!b.slot||b.slot>contiguous_||!body)return;
        auto& e=slots_[b.slot-1];
        if(e.birth!=b||e.terminal||(e.body&&e.body!=body))return;
        if(imposed&&!e.placed){e.placed=true;++counts_.placed;}
        if(actual&&ValidPoint(*actual)){e.observed=*actual;e.readBack=true;}
    }
    // Only the game thread services native placement. Registration can also complete on the network thread.
    Choice PendingPlacement(Scope s,Id now){
        std::lock_guard guard(mutex_);
        if(!Guest(s))return {};
        for(unsigned step=0;step<contiguous_;++step){
            const unsigned i=(placementCursor_+step)%contiguous_;
            auto& e=slots_[i];
            if(e.terminal||e.birthRoot.tick||!e.body||!e.birth.hasPoint||
               (e.lastPlacementTry&&now>=e.lastPlacementTry&&now-e.lastPlacementTry<100))continue;
            placementCursor_=i+1;e.lastPlacementTry=now;return {e.birth,e.body,false,e.signature};
        }
        return {};
    }
    Id PlacementBinding(Scope s,const Birth& b,LocalBody body,const PlacementReadback* readback=nullptr){
        std::lock_guard guard(mutex_);
        if(!Guest(s)||!b.slot||b.slot>contiguous_)return 0;
        auto& e=slots_[b.slot-1];
        if(e.birth!=b||e.terminal||e.birthRoot.tick||!body||e.body!=body)return 0;
        if(readback){
            if(!readback->tick||readback->tick<e.seen||!ValidPoint(readback->actual))return 0;
            e.birthRoot=*readback;
        }
        return e.seen;
    }
    Work Maintain(Scope s,Id now,const std::array<bool,Capacity>* ordinary=nullptr){
        std::lock_guard guard(mutex_);
        if(!Guest(s)||!HostActive(now)||now<nextMaintenance_)return {};
        nextMaintenance_=now+40;
        for(unsigned i=0;i<contiguous_;++i){
            auto& e=slots_[i];
            if(ordinary&&!(*ordinary)[i])continue;
            if(e.returned||e.terminal||e.body||now<e.seen||now<e.retry)continue;
            // Give this VM's normal wave call first opportunity to consume a newly arrived slot.
            if(now-e.seen<40||(e.expectSignature&&now-e.seen<RepairGraceMs))continue;
            if(e.signature){
                if(std::any_of(pending_.begin(),pending_.end(),[&](const Pending& p){return Available(p,i+1);})){
                    e.retry=now+160;
                    return {Job::Resolve,{e.birth,{},false,e.signature},{},now-e.seen>=RepairGraceMs};
                }
            }else for(const auto& p:pending_)if(Available(p,i+1)&&p.claim==i+1&&p.spawner==e.birth.spawner){
                e.retry=now+160;return {Job::Pair,{e.birth,{},false},p};
            }
            if(now-e.seen>=RepairGraceMs){
                e.retry=now+600;return {Job::Backfill,{e.birth,{},false,e.signature},{}};
            }
        }
        if(!ordinary&&contiguous_==total_)for(unsigned scan=0;scan<Capacity;++scan){
            const auto& p=pending_[pendingCursor_++%Capacity];
            if(Surplus(p,now))return {Job::Retire,{},p};
        }
        return {};
    }
    // Same lock order as FinishAndRecord. Never claim a stock return that
    // has not yet reached the roster, including out-of-order signed births.
    template<class Admit> const char* WithoutWave(Scope s,Id id,Admit admit)const{
        std::lock_guard guard(mutex_);
        if(!s||scope_!=s)return "wave scope changed";
        for(const auto& p:pending_)if(p.body.id==id)return "pending wave";
        for(const auto& e:slots_)if(e.birth.hostId==id||e.body.id==id||e.createdGuestId==id||
            e.acceptedClaim.id==id||e.claim.stockId==id)return "wave identity";
        return admit();
    }
    bool MayRetire(Scope s,LocalBody body,Id now)const{
        std::lock_guard guard(mutex_);
        if(!Guest(s)||contiguous_!=total_||!HostActive(now))return false;
        for(const auto& p:pending_)if(p.body==body)return Surplus(p,now);
        return false;
    }
    void Forget(Scope s,LocalBody body,bool retired){
        std::lock_guard guard(mutex_);if(!Guest(s))return;
        for(auto& p:pending_)if(p.body==body){p={};if(retired)++counts_.retired;return;}
    }
    bool Terminal(Scope s,const Birth& b){
        std::lock_guard guard(mutex_);if(!Guest(s)||!b.slot||b.slot>contiguous_||slots_[b.slot-1].birth!=b)return false;
        auto& e=slots_[b.slot-1];
        if(!e.terminal){if(e.times.binding.tick&&!e.times.visible.tick)--awaitingDraw_;e.terminal=true;e.closedBy=Source::HostRoster;FinishClaim(e);}
        return true;
    }
    Counters Status()const{std::lock_guard guard(mutex_);return counts_;}
private:
    static const char* DeliveryName(Delivery d){
        switch(d){case Delivery::Natural:return "natural";case Delivery::Adopted:return "adopted";
        case Delivery::Early:return "early";case Delivery::HostEnded:return "host-ended";
        case Delivery::FirstBody:return "first-body-repair";case Delivery::LocalEnded:return "local-ended";default:return "pending";}
    }
    static const char* BindingMethod(const Pairing& p){
        switch(p.rank.kind){
        case Match::Identity:return p.earlySlot?"identity":"backfill-identity";
        case Match::Archetype:return p.earlySlot?"archetype":"backfill-archetype";
        case Match::Indexed:return "indexed";
        default:return "";
        }
    }
    static std::string FormatRows(const Report& report){
        const auto& rows=report.rows;const auto count=report.count;
        const auto pos=[](const Point& p){return "["+std::to_string(p[0])+","+std::to_string(p[1])+","+std::to_string(p[2])+"]";};
        std::string log="[";bool first=true;
        for(unsigned i=0;i<count;++i){const auto& e=rows[i];const auto& b=e.birth;if(!b.slot)continue;
            if(!first)log+=",";first=false;
            log+="{\"serial\":"+std::to_string(b.slot)+",\"spawner\":\""+std::to_string(b.spawner)+"\",\"occurrence\":"+std::to_string(b.occurrence)+
                ",\"hostId\":"+std::to_string(b.hostId)+",\"location\":\""+std::to_string(b.location)+"\",\"point\":"+(b.hasPoint?pos(b.point):"null")+
                ",\"guestClaimConstructorPoint\":"+(e.claim.hasPoint?pos(e.claim.point):"null")+",\"guestClaimObserved\":"+(e.claim.readBack?pos(e.claim.observed):"null")+
                ",\"nativeClass\":"+std::to_string(e.signature.npcClass)+",\"nativeSourceId\":\""+std::to_string(e.signature.sourceId)+"\",\"archetype\":\""+std::to_string(e.signature.archetype)+"\""+
                ",\"stockConstructorId\":"+std::to_string(e.claim.stockId)+",\"stockSpawner\":"+std::to_string(e.claim.spawner)+
                ",\"lastIdentityMismatch\":\""+e.claim.mismatch+"\",\"mismatchAt\":"+std::to_string(e.claim.mismatchAt)+
                ",\"expectedId\":"+std::to_string(e.claim.expected.id)+",\"observedId\":"+std::to_string(e.claim.observedBody.id)+
                ",\"expectedGeneration\":"+std::to_string(e.claim.expected.generation)+",\"observedGeneration\":"+std::to_string(e.claim.observedBody.generation)+
                ",\"expectedSlot\":"+std::to_string(e.claim.expected.handle)+",\"observedSlot\":"+std::to_string(e.claim.observedBody.handle)+
                ",\"stockReturnedAt\":"+std::to_string(e.claim.at)+",\"stockCandidateCheck\":\""+e.claim.check+
                "\",\"stockCheckedAt\":"+std::to_string(e.claim.checkedAt)+",\"combatRegistration\":\""+
                (e.guestId?(e.pairing.earlySlot?"registered early stock":e.registeredByRepair?"registered repair":"registered stock"):"unregistered")+
                "\",\"acceptedClaimGuestId\":"+std::to_string(e.acceptedId)+",\"combatBinding\":\""+BindingMethod(e.pairing)+"\",\"earlySpawnSlot\":"+std::to_string(e.pairing.earlySlot)+
                ",\"bindingDistance\":"+(e.pairing.rank.kind==Match::None?"null":std::to_string(std::sqrt(e.pairing.rank.distanceSquared)))+
                ",\"constructorFrame\":"+std::to_string(e.times.constructor.frame)+",\"constructorTick\":"+std::to_string(e.times.constructor.tick)+
                ",\"replacementFrame\":"+std::to_string(e.times.replacement.frame)+",\"replacementTick\":"+std::to_string(e.times.replacement.tick)+
                ",\"bindingFrame\":"+std::to_string(e.times.binding.frame)+",\"bindingTick\":"+std::to_string(e.times.binding.tick)+
                ",\"firstVisibleRender\":"+std::to_string(e.times.visible.frame)+",\"firstVisibleTick\":"+std::to_string(e.times.visible.tick)+
                ",\"priorGone\":"+(e.times.priorGone?"true":"false")+",\"replacementTried\":"+(e.times.replacementTried?"true":"false")+
                ",\"requested\":\""+std::to_string(e.requested)+"\",\"guestId\":"+std::to_string(e.guestId)+",\"hostTerminal\":"+(e.terminal?"true":"false")+
                ",\"hostClosureSource\":\""+(e.closedBy==Source::HostBirth?"birth":e.closedBy==Source::HostRoster?"roster":"none")+
                "\",\"stockDelivery\":\""+DeliveryName(e.delivery)+"\",\"bodyDeferred\":"+(e.bodyDeferred?"true":"false")+
                ",\"passedToConstructor\":"+(e.placed?"true":"false")+",\"guestPointAtHostBirth\":"+(e.guestPoint?"true":"false")+
                ",\"signedBirthVerifiedTick\":"+std::to_string(e.birthRoot.tick)+",\"signedBirthObserved\":"+(e.birthRoot.tick?pos(e.birthRoot.actual):"null")+
                ",\"signedBirthCorrected\":"+(e.birthRoot.corrected?"true":"false")+",\"signedBirthUsedCurrentHost\":"+(e.birthRoot.fromCurrentHost?"true":"false")+
                ",\"earlyGuestConstructorPoint\":"+(e.earlyPointKnown?pos(e.earlyPoint):"null")+",\"observed\":"+(e.readBack?pos(e.observed):"null")+"}";
        }
        return log+"]";
    }
    static std::string FormatContacts(const Report& r){
        std::string out="[";
        const Id first=r.contacts>r.recent.size()?r.contacts-r.recent.size():0;
        for(Id i=first;i<r.contacts;++i){
            const auto& c=r.recent[i%r.recent.size()];const auto& row=r.rows[c.slot-1];
            if(i!=first)out+=',';
            out+="{\"order\":"+std::to_string(i+1)+",\"slot\":"+std::to_string(c.slot)+",\"hostId\":"+std::to_string(row.birth.hostId)+
                ",\"guestId\":"+std::to_string(row.acceptedId)+",\"combatGuestId\":"+std::to_string(row.guestId)+
                ",\"attackType\":"+std::to_string(c.attack)+",\"weapon\":"+std::to_string(c.weapon)+",\"nominal\":"+std::to_string(c.nominal)+
                ",\"beforeHp\":"+(c.before>=0?std::to_string(c.before):"null")+",\"afterHp\":"+(c.after>=0?std::to_string(c.after):"null")+"}";
        }
        return out+"]";
    }
public:
    std::string Journal()const{
        Report r;{std::lock_guard guard(mutex_);Snapshot(r);}return FormatRows(r);
    }
    std::string ReportJson()const{
        Report r;bool current;std::deque<HistoricBirth> history;Id dropped{};
        {std::lock_guard guard(mutex_);
            history=history_;dropped=historyDropped_;
            current=total_||counts_.early||!lastEncounter_.scope;
            if(current)Snapshot(r);else r=lastEncounter_;
        }
        std::string prior="[";
        for(const auto& b:history){
            if(prior.size()>1)prior+=',';
            prior+="{\"hostBoot\":"+std::to_string(b.room.host)+",\"guestBoot\":"+std::to_string(b.room.guest)+
                   ",\"run\":"+std::to_string(b.room.run)+",\"encounter\":"+std::to_string(b.room.encounter)+
                   ",\"spawner\":"+std::to_string(b.spawner)+",\"occurrence\":"+std::to_string(b.occurrence)+
                   ",\"hostId\":"+std::to_string(b.host)+",\"guestId\":"+std::to_string(b.guest)+
                   ",\"archetype\":"+std::to_string(b.archetype)+"}";
        }
        const auto& w=r.counts;
        return std::string("{\"current\":")+(current?"true":"false")+",\"host\":"+(r.host?"true":"false")+
            ",\"hostBoot\":"+std::to_string(r.scope.host)+",\"guestBoot\":"+std::to_string(r.scope.guest)+
            ",\"run\":"+std::to_string(r.scope.run)+",\"encounter\":"+std::to_string(r.scope.encounter)+
            ",\"published\":"+std::to_string(w.published)+",\"received\":"+std::to_string(w.received)+
            ",\"conflicts\":"+std::to_string(w.conflicts)+",\"typeSubstitutions\":"+std::to_string(w.substituted)+
            ",\"pointsPassedToConstructor\":"+std::to_string(w.placed)+",\"early\":"+std::to_string(w.early)+
            ",\"guestSpawnClaimsReceived\":"+std::to_string(w.claimsReceived)+",\"guestSpawnClaimsApplied\":"+std::to_string(w.claimsApplied)+
            ",\"earlyPaired\":"+std::to_string(w.pairedEarly)+",\"backfilled\":"+std::to_string(w.backfills)+
            ",\"adopted\":"+std::to_string(w.adopted)+",\"retired\":"+std::to_string(w.retired)+
            ",\"terminalSkipped\":"+std::to_string(w.suppressed)+",\"guestClaimContactsTotal\":"+std::to_string(r.contacts)+
            ",\"history\":"+prior+"],\"historyDropped\":"+std::to_string(dropped)+",\"guestClaimContacts\":"+FormatContacts(r)+",\"records\":"+FormatRows(r)+"}";
    }
};
} 
