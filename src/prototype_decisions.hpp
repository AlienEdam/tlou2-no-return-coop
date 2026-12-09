#pragma once
#include <array>
#include <atomic>
#include <cstdint>
#include <map>
#include <mutex>
#include <sstream>
#include <string>

namespace standalone::prototype_decisions {
using Id=std::uint64_t;
inline std::atomic<bool> tracePuppet{},traceFlinch{};
inline std::atomic<unsigned> bundle{};
enum class Binding { Ready, Frame, World, Host, Practice, Commands, Actors, Unpublished, MissingBody,
    TrackBusy, TrackMissing, Scope, Identity, StaleTrack, Family, Epoch, Freshness, Capability,
    Ownership, Admission, Job, Roster, Handle, GuestControl, Count };
inline constexpr const char* reasons[]{"ready","missing native frame","world inactive","host seat","practice",
    "native commands disabled","actors unavailable","tracks unpublished","missing mapped body","track lock busy",
    "no mapped track","encounter changed","track identity changed","stale track","unsupported family",
    "route identity changed","stale route","missing authority capability","ownership changed","admission refused",
    "animation job changed","roster binding or life changed","live handle changed","guest control refused"};
static_assert(std::size(reasons)==static_cast<unsigned>(Binding::Count));
struct Runner {
    Id scope{},spawner{},occurrence{},host{},guest{},generation{};
    bool operator==(const Runner&)const=default;
};
class RunnerCounts {
    struct Row {Runner id{};std::array<Id,std::size(reasons)> counts{};};
    mutable std::mutex lock_;
    std::array<Row,256> rows_{};
    unsigned next_{};
public:
    void Note(const Runner& runner,Binding why){
        if(!runner.scope||!runner.spawner||!runner.guest||why==Binding::Ready)return;
        std::lock_guard lock(lock_);
        Row* slot=nullptr;
        for(auto& entry:rows_)if(entry.id==runner){slot=&entry;break;}
        if(!slot){slot=&rows_[next_++%rows_.size()];*slot={runner};}
        ++slot->counts[static_cast<unsigned>(why)];
    }
    std::string Json()const{
        decltype(rows_) copy;{std::lock_guard lock(lock_);copy=rows_;}
        std::ostringstream out;out<<'[';bool comma=false;
        for(const auto& r:copy)if(r.id.scope){
            if(comma)out<<',';comma=true;
            out<<"{\"scope\":"<<r.id.scope<<",\"spawner\":"<<r.id.spawner<<",\"occurrence\":"<<r.id.occurrence
               <<",\"hostId\":"<<r.id.host<<",\"guestId\":"<<r.id.guest<<",\"generation\":"<<r.id.generation<<",\"refusals\":{";
            bool next=false;for(unsigned i=1;i<r.counts.size();++i)if(r.counts[i]){
                if(next)out<<',';next=true;out<<'"'<<reasons[i]<<"\":"<<r.counts[i];
            }
            out<<"}}";
        }
        out<<']';return out.str();
    }
};
inline RunnerCounts runners;
}
