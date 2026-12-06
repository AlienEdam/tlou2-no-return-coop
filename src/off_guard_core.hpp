#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>

namespace standalone::r20_off_guard {
using Id=std::uint64_t;
inline constexpr std::uintptr_t OffGuardRva=0x4d27c0,InfectedTable=0x2b9e658,OffGuardSlot=0x1740;
inline constexpr Id OffGuardFnv40=0x9aba3586a46c8a06ULL;
inline constexpr Id LocalLifeMs=420;
inline constexpr unsigned Slots=128;
enum StateFlag:unsigned { Signed=1, Exposed=2, Occupied=4, Readable=8, Practice=16,
    NativeFinisher=32, RegisteredPair=64, StockReaction=128, IncomingMove=256, OrdinaryContact=512,
    VisualOwner=1024, OrdinaryVisual=2048, CompatibleOrdinary=4096 };
enum Outcome:unsigned { StockFalse, StockUnknown, StockUnaware, StockBusy, Veto };
struct Identity {
    std::uintptr_t body{},handle{};
    Id id{};unsigned generation{};
    explicit operator bool()const{return body&&handle&&id&&generation;}
    bool operator==(const Identity&)const=default;
};
struct Candidate {
    Identity npc{},player{},partner{};
    Id scope{},sampled{},expires{},move{},proofRevision{};
    std::uintptr_t healthComponent{};
    unsigned flags{};
    float health{},maximum{};
    Id spawner{},hostEnemy{};
    unsigned ordinal{};
};
inline Outcome Choose(const Candidate& c,bool original,Id now){
    if(!original)return StockFalse;
    if(!(c.flags&Signed)||!c.sampled||now<c.sampled||now-c.sampled>LocalLifeMs||now>=c.expires)return StockUnknown;
    if(!(c.flags&Exposed))return StockUnaware;
    if(!(c.flags&Readable))return StockUnknown;
    if(c.flags&Occupied)return StockBusy;
    return Veto;
}
// A single script-frame writer publishes atomic scalar fields. Readers never
// wait for an update. A changed revision passes the game’s original answer.
struct Row {
    std::atomic<Id> sequence{},body{},handle{},id{},player{},playerHandle{},playerId{},generations{},
                    partner{},partnerHandle{},partnerId{},scope{},sampled{},expires{},move{},proofRevision{},healthComponent{},
                    spawner{},hostEnemy{};
    std::atomic<unsigned> partnerGeneration{},ordinal{};
    std::atomic<unsigned> flags{};
    std::atomic<float> health{},maximum{};
    void Write(const Candidate& c){
        ++sequence;
        body=c.npc.body;handle=c.npc.handle;id=c.npc.id;
        player=c.player.body;playerHandle=c.player.handle;playerId=c.player.id;
        partner=c.partner.body;partnerHandle=c.partner.handle;partnerId=c.partner.id;partnerGeneration=c.partner.generation;
        generations=Id(c.npc.generation)|(Id(c.player.generation)<<32);
        scope=c.scope;sampled=c.sampled;expires=c.expires;move=c.move;
        proofRevision=c.proofRevision;healthComponent=c.healthComponent;flags=c.flags;health=c.health;maximum=c.maximum;
        spawner=c.spawner;hostEnemy=c.hostEnemy;ordinal=c.ordinal;
        ++sequence;
    }
    bool Read(std::uintptr_t actor,std::uintptr_t local,Id version,Candidate& out,Id& revision)const{
        revision=sequence.load();if((revision&1)||body.load()!=actor||player.load()!=local||scope.load()!=version)return false;
        const auto gens=generations.load();
        out={{actor,handle.load(),id.load(),static_cast<unsigned>(gens)},
             {local,playerHandle.load(),playerId.load(),static_cast<unsigned>(gens>>32)},
             {partner.load(),partnerHandle.load(),partnerId.load(),partnerGeneration.load()},
             version,sampled.load(),expires.load(),move.load(),proofRevision.load(),healthComponent.load(),flags.load(),health.load(),maximum.load(),
             spawner.load(),hostEnemy.load(),ordinal.load()};
        return revision==sequence.load();
    }
};
static_assert(std::atomic<Id>::is_always_lock_free&&std::atomic<float>::is_always_lock_free);
struct Decision {Outcome outcome{StockUnknown};unsigned slot{};bool matched{};};
class Candidates {
    std::array<Row,Slots> rows_{};
    std::array<std::atomic<unsigned>,256> hints_{};
    std::array<std::atomic<unsigned>,256> counts_{};
    std::atomic<Id> scope_{};
    static unsigned Hint(std::uintptr_t body){return static_cast<unsigned>((body>>7)^(body>>16))&255;}
public:
    void Begin(Id scope){
        if(scope_.load()==scope)return;
        scope_=0;
        for(unsigned i=0;i<rows_.size();++i)Forget(i);
        scope_=scope;
    }
    Id Scope()const{return scope_.load(std::memory_order_relaxed);}
    void Forget(unsigned i){
        if(i>=rows_.size())return;
        const auto old=rows_[i].body.load(std::memory_order_relaxed);
        if(old){rows_[i].Write({});counts_[Hint(old)].fetch_sub(1,std::memory_order_relaxed);}
    }
    void Publish(unsigned i,const Candidate& c){
        if(i>=rows_.size())return;
        if(!c.scope||c.scope!=Scope()||!c.npc||!c.player||!c.partner||c.npc.body==c.player.body||c.npc.body==c.partner.body||
           c.player.body==c.partner.body||c.npc.id==c.player.id||c.npc.id==c.partner.id||c.player.id==c.partner.id){Forget(i);return;}
        const auto old=rows_[i].body.load(std::memory_order_relaxed);const auto hint=Hint(c.npc.body);
        if(!old||Hint(old)!=hint){
            if(old)counts_[Hint(old)].fetch_sub(1,std::memory_order_relaxed);
            counts_[hint].fetch_add(1,std::memory_order_relaxed);
        }
        rows_[i].Write(c);hints_[hint]=i;
    }
    template<class Current,class Observe> Decision Evaluate(std::uintptr_t npc,std::uintptr_t local,Id scope,Id now,
                                                           bool original,Current current,Observe observe) const{
        if(!npc||!local||npc==local||!scope||scope!=Scope())return {};
        const auto hint=Hint(npc);
        if(!counts_[hint].load(std::memory_order_relaxed))return {};
        auto i=hints_[hint].load(std::memory_order_relaxed);
        if(rows_[i].body.load(std::memory_order_relaxed)!=npc){
            for(i=0;i<rows_.size()&&rows_[i].body.load(std::memory_order_relaxed)!=npc;++i){}
            if(i==rows_.size())return {};
        }
        Candidate c{};Id revision{};
        if(!rows_[i].Read(npc,local,scope,c,revision)||!current(i,c)||
           rows_[i].sequence.load()!=revision||Scope()!=scope)return {};
        const auto outcome=Choose(c,original,now);
        observe(i,c,outcome,now);
        return {outcome,i,true};
    }
};
}
