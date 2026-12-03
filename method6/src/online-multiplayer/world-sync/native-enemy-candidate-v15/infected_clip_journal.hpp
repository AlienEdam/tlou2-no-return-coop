#pragma once
#include <Windows.h>
#include <array>
#include <atomic>
#include <cstdint>
#include <string>

namespace nr_infected_clips {
struct ResolverKey {
    std::uint64_t actorId{}, binding{};
    std::uint32_t generation{}, bodySkeleton{}, jobHierarchy{}, sourceSkeleton{};
    bool operator==(const ResolverKey&) const = default;
};
enum class Resolution { AcrossHierarchy, TrueMiss, RefusedCandidate };

class ResolverJournal {
    struct Row {
        ResolverKey key{};
        std::uint64_t accepted{}, misses{}, refused{}, lastAcceptedClip{}, lastMissingClip{};
        std::uint32_t lastAuthoredHierarchy{};
    };
    struct Slot {
        SRWLOCK lock=SRWLOCK_INIT;
        std::array<Row,32> recent{};
        unsigned next{};
    };
    std::array<Slot,32> slots_{};
    std::atomic<std::uint64_t> skipped_{}, evicted_{};
public:
    // Count the final result once per clip resolution outside whole-list holds.
    // Animation workers never wait for a status read or another worker.
    void Note(unsigned slot,const ResolverKey& key,std::uint64_t clip,Resolution result,std::uint32_t authored){
        if(slot>=slots_.size()||!key.actorId||!key.binding||!key.generation){++skipped_;return;}
        auto& book=slots_[slot];
        if(!TryAcquireSRWLockExclusive(&book.lock)){++skipped_;return;}
        Row* row=nullptr;
        for(auto& known:book.recent){
            if(known.key==key){row=&known;break;}
            if(!known.key.binding)break;
        }
        if(!row){
            row=&book.recent[book.next++%book.recent.size()];
            if(row->key.binding)++evicted_;
            *row={key};
        }
        if(result==Resolution::AcrossHierarchy){
            ++row->accepted;row->lastAcceptedClip=clip;row->lastAuthoredHierarchy=authored;
        }else if(result==Resolution::RefusedCandidate){
            ++row->refused;
        }else{
            ++row->misses;row->lastMissingClip=clip;
        }
        ReleaseSRWLockExclusive(&book.lock);
    }
    std::string Json(){
        std::string out="{\"sources\":[";
        bool comma=false;
        for(auto& book:slots_){
            AcquireSRWLockShared(&book.lock);
            const auto recent=book.recent;
            ReleaseSRWLockShared(&book.lock);
            for(const auto& r:recent){
                if(!r.key.binding)continue;
                if(comma)out+=',';
                comma=true;
                out+="{\"actorId\":"+std::to_string(r.key.actorId)+",\"generation\":"+std::to_string(r.key.generation)+
                    ",\"binding\":"+std::to_string(r.key.binding)+",\"bodySkeleton\":"+std::to_string(r.key.bodySkeleton)+
                    ",\"jobHierarchy\":"+std::to_string(r.key.jobHierarchy)+",\"sourceSkeleton\":"+std::to_string(r.key.sourceSkeleton)+
                    ",\"acceptedAcrossHierarchy\":"+std::to_string(r.accepted)+",\"trueMisses\":"+std::to_string(r.misses)+
                    ",\"refusedCandidateClips\":"+std::to_string(r.refused)+
                    ",\"lastAcceptedClip\":"+std::to_string(r.lastAcceptedClip)+",\"lastAuthoredHierarchy\":"+std::to_string(r.lastAuthoredHierarchy)+
                    ",\"lastMissingClip\":"+std::to_string(r.lastMissingClip)+"}";
            }
        }
        return out+"],\"skipped\":"+std::to_string(skipped_.load())+",\"evicted\":"+std::to_string(evicted_.load())+"}";
    }
};
inline ResolverJournal resolverJournal;
}
