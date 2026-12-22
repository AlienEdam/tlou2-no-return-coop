// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "hit_types.hpp"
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
    struct Row {
        Identity id{};
        Time epoch{},start{},firstSend{},lastSend{},lastReceive{},decision{},closed{},firstRetry{},lastRetry{};
        ReceiverService service{};
        const char *outcome{"pending"},*end{"pending"},*firstWait{},*lastWait{},*reason{};
        unsigned sends{},duplicates{},repliesFromCache{},retries{},blocked{},batchFull{},unready{},generation{};
        Cause cause{};
        unsigned replyKind{};
        bool host{},projectile{},issued{},readback{},terminal{},busy{};
        float before{},after{};
        void Describe(const Event& e){
            cause=e.cause;projectile=e.bullet.contact.item!=0;terminal=e.health.Valid()&&e.health.after==0;
        }
        void ResultAt(const Progress& p,Result result,Time now){
            service=p.service;issued=p.issued;generation=p.victim.generation;
            if(issued)before=p.before;
            if(p.bullet.readHealth){readback=true;after=p.bullet.after;}
            else if(p.melee.readHealth){readback=true;after=p.melee.after;}
            else if(p.wound.observed){readback=true;after=p.wound.after;}
            const char* gate=p.receiptGate?p.receiptGate:p.firstRefusal?p.firstRefusal:p.bullet.waitReason;
            if(result==Result::Retry){
                if(!gate)gate=issued?"awaiting readback":"before issue";
                if(!retries++){firstRetry=now;firstWait=gate;}
                lastRetry=now;lastWait=gate;
            }else{
                decision=now;outcome=result==Result::Applied?"applied":"refused";
                if(result==Result::Refused)reason=gate;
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
        const auto copy=[&](const auto& source,std::size_t size,auto write){
            using T=typename std::decay_t<decltype(source)>::value_type;
            std::array<T,32> page{};
            for(std::size_t i=0;i<size;i+=page.size()){
                const auto n=(std::min)(page.size(),size-i);
                {std::lock_guard guard(lock);std::copy_n(source.begin()+i,n,page.begin());}
                for(std::size_t j=0;j<n;++j){
                    if(i+j)out<<',';
                    out<<'{';page[j].id.Write(out);write(page[j],i+j);out<<'}';
                }
            }
        };
        copy(rows_,count,[&](const Row& r,std::size_t i){
            const auto& sent=sends_[i];
            out<<",\"epoch\":"<<r.epoch<<",\"host\":"<<r.host<<",\"cause\":"<<static_cast<unsigned>(r.cause)
               <<",\"projectile\":"<<r.projectile<<",\"terminal\":"<<r.terminal<<",\"start\":"<<r.start
               <<",\"firstSend\":"<<r.firstSend<<",\"lastSend\":"<<r.lastSend<<",\"attempts\":"<<r.sends
               <<",\"sendOk\":"<<sent.ok.load()<<",\"sendFailed\":"<<sent.failed.load()<<",\"sendUnknown\":"<<sent.unknown.load()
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
        });
        out<<"],\"gates\":[";
        copy(gates_,gates,[&](const Gate& g,std::size_t){
            out<<",\"epoch\":"<<g.epoch<<",\"tick\":"<<g.tick<<",\"host\":"<<g.host<<",\"decoded\":"<<g.decoded
               <<",\"kind\":"<<g.kind<<",\"reason\":"<<std::quoted(g.reason);
        });
        return out.str()+"]}";
    }
};
}
