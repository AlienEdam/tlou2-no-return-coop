// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "terminal_guest_shot.hpp"
#include <algorithm>
#include <atomic>
#include <span>
#include <iomanip>
#include <memory>
#include <mutex>
#include <sstream>
#include <vector>

namespace standalone::hits {
// Process-lifetime records. Each slot and its cached decision share an index.
// Only send completions run outside the channel mutex. Indices are never reused,
// even if a callback clears the connection before returning.
class ReceiptTrace {
public:
    static constexpr unsigned Capacity=4096,GateCapacity=2048;
    struct Identity {
        Scope scope{};
        Target target{};
        Time serial{};
        void Write(std::ostream& out)const{
            out<<"\"hostBoot\":"<<scope.hostBoot<<",\"guestBoot\":"<<scope.guestBoot
               <<",\"run\":"<<scope.run<<",\"encounter\":"<<scope.encounter
               <<",\"spawner\":"<<target.spawner<<",\"occurrence\":"<<target.occurrence
               <<",\"hostId\":"<<target.hostId<<",\"guestId\":"<<target.guestId<<",\"serial\":"<<serial;
        }
    };
    // Even a six-second terminal receipt cannot start another check until
    // ObserveMs after the prior completion. Reserve the entire window up front.
    static constexpr unsigned MaxRetries=(2*LifeMs+ObserveMs-1)/ObserveMs;
    struct History {
        Time at[MaxRetries];
        const char* reason[MaxRetries];
        ReceiptStage stage[MaxRetries];
        void Write(std::ostream& out,unsigned retries)const{
            constexpr const char* names[]{"before issue","issue","readback","confirmation"};
            out<<",\"retryHistory\":[";
            for(unsigned i=0;i<retries&&i<MaxRetries;++i){
                if(i)out<<',';
                out<<"{\"at\":"<<at[i]<<",\"stage\":\""<<names[static_cast<unsigned>(stage[i])]
                   <<"\",\"reason\":"<<std::quoted(reason[i])<<'}';
            }
            out<<']';
            if(retries>MaxRetries)out<<",\"retryLost\":"<<retries-MaxRetries;
        }
    };
    struct Summary {
        Identity id{};
        Time epoch{},start{},firstSend{},lastSend{},lastReceive{},decision{},closed{},firstRetry{},lastRetry{};
        Time issuedCheck{};
        ReceiverService service{};
        const char *outcome{"pending"},*end{"pending"},*firstWait{},*lastWait{},*reason{},*discardedResult{};
        unsigned sends{},duplicates{},repliesFromCache{},retries{},blocked{},batchFull{},unready{},generation{};
        Cause cause{};
        unsigned replyKind{};
        bool host{},projectile{},issued{},readback{},terminal{},busy{};
        float before{},after{};
    };
    struct Row : Summary {
        History history{};
        void Describe(const Event& e){
            cause=e.cause;projectile=e.bullet.contact.item!=0;terminal=e.health.Valid()&&e.health.after==0;
        }
        void Observe(const Progress& p){
            if(!issued&&p.issued)issuedCheck=p.service.lastCheck;
            busy=false;service=p.service;issued=p.issued;generation=p.victim.generation;
            if(issued)before=p.before;
            if(p.bullet.readHealth){readback=true;after=p.bullet.after;}
            else if(p.melee.readHealth){readback=true;after=p.melee.after;}
            else if(p.wound.observed){readback=true;after=p.wound.after;}
        }
        struct Wait {ReceiptStage stage;const char* reason;};
        // One rule for every retry. Use this attempt's failed check first.
        // An issued shot awaiting a death verdict cannot also be waiting for
        // attribution. Confirmed deaths already returned Applied or Refused.
        static Wait RetryWait(const Event& e,const Progress& p){
            using S=ReceiptStage;
            const auto& read=p.receipt;
            const auto& shot=p.bullet;
            const auto fault=p.receiptGate;
            if(!p.issued){
                if(read.precondition!=ShotPrecondition::None)
                    return {S::Issue,ShotPreconditionNames[static_cast<unsigned>(read.precondition)]};
                if(read.attempted)return {S::Issue,fault?fault:"issue unavailable"};
                if(shot.confirmationOnly)return {S::Confirmation,fault?fault:"awaiting the numbered guest death"};
                if(shot.damageWindowClosed)return {S::Confirmation,fault?fault:"native damage window elapsed"};
                return {S::BeforeIssue,fault?fault:"before issue"};
            }
            if(fault||read.state==Health::Wait)return {S::Readback,fault?fault:"awaiting readback"};
            // The ordinary weapon path retains the first order even when the
            // binding disappears. Only the resolver may award its kill.
            if(read.state==Health::Killed||shot.sawMirroredDeath||read.rosterMatched||
               (shot.terminalDispatched&&read.state==Health::Alive&&read.hp==0))
                return {S::Confirmation,"awaiting death confirmation"};
            if(HasMeasuredImpact(e)&&read.state==Health::Alive&&!shot.terminalDispatched){
                const auto expected=(std::max)(0.f,p.before-DebitAmount(e));
                if(!std::isfinite(read.hp)||std::fabs(read.hp-expected)>=.001f)return {S::Readback,"awaiting measured health"};
                if(!read.attributed)return {S::Readback,"awaiting attribution"};
            }
            return {S::Readback,"awaiting readback"};
        }
        void Discard(const Event& e,const Progress& p,Result result){
            // The callback ran, but its return cannot commit a decision or schedule a retry.
            Observe(p);
            if(result==Result::Retry)reason=RetryWait(e,p).reason;
            if(result==Result::Refused)reason=p.firstRefusal?p.firstRefusal:p.receiptGate;
            outcome="discarded";
            discardedResult=result==Result::Retry?"retry":result==Result::Applied?"applied":"refused";
        }
        void ResultAt(const Event& e,const Progress& p,Result result,Time now){
            Observe(p);
            if(result==Result::Retry){
                const auto [stage,gate]=RetryWait(e,p);
                if(retries<MaxRetries){
                    history.at[retries]=now;
                    history.reason[retries]=gate;
                    history.stage[retries]=stage;
                }
                if(!retries++){firstRetry=now;firstWait=gate;}
                lastRetry=now;lastWait=gate;
            }else{
                decision=now;outcome=result==Result::Applied?"applied":"refused";
                if(result==Result::Refused)reason=p.firstRefusal?p.firstRefusal:p.receiptGate;
            }
        }
    };
    struct Gate {
        Identity id{};
        Time epoch{},tick{};
        const char* reason{};
        unsigned kind{};
        bool decoded{},host{};
    };
private:
    struct Sends {std::atomic<unsigned> ok{},failed{},unknown{};};
    std::unique_ptr<Sends[]> sends_=std::make_unique<Sends[]>(Capacity);
    std::vector<Row> rows_;
    std::vector<Gate> gates_;
    unsigned lost_{},gateLost_{};
public:
    bool enabled{true};
    ReceiptTrace(){rows_.reserve(Capacity);gates_.reserve(GateCapacity);}
    unsigned Begin(const Event& e,Time epoch,Time start,bool host){
        if(!enabled)return 0;
        if(rows_.size()==Capacity){++lost_;return 0;}
        auto& r=rows_.emplace_back();r.id={e.scope,e.target,e.serial};r.epoch=epoch;r.start=start;r.host=host;
        r.Describe(e);if(host)r.lastReceive=start;
        return static_cast<unsigned>(rows_.size());
    }
    Row* Get(unsigned index){return index?&rows_[index-1]:nullptr;}
    void Sent(unsigned index,std::optional<bool> ok){
        if(!index)return;
        auto& s=sends_[index-1];
        (ok?(*ok?s.ok:s.failed):s.unknown).fetch_add(1,std::memory_order_relaxed);
    }
    // A pre-decode rejection has only a claimed identity. Never let a wire
    // header supply a ledger key or affect acceptance, even on malformed input.
    void Reject(Time epoch,Time now,bool host,const char* why,const Event* verified,Kind kind,
                std::span<const std::uint8_t> inner){
        if(!enabled)return;
        if(gates_.size()==GateCapacity){++gateLost_;return;}
        auto& g=gates_.emplace_back();g.epoch=epoch;g.tick=now;g.host=host;g.reason=why;
        if(verified){
            g.id={verified->scope,verified->target,verified->serial};g.decoded=true;g.kind=static_cast<unsigned>(kind);
        }else if(inner.size()>=84+32){
            const auto read=[&]<class T>(unsigned off,T& dst){std::memcpy(&dst,inner.data()+off,sizeof(T));};
            auto& s=g.id.scope;auto& t=g.id.target;
            g.kind=inner[4];read(8,s.hostBoot);read(16,s.guestBoot);read(24,s.run);read(28,s.encounter);
            read(32,g.id.serial);read(40,t.spawner);read(48,t.occurrence);read(60,t.guestId);read(68,t.hostId);
        }
    }
    std::string Json(std::mutex& lock)const{
        // Snapshot a bounded prefix in small chunks. No serialization or
        // allocation under the game thread's lock.
        std::size_t count{},gates{};unsigned lost{},gateLost{};bool on{};
        {std::lock_guard guard(lock);count=rows_.size();gates=gates_.size();lost=lost_;gateLost=gateLost_;on=enabled;}
        std::ostringstream out;
        out<<"{\"schema\":1,\"enabled\":"<<on<<",\"lost\":"<<lost<<",\"gateLost\":"<<gateLost<<",\"rows\":[";
        const auto copy=[&](std::size_t size,auto read,auto write){
            using T=decltype(read(std::size_t{}));
            std::array<T,32> page{};
            for(std::size_t i=0;i<size;i+=page.size()){
                const auto n=(std::min)(page.size(),size-i);
                {
                    std::lock_guard guard(lock);
                    for(std::size_t j=0;j<n;++j)page[j]=read(i+j);
                }
                for(std::size_t j=0;j<n;++j){
                    if(i+j)out<<',';
                    out<<'{';page[j].id.Write(out);write(page[j]);out<<'}';
                }
            }
        };
        // Rows never move after reserve. A committed history prefix is
        // immutable, so only its length and address need the channel lock.
        struct Snapshot : Summary {const History* history;unsigned ok,failed,unknown;};
        copy(count,[&](std::size_t i){
            // Completions may arrive, but no later attempt can start during this copy.
            const auto& sent=sends_[i];
            return Snapshot{rows_[i],&rows_[i].history,sent.ok.load(),sent.failed.load(),sent.unknown.load()};
        },[&](const Snapshot& r){
            out<<",\"epoch\":"<<r.epoch<<",\"host\":"<<r.host<<",\"cause\":"<<static_cast<unsigned>(r.cause)
               <<",\"projectile\":"<<r.projectile<<",\"terminal\":"<<r.terminal<<",\"start\":"<<r.start
               <<",\"firstSend\":"<<r.firstSend<<",\"lastSend\":"<<r.lastSend<<",\"attempts\":"<<r.sends
               <<",\"sendOk\":"<<r.ok<<",\"sendFailed\":"<<r.failed<<",\"sendUnknown\":"<<r.unknown
               <<",\"batchFull\":"<<r.batchFull<<",\"unready\":"<<r.unready<<",\"blocked\":"<<r.blocked
               <<",\"lastReceive\":"<<r.lastReceive<<",\"duplicates\":"<<r.duplicates<<",\"cached\":"<<r.repliesFromCache<<",\"replyKind\":"<<r.replyKind
               <<",\"senderAgeMs\":"<<r.service.senderAge<<",\"waitedForSerial\":"<<r.service.waitedForSerial
               <<",\"checks\":"<<r.service.checks<<",\"firstCheck\":"<<r.service.firstCheck<<",\"lastCheck\":"<<r.service.lastCheck
               <<",\"retries\":"<<r.retries<<",\"firstRetry\":"<<r.firstRetry<<",\"lastRetry\":"<<r.lastRetry
               <<",\"firstWait\":"<<std::quoted(r.firstWait?r.firstWait:"")<<",\"lastWait\":"<<std::quoted(r.lastWait?r.lastWait:"")
               <<",\"generation\":"<<r.generation<<",\"issued\":"<<r.issued<<",\"busy\":"<<r.busy
               <<",\"beforeHp\":"<<(r.issued&&std::isfinite(r.before)?std::to_string(r.before):"null")
               <<",\"afterHp\":"<<(r.readback&&std::isfinite(r.after)?std::to_string(r.after):"null")
               <<",\"decision\":"<<r.decision<<",\"outcome\":"<<std::quoted(r.outcome)<<",\"reason\":"<<std::quoted(r.reason?r.reason:"")
               <<",\"closed\":"<<r.closed<<",\"end\":"<<std::quoted(r.end);
            if(r.issued)out<<",\"issuedCheck\":"<<r.issuedCheck;
            if(r.retries)r.history->Write(out,r.retries);
            if(r.discardedResult)out<<",\"discardedResult\":"<<std::quoted(r.discardedResult);
        });
        out<<"],\"gates\":[";
        copy(gates,[&](std::size_t i){return gates_[i];},[&](const Gate& g){
            out<<",\"epoch\":"<<g.epoch<<",\"tick\":"<<g.tick<<",\"host\":"<<g.host<<",\"decoded\":"<<g.decoded
               <<",\"kind\":"<<g.kind<<",\"reason\":"<<std::quoted(g.reason);
        });
        return out.str()+"]}";
    }
};
}
