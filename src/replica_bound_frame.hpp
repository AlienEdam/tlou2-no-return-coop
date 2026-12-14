// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "tw_player_root_commit.hpp"
#include <mutex>

namespace standalone::replica_bound_frame {
using tw_player_root_commit::Frame;
using native_join::Body;
struct Life {
    std::uint64_t scope{},actorId{},handle{};
    std::uint32_t generation{};
    bool operator==(const Life&) const = default;
};
struct Sample { Frame frame{}; Body world{}; };
struct Checkpoint {
    std::mutex lock;
    Life life{};
    Sample sample{};
};
enum class Outcome : unsigned { Finite, Unobserved, Restored, NoHistory, Changed, Failed };
inline constexpr std::array labels{"finite","unobserved","restored","no history","binding or frame changed","repair failed"};
// GetBoundFrame tests XYZ and all four rotation lanes. Its translation W is padding.
inline bool FiniteWorld(const Body& b){
    for(unsigned i=0;i<8;++i)if(i!=3&&!std::isfinite(b.v[i]))return false;
    return true;
}
inline bool SafeRaw(const Sample& s){
    for(const auto* body:{&s.frame.local,&s.frame.parent.pose})
        for(float lane:body->v)if(!std::isfinite(lane))return false;
    return FiniteWorld(s.world);
}
// Read samples the engine's composed result and its corresponding native frame.
// Restore must recheck this exact receiver and observed input at the store.
template<class Current,class Read,class Restore>
Outcome Before(Checkpoint& checkpoint,Life life,Current current,Read read,Restore restore){
    if(!current())return Outcome::Unobserved;
    Sample seen{};
    if(!read(seen)||!current())return Outcome::Unobserved;
    if(FiniteWorld(seen.world)){
        auto pose=seen.world;
        pose.v[3]=1.f;
        if(native_join::ValidBody(pose)){
            std::lock_guard guard(checkpoint.lock);
            checkpoint.life=life;
            checkpoint.sample=seen;
        }
        return Outcome::Finite;
    }
    Sample good{};
    {
        std::lock_guard guard(checkpoint.lock);
        if(checkpoint.life!=life)return Outcome::NoHistory;
        good=checkpoint.sample;
    }
    Sample again{};
    if(!current()||!read(again)||std::memcmp(&again.frame,&seen.frame,sizeof(Frame))||!current())
        return Outcome::Changed;
    if(FiniteWorld(again.world))return Outcome::Finite;
    if(!restore(seen,good))return Outcome::Failed;
    Sample after{};
    return current()&&read(after)&&FiniteWorld(after.world)&&current()?Outcome::Restored:Outcome::Failed;
}
inline freeze::Ring<8,64> events;
inline void Record(Outcome result,bool player,Life key,unsigned type,std::uintptr_t actor){
    if(result==Outcome::Finite||result==Outcome::Unobserved)return;
    events.Put({GetTickCount64(),static_cast<unsigned>(result),player?1ULL:0ULL,type,key.handle,key.generation,actor,key.scope});
}
inline std::string Status(){
    const auto end=events.next.load(std::memory_order_acquire);
    std::ostringstream out;out<<"{\"total\":"<<end<<",\"recent\":[";
    bool comma=false;
    for(auto i=end>events.slots.size()?end-events.slots.size()+1:1;i<=end;++i){
        const auto& slot=events.slots[(i-1)%events.slots.size()];
        if(slot.tag.load(std::memory_order_acquire)!=2*i)continue;
        std::array<freeze::Word,8> row{};
        for(unsigned j=0;j<row.size();++j)row[j]=slot.values[j].load(std::memory_order_relaxed);
        if(slot.tag.load(std::memory_order_acquire)!=2*i||row[1]>=labels.size())continue;
        if(comma)out<<',';
        comma=true;
        out<<"{\"tick\":"<<row[0]<<",\"result\":\""<<labels[row[1]]<<"\",\"role\":\""
           <<(row[2]?"remote player":"enemy copy")<<"\",\"job\":"<<row[3]<<",\"handle\":"<<row[4]
           <<",\"generation\":"<<row[5]<<",\"actor\":"<<row[6]<<",\"scope\":"<<row[7]<<'}';
    }
    out<<"]}";return out.str();
}
}
