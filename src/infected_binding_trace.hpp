#pragma once
#include "ordinary_frame.hpp"
#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <sstream>
#include <string_view>

// Evidence only. Writers try once. A missed builder or a late post pass must
// never borrow the previous job's joint readback.
namespace standalone::infected_binding {
using Id=std::uint64_t;
struct Check {
    Id binding{},handle{},original{},registered{},current{},id{},look{},model{},rig{},control{};
    unsigned generation{};
    const char* failed="none";
    const char* follow="not attempted";
    bool operator==(const Check&)const=default;
};
struct Event : Check {
    Id frame{},tick{},spawner{},serial{},requested{},requestedControl{};
    const char* identity="none";
    unsigned slot{},occurrence{},sequence{},fence{},senderSkeleton{},bodySkeleton{};
    const char* result="unchecked";
    bool draw{},post{};
    Id jointHash{};
    std::array<float,6> local{};
};
struct Post {
    Id frame{},actor{},handle{},rig{},model{},id{};
    unsigned generation{};
};
class Journal {
    static constexpr unsigned Capacity=2048,First=128;
    struct History {Id total{};std::array<Event,Capacity> events{};};
    History history_{};
    // A post has no command-list identifier. Retain it as a separate
    // observation, never as the output of a particular builder.
    struct Watch {std::atomic<Id> handle{},frame{};std::atomic<unsigned> generation{};};
    std::array<Watch,32> watched_{};
    static constexpr std::string_view reasons[]{
        "none","not attempted","verified","binding changed","no body","handle unreadable","empty handle",
        "handle points elsewhere","missing handle","flags unreadable","removed","ID unreadable","ID changed",
        "generation unreadable","generation changed","look unreadable","look changed","back pointer unreadable",
        "back pointer changed","handle reread failed","occupant changed during check","binding changed during check",
        "lease not ready","rig not ready","controller or occupant changed","hierarchy changed or unreadable",
        "permit changed or expired","death or missing observer","lease or handle changed","local death","life unknown",
        "death published","lease changed","visible skeleton changed","controller changed","move no longer current",
        "move changed at submission","visible skeleton missing or different","controller mismatch",
        "unknown occupant","unmatched controller","death or unverified life","job binding changed","other"};
    static constexpr unsigned N=static_cast<unsigned>(std::size(reasons));
    static unsigned Reason(std::string_view name){
        for(unsigned i=0;i<N-1;++i)if(name==reasons[i])return i;
        return N-1;
    }
    struct Count {std::atomic<Id> total{},accepted{};};
    Count counts_[2][N][N]{};
    std::atomic_flag busy_{};
    std::atomic<Id> dropped_{};
    static Id Index(Id serial){return serial<=First?serial-1:First+(serial-First-1)%(Capacity-First);}
public:
    void Record(Event e){
        if(!e.post&&std::string_view(e.identity)!="none"){
            // Count before the one-shot journal write, even on contention.
            auto& count=counts_[e.draw][Reason(e.identity)][Reason(e.follow)];
            count.total.fetch_add(1,std::memory_order_relaxed);
            const std::string_view result=e.result;
            if(result=="stored"||result=="host"||result=="held host"||result=="matcher")
                count.accepted.fetch_add(1,std::memory_order_relaxed);
        }
        if(e.draw&&e.slot<watched_.size()&&e.handle&&e.requested&&e.requested==e.current&&
           std::string_view(e.result)!="no job"){
            auto& w=watched_[e.slot];
            w.frame.store(e.frame,std::memory_order_relaxed);
            w.generation.store(e.generation,std::memory_order_relaxed);
            w.handle.store(e.handle,std::memory_order_release);
        }
        if(busy_.test_and_set(std::memory_order_acquire)){++dropped_;return;}
        e.serial=++history_.total;
        history_.events[Index(e.serial)]=e;
        busy_.clear(std::memory_order_release);
    }
    template<class Read>void Finish(const Post& p,Read read){
        if(!p.frame||!p.handle||!p.actor)return;
        for(const auto& w:watched_){
            if(w.handle.load(std::memory_order_acquire)!=p.handle||w.frame.load()!=p.frame||w.generation.load()!=p.generation)continue;
            Event sample{};
            sample.post=true;sample.slot=32;sample.frame=p.frame;sample.handle=p.handle;
            sample.current=p.actor;sample.generation=p.generation;sample.id=p.id;sample.rig=p.rig;sample.model=p.model;
            sample.result="unassigned post";
            sample.jointHash=read(sample.local);
            if(sample.jointHash)Record(sample);
            return;
        }
    }
    std::string Json(){
        auto h=std::make_unique<History>();
        const bool busy=busy_.test_and_set(std::memory_order_acquire);
        if(!busy){
            *h=history_;
            busy_.clear(std::memory_order_release);
        }
        std::ostringstream out;
        out<<"{\"total\":"<<h->total<<",\"dropped\":"<<dropped_.load()<<",\"busy\":"<<(busy?"true":"false")
           <<",\"identityTotals\":[";
        bool comma=false;
        for(unsigned d=0;d<2;++d)for(unsigned i=0;i<N;++i)for(unsigned j=0;j<N;++j){
            const auto& count=counts_[d][i][j];
            const auto accepted=count.accepted.load(),total=count.total.load();
            if(!total)continue;
            out<<(comma?",":"")<<"{\"stage\":\""<<(d?"draw":"receive")<<"\",\"failed\":\""<<reasons[i]
               <<"\",\"follow\":\""<<reasons[j]<<"\",\"total\":"<<total<<",\"accepted\":"<<accepted<<'}';
            comma=true;
        }
        out<<"],\"events\":[";
        for(Id n=1;n<=h->total;++n){
            if(n==First+1&&h->total>Capacity)n=h->total-(Capacity-First)+1;
            const auto& e=h->events[Index(n)];
            if(n>1)out<<',';
            out<<"{\"serial\":"<<n<<",\"tick\":"<<e.tick<<",\"frame\":"<<e.frame<<",\"stage\":\""<<(e.post?"post":e.draw?"draw":"receive")
               <<"\",\"binding\":"<<e.binding<<",\"slot\":"<<(e.slot<32?std::to_string(e.slot):"null")<<",\"spawner\":"<<e.spawner<<",\"occurrence\":"<<e.occurrence
               <<",\"handle\":"<<e.handle<<",\"generation\":"<<e.generation<<",\"id\":"<<e.id<<",\"look\":"<<e.look
               <<",\"original\":"<<e.original<<",\"registered\":"<<e.registered<<",\"current\":"
               <<(e.current?std::to_string(e.current):"null")<<",\"requestedBody\":"<<(e.requested?std::to_string(e.requested):"null")
               <<",\"requestedControl\":"<<(e.requestedControl?std::to_string(e.requestedControl):"null")
               <<",\"jobAssociation\":null,\"identity\":\""<<e.identity<<"\""
               <<",\"model\":"<<e.model<<",\"rig\":"<<e.rig<<",\"control\":"<<e.control
               <<",\"failed\":\""<<e.failed<<"\",\"follow\":\""<<e.follow<<"\",\"result\":\""<<e.result
               <<"\",\"sequence\":"<<e.sequence<<",\"fence\":"<<e.fence<<",\"senderSkeleton\":"<<e.senderSkeleton
               <<",\"bodySkeleton\":"<<e.bodySkeleton<<",\"finalCoreHash\":"<<e.jointHash<<",\"localJoints1and2\":";
            if(!e.jointHash)out<<"null";
            else{out<<'[';for(unsigned j=0;j<e.local.size();++j)out<<(j?",":"")<<e.local[j];out<<']';}
            out<<'}';
        }
        return out.str()+"]}";
    }
};
inline Journal journal;
}
