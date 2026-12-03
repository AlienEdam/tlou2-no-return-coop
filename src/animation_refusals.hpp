#pragma once
#include <array>
#include <cstdint>
#include <mutex>
#include <sstream>

namespace standalone::animation_refusals {
enum class Reason : unsigned { Binding, Ownership, Sequence, Payload, Completion, Decoder, Unwrap, Mismatch, Unreadable, Count };
inline constexpr std::array Names{"binding","ownership","sequence","payload","completion","decoder","unwrapFailure","bodyMismatch","receiverRigUnreadable"};
static_assert(Names.size()==static_cast<unsigned>(Reason::Count));
using Counts=std::array<std::uint64_t,Names.size()>;

struct Sample {
    std::uint64_t tick{},scope{},spawner{},actor{};
    std::uint32_t sequence{},generation{},senderSkeleton{},receiverSkeleton{};
    unsigned occurrence{};
    int packetTag{-1},innerTag{-1};
    const char* detail{};
};
struct Range {std::uint64_t count{};Sample first{},last{};};
struct Occurrence {
    std::uint64_t scope{},spawner{};
    unsigned occurrence{};
    Counts counts{},unbound{};
};
struct Snapshot {
    std::array<Range,Names.size()> reasons{};
    std::array<Occurrence,32> slots{};
    unsigned used{};
    Counts noBinding{},overflow{};
};
inline void SampleJson(std::ostream& out,const Sample& s){
    const auto optional=[&](std::uint64_t v){if(v)out<<v;else out<<"null";};
    out<<"{\"tick\":"<<s.tick<<",\"sequence\":"<<s.sequence<<",\"scope\":"<<s.scope
       <<",\"spawner\":"<<s.spawner<<",\"occurrence\":"<<s.occurrence<<",\"generation\":";optional(s.generation);
    out<<",\"actor\":";optional(s.actor);
    out<<",\"senderSkeleton\":";optional(s.senderSkeleton);
    out<<",\"receiverSkeleton\":";optional(s.receiverSkeleton);
    out<<",\"packetTag\":";if(s.packetTag>=0)out<<s.packetTag;else out<<"null";
    out<<",\"innerTag\":";if(s.innerTag>=0)out<<s.innerTag;else out<<"null";
    out<<",\"detail\":\""<<s.detail<<"\"}";
}
class Journal {
    mutable std::mutex lock_;
    Snapshot data_;
public:
    void Add(Reason reason,const Sample& s,bool bound){
        std::lock_guard guard(lock_);
        const auto index=static_cast<unsigned>(reason);
        auto& r=data_.reasons[index];
        if(!r.count++)r.first=s;
        r.last=s;
        if(!bound)++data_.noBinding[index];
        unsigned i=0;
        for(;i<data_.used;++i){
            const auto& row=data_.slots[i];
            if(row.scope==s.scope&&row.spawner==s.spawner&&row.occurrence==s.occurrence)break;
        }
        if(i==data_.slots.size()){if(bound)++data_.overflow[index];return;}
        if(i==data_.used){++data_.used;data_.slots[i]={s.scope,s.spawner,s.occurrence,{}};}
        auto& perOccurrence=bound?data_.slots[i].counts:data_.slots[i].unbound;
        ++perOccurrence[index];
    }
    Snapshot Read()const{std::lock_guard guard(lock_);return data_;}
    std::string Json()const{
        const auto copy=Read();
        std::ostringstream out;out<<'{';
        const auto counts=[&](const Counts& values){
            out<<'{';
            for(unsigned i=0;i<Names.size();++i){if(i)out<<',';out<<'"'<<Names[i]<<"\":"<<values[i];}
            out<<'}';
        };
        for(unsigned i=0;i<Names.size();++i){if(i)out<<',';out<<'"'<<Names[i]<<"\":"<<copy.reasons[i].count;}
        out<<",\"bodySkeleton\":"<<copy.reasons[static_cast<unsigned>(Reason::Unwrap)].count+
                                   copy.reasons[static_cast<unsigned>(Reason::Mismatch)].count+
                                   copy.reasons[static_cast<unsigned>(Reason::Unreadable)].count;
        out<<",\"samples\":{";
        for(unsigned i=0;i<Names.size();++i){
            const auto& r=copy.reasons[i];
            if(i)out<<',';out<<'"'<<Names[i]<<"\":";
            if(!r.count){out<<"null";continue;}
            out<<"{\"first\":";SampleJson(out,r.first);out<<",\"last\":";SampleJson(out,r.last);out<<'}';
        }
        out<<"},\"byOccurrence\":[";
        for(unsigned i=0;i<copy.used;++i){
            const auto& row=copy.slots[i];
            if(i)out<<',';out<<"{\"scope\":"<<row.scope<<",\"spawner\":"<<row.spawner
               <<",\"occurrence\":"<<row.occurrence<<",\"counts\":";counts(row.counts);
            out<<",\"unboundCounts\":";counts(row.unbound);out<<'}';
        }
        out<<"],\"withoutBinding\":";counts(copy.noBinding);
        out<<",\"otherBoundOccurrences\":";counts(copy.overflow);out<<'}';return out.str();
    }
};
}
