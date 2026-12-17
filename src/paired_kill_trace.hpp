// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <ostream>
#include <vector>

namespace standalone::paired_kill {
using U=std::uint64_t;
enum class Kind : unsigned {
    Start, Sample, Signed, Release, Exit, Lost, Successor, Cast, Struggle,
    Kill, KillQuiet, Die, DieQuiet, Fact, Zero, Readback, Mode, Draw, ModeRead, VisualEnd, SavedMode, Tail, Gap, Separate, Count
};
inline constexpr std::array names{"start","sample","signed","signed-end","attacker-exit","lost","successor",
    "cast-observation","struggle-result","kill-player","kill-player-no-anim","die","die-no-anim",
    "melee-killed","primary-zero-request","primary-readback","vulnerability-request","draw",
    "stored-mode-readback","visual-end","saved-vulnerability-fact","attacker-tail","gap","after-gap"};
static_assert(names.size()==static_cast<unsigned>(Kind::Count));
struct Room {
    U scope{},hostBoot{},guestBoot{},run{},encounter{};
    bool host{};
    bool operator==(const Room&)const=default;
};
struct Role {
    U id{},body{},generation{},pool{},controller{},allocation{},clip{};
    float phase{-1},seconds{};
    int hp{-1},mode{-1};
    U instance{},owner{},track{},sampler{},slot{};
    bool SameController(const Role& b)const{
        return owner&&owner==b.owner&&lineage==b.lineage&&step==b.step&&context==b.context&&
            instance==b.instance&&allocation==b.allocation&&controller==b.controller;
    }
    bool SameIdentity(const Role& b)const{
        return SameBody(b)&&slot==b.slot&&pool&&pool==b.pool&&SameController(b);
    }
    U partner{},lineage{UINT64_MAX};
    unsigned step{},context{};
    float fraction{-1};
    bool SameBody(const Role& b)const{
        return id&&body&&generation&&id==b.id&&body==b.body&&generation==b.generation;
    }
    float Remaining()const{
        return phase>=0&&phase<=1&&std::isfinite(seconds)&&seconds>0?(1-phase)*seconds*1000:-1;
    }
};
struct Pair {
    Room room{};
    U action{},stage{},wire{},move{},enemyMove{},spawner{},occurrence{},hostId{},guestId{},sampleUs{},sampleFrame{};
    Role attacker{},victim{};
    U interval{},visual{};
    bool copy{},registered{},playing{};
    bool Mutual()const{
        const auto& a=attacker;const auto& v=victim;
        if(!a.id||!v.id||a.id==v.id||!a.instance||!v.instance||!a.allocation||!v.allocation||
           a.partner!=v.id||v.partner!=a.id)return false;
        if(a.instance==v.instance)return a.allocation==v.allocation&&a.controller==v.controller;
        return a.lineage!=UINT64_MAX&&a.lineage==v.lineage&&a.step==v.step&&a.context==v.context;
    }
    bool Same(const Pair& p)const{
        return room==p.room&&copy==p.copy&&attacker.SameIdentity(p.attacker)&&victim.SameIdentity(p.victim)&&
            move==p.move&&action==p.action&&stage==p.stage&&spawner==p.spawner&&occurrence==p.occurrence&&
            hostId==p.hostId&&guestId==p.guestId&&visual==p.visual&&
            attacker.clip==p.attacker.clip&&victim.clip==p.victim.clip;
    }
};
enum class PlaybackCheck { None, Checked, Missing, Changed, Rewound, IdentityLost };
inline constexpr std::array checks{"unchecked","checked","clock-unavailable","track-changed","phase-rewound","identity-lost"};
struct Row {
    Kind kind{};
    U serial{},pairSeq{},us{},frame{},caller{},returnAddress{},subject{},value{},extra{},request{},segment{};
    Pair pair{};
    std::array<float,3> xyz{};
    std::array<float,2> requestPhase{-1,-1};
    float hpFraction{-1};
    PlaybackCheck check{};
    U previousInterval{};
    void Attribute(const Pair& verified){
        if(check!=PlaybackCheck::Changed&&check!=PlaybackCheck::Rewound){
            pair=verified;return;
        }
        // A verified cast can survive a playback change. Keep only actor
        // identities and a reference to the interval contradicted by this read.
        previousInterval=verified.interval;
        pair.room=verified.room;pair.copy=verified.copy;
        const auto actor=[](const Role& r){
            Role out{};out.id=r.id;out.slot=r.slot;out.body=r.body;
            out.generation=r.generation;out.pool=r.pool;out.owner=r.owner;
            return out;
        };
        pair.attacker=actor(verified.attacker);pair.victim=actor(verified.victim);
    }
};
inline std::atomic<unsigned> installed{};
inline std::atomic<U> segment{};
inline void WriteRole(std::ostream& out,const Role& p){
    out<<"{\"id\":"<<p.id<<",\"body\":"<<p.body<<",\"generation\":"<<p.generation<<",\"pool\":"<<p.pool
       <<",\"controller\":"<<p.controller<<",\"owner\":"<<p.owner<<",\"slot\":"<<p.slot
       <<",\"track\":"<<p.track<<",\"sampler\":"<<p.sampler<<",\"instance\":"<<p.instance<<",\"allocation\":"<<p.allocation<<",\"clip\":"<<p.clip
       <<",\"phase\":"<<(p.phase>=0&&p.phase<=1?p.phase:-1)<<",\"seconds\":"<<(std::isfinite(p.seconds)?p.seconds:0)
       <<",\"remainingMs\":"<<p.Remaining()<<",\"hp\":"<<p.hp<<",\"fraction\":"<<p.fraction
       <<",\"partner\":"<<p.partner<<",\"lineage\":"<<p.lineage<<",\"step\":"<<p.step
       <<",\"context\":"<<p.context<<",\"storedMode\":"<<p.mode<<'}';
}
struct Batch {
    std::vector<Row> rows;
    U busy{},full{};
    bool Empty()const{return rows.empty()&&!busy&&!full;}
    void Clear(){rows.clear();busy=full=0;}
    void Write(std::ostream& out)const{
        out<<",\"pairedKills\":{\"version\":3,\"hooks\":"<<installed.load()<<",\"busy\":"<<busy<<",\"full\":"<<full<<",\"rows\":[";
        // A near-end float must never round up to a recorded phase of one.
        const auto precision=out.precision(9);
        bool comma=false;
        for(const auto& r:rows){
            if(comma)out<<',';
            comma=true;
            const auto& p=r.pair;const auto& m=p.room;
            out<<"{\"seq\":"<<r.serial<<",\"pairSeq\":"<<r.pairSeq<<",\"event\":\""<<names[static_cast<unsigned>(r.kind)]<<"\",\"us\":"<<r.us
               <<",\"frame\":"<<r.frame<<",\"segment\":"<<r.segment<<",\"callerRva\":"<<r.caller<<",\"returnAddress\":"<<r.returnAddress<<",\"subject\":"<<r.subject
               <<",\"value\":"<<r.value<<",\"extra\":"<<r.extra<<",\"request\":"<<r.request
               <<",\"hpFraction\":"<<r.hpFraction<<",\"requestPhase\":["<<r.requestPhase[0]<<','<<r.requestPhase[1]<<']'
               <<",\"playbackCheck\":\""<<checks[static_cast<unsigned>(r.check)]<<"\",\"previousInterval\":"<<r.previousInterval
               <<",\"root\":["<<r.xyz[0]<<','<<r.xyz[1]<<','<<r.xyz[2]<<"]"
               <<",\"scope\":"<<m.scope<<",\"hostBoot\":"<<m.hostBoot<<",\"guestBoot\":"<<m.guestBoot
               <<",\"run\":"<<m.run<<",\"encounter\":"<<m.encounter<<",\"host\":"<<m.host
               <<",\"action\":"<<p.action<<",\"stage\":"<<p.stage<<",\"wire\":"<<p.wire
               <<",\"move\":"<<p.move<<",\"enemyMove\":"<<p.enemyMove<<",\"spawner\":"<<p.spawner
               <<",\"occurrence\":"<<p.occurrence<<",\"hostId\":"<<p.hostId<<",\"guestId\":"<<p.guestId
               <<",\"sampleUs\":"<<p.sampleUs<<",\"interval\":"<<p.interval<<",\"visual\":"<<p.visual<<",\"sampleFrame\":"<<p.sampleFrame
               <<",\"registered\":"<<p.registered<<",\"playing\":"<<p.playing
               <<",\"victimSeat\":\""<<((!p.victim.id&&!p.action)?"unknown":m.host!=p.copy?"host":"guest")
               <<"\",\"victimCopy\":"<<p.copy<<",\"attackerSeat\":\"npc\",\"attackerCopy\":"<<!m.host
               <<",\"attacker\":";
            WriteRole(out,p.attacker);out<<",\"victim\":";WriteRole(out,p.victim);out<<'}';
        }
        out.precision(precision);
        out<<"]}";
    }
};
enum class Match { None, Physical, Actor, Pool, Entity, Attacker, Body };
using Verify=bool(*)(const Pair&);
inline Verify verify{};
using Playback=PlaybackCheck(*)(const Pair&,std::array<float,2>&);
inline Playback playback{};
inline bool (*readZero)(U,Role&,unsigned&,int&){};
inline bool Matches(const Pair& p,Match match,U subject){
    if(!p.victim.id)return false;
    switch(match){
    case Match::Physical:return !p.copy;
    case Match::Actor:return subject&&p.victim.body==subject;
    case Match::Pool:return subject&&p.victim.pool==subject;
    case Match::Entity:return subject&&p.victim.id==subject;
    case Match::Attacker:return subject&&p.attacker.id==subject;
    case Match::Body:return subject&&(p.attacker.body==subject||p.victim.body==subject);
    default:return false;
    }
}
// Producers never wait for one another or the file writer. A failed sink retains its
// drained Batch independently of this ring. Only the background consumer allocates.
template<std::size_t N> class Ring {
    std::array<Row,N> slots_{};
    std::array<Pair,2> last_{};
    std::array<std::atomic<U>,2> live_{};
    // One interval per seat. Count attempted publications independently of
    // the successful journal serial used by setter/readback references.
    std::array<std::atomic<U>,2> attempts_{};
    std::array<U,2> intervals_{};
    U unassigned_{};
    U Reserve(const Pair& p){
        if(!p.interval)return ++unassigned_;
        if(intervals_[p.copy]!=p.interval){
            intervals_[p.copy]=p.interval;
            attempts_[p.copy]=0;
        }
        return ++attempts_[p.copy];
    }
    void Miss(const Row& row,Match match){
        if(row.pair.interval)++attempts_[row.pair.copy];
        else if(match==Match::Physical)++attempts_[0];
        else if(match!=Match::None){
            // With the gate busy there is no safe identity lookup. Refuse a
            // comparison on either potentially affected seat, without waiting.
            for(unsigned i=0;i<2;++i)if(live_[i].load())++attempts_[i];
        }
        ++busy_;
    }
    std::atomic_flag gate_=ATOMIC_FLAG_INIT;
    std::atomic<U> head_{},tail_{},busy_{},full_{};
public:
    bool Pending()const{return head_.load()!=tail_.load()||busy_.load()||full_.load();}
    U Put(Row row,Match match=Match::None,Verify valid=nullptr,const Role* expected=nullptr,Playback inspect=nullptr) noexcept {
        // Invalidate even if a competing producer owns the ring on this transition.
        const bool begin=row.kind==Kind::Start||row.kind==Kind::Sample;
        const bool close=row.kind==Kind::Exit||row.kind==Kind::Lost||row.kind==Kind::VisualEnd||
                         row.kind==Kind::Gap||row.kind==Kind::Tail;
        if(begin||close)live_[row.pair.copy].store(begin?row.pair.interval:0);
        if(gate_.test_and_set(std::memory_order_acquire)){Miss(row,match);return 0;}
        const auto done=[&]{gate_.clear(std::memory_order_release);};
        if(match!=Match::None){
            const Pair* hit=nullptr;
            for(const auto& p:last_){
                if(!p.interval||live_[p.copy].load()!=p.interval||p.room.scope!=row.pair.room.scope||!Matches(p,match,row.subject)||
                   row.us<p.sampleUs||row.us-p.sampleUs>250000)continue;
                if(hit){hit=nullptr;break;}
                hit=&p;
            }
            // Reserve before the passive verification callback. A concurrent
            // dropped poll must be visible even if it races this request.
            if(hit)row.pairSeq=Reserve(*hit);
            if(hit&&((valid&&!valid(*hit))||(expected&&!expected->SameIdentity(hit->victim))))hit=nullptr;
            if(hit&&inspect){
                row.check=inspect(*hit,row.requestPhase);
                if(row.check==PlaybackCheck::IdentityLost)hit=nullptr;
            }
            if(hit&&row.kind==Kind::Draw){
                const auto& role=hit->attacker.body==row.subject?hit->attacker:hit->victim;
                if(role.generation!=row.value||role.id!=row.extra)hit=nullptr;
            }
            if(hit&&live_[hit->copy].load()==hit->interval)row.Attribute(*hit);
            // Keep raw requests before registration, but only sample watched draws.
            else if(row.kind==Kind::Draw){done();return 0;}
            else{
                row.pairSeq=0;
                if(inspect){row.check=PlaybackCheck::IdentityLost;row.requestPhase={-1,-1};}
            }
        }
        if(!row.pairSeq)row.pairSeq=Reserve(row.pair);
        auto& previous=last_[row.pair.copy];
        if(begin)previous=row.pair;
        if(close&&previous.interval==row.pair.interval)previous={};
        const auto index=head_.load(std::memory_order_relaxed);
        if(index-tail_.load(std::memory_order_acquire)>=N){++full_;done();return 0;}
        row.serial=index+1;slots_[index%N]=row;
        head_.store(index+1,std::memory_order_release);done();return index+1;
    }
    void Take(Batch& out){
        if(!out.Empty())return;
        const auto end=head_.load(std::memory_order_acquire),begin=tail_.load(std::memory_order_relaxed);
        out.rows.reserve(static_cast<std::size_t>(end-begin));
        for(auto i=begin;i<end;++i)out.rows.push_back(slots_[i%N]);
        tail_.store(end,std::memory_order_release);
        out.busy=busy_.exchange(0);out.full=full_.exchange(0);
    }
};
// A mode request alone is never evidence that the stock write succeeded.
struct ModeHistory {
    U pool{};
    int first{-1},last{-1};
    bool Observe(U component,int mode){
        if(!component||mode<0){*this={};return false;}
        if(component!=pool){pool=component;first=last=mode;return false;}
        if(mode==last)return false;
        last=mode;return true;
    }
    bool Back()const{return first>=0&&first!=4&&last==first;}
};
inline bool Restart(const Role& a,const Role& b){
    return a.track!=b.track||a.sampler!=b.sampler||(a.phase>=0&&b.phase>=0&&b.phase<a.phase);
}
inline bool HandedBack(const Pair& p,U scope,U action,U stage,U began){
    return p.playing&&p.copy&&began&&p.visual==began&&p.room.scope==scope&&p.action==action&&p.stage==stage;
}
inline bool FreshOwner(U sequence,U published,bool sameBody){
    return sequence&&sequence==published&&sameBody;
}
enum class Observer { Unsupported, Conflict, CreationFailed, Created };
template<class Preflight,class Audit,class Create>
Observer ObserveEntry(Preflight preflight,Audit audit,Create create){
    if(!preflight())return Observer::Unsupported;
    if(!audit())return Observer::Conflict;
    return create()?Observer::Created:Observer::CreationFailed;
}
template<class Snapshot> auto Stable(Snapshot read){
    auto first=read();
    if(!first||read()!=first)return decltype(first){};
    return first;
}
inline unsigned Outcome(unsigned phase){return phase==4||phase==5?phase:0;}
inline Ring<2048> journal;
using Clock=Row(*)(Kind);
inline Clock stamp{};
inline U image{};
inline U Caller(const void* address){
    const auto a=reinterpret_cast<std::uintptr_t>(address);
    return a>=image&&a-image<0x10000000?a-image:0;
}
inline void (*cameraObserver)(const Row&,Match,U){};
inline U Request(Kind kind,Match match,U subject,U value,U extra,const void* caller,U request=0,const Role* expected=nullptr){
    if(!stamp)return 0;
    auto row=stamp(kind);row.subject=subject;row.value=value;row.extra=extra;row.caller=Caller(caller);
    row.returnAddress=reinterpret_cast<std::uintptr_t>(caller);row.request=request;
    if(expected&&match==Match::Pool)row.hpFraction=expected->fraction;
    const auto serial=journal.Put(row,match,verify,expected,playback);
    if(cameraObserver)cameraObserver(row,match,serial);
    return serial;
}
}
