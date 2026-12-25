#pragma once
#include <array>
#include <atomic>
#include <cstdint>

// P2's gunfire counts as noticing P2, for a human that already knows P2.
// A hit is P2's own bullet landing on that human. A heard shot is the human's
// stock hearing record of P2 changing as a P2 shot arrives, so silencers,
// distance and difficulty stay with the game.
namespace standalone::partner_fire {
using Id=std::uint64_t;
inline constexpr Id Life=3000;
// The record may change at any point since the last read, and a shot's sound
// and its report can arrive a few frames apart.
inline constexpr Id Slack=100,Stale=1000;
inline std::atomic<Id> shotAt{}; // Written by the receiver. The host reads it.
inline std::atomic<Id> hitsNoted{},heardNoted{};
enum class Cause:unsigned {None,Hit,Heard};
constexpr const char* Names[]{"none","hit","heard"};

struct Hit {Id scope{},id{},at{};unsigned generation{},shooter{};};
// The script pass both writes and reads this list.
class Hits {
    std::array<Hit,16> rows_{};
    unsigned next_{};
public:
    void Note(Id scope,Id id,unsigned generation,unsigned shooter,Id at){
        if(!scope||!id||!generation||!shooter||!at)return;
        ++hitsNoted;
        for(auto& r:rows_)if(r.scope==scope&&r.id==id&&r.generation==generation){r.at=at;r.shooter=shooter;return;}
        rows_[next_++%rows_.size()]={scope,id,at,generation,shooter};
    }
    // A P2 that was replaced does not pass its hits on.
    Id At(Id scope,Id id,unsigned generation,unsigned shooter)const{
        for(const auto& r:rows_)if(scope&&r.scope==scope&&r.id==id&&r.generation==generation&&r.shooter==shooter)return r.at;
        return 0;
    }
};
inline Hits hits;

class Notice {
    std::int64_t tick_{};
    Id read_{},heard_{};
    unsigned source_{};
public:
    // A first read, or one after a gap, only sets the reference.
    void Heard(bool valid,std::int64_t tick,Id now,Id shot,unsigned source=1){
        if(source!=source_){*this={};source_=source;}
        if(!valid)return;
        const bool fresh=read_&&now>=read_&&now-read_<=Stale;
        if(fresh&&tick>tick_&&shot&&shot<=now&&shot+Slack>=read_){heard_=now;++heardNoted;}
        tick_=tick;read_=now;
    }
    Cause Now(Id now,Id hit,bool knows)const{
        const auto live=[&](Id at){return at&&now>=at&&now-at<=Life;};
        return !knows?Cause::None:live(hit)?Cause::Hit:live(heard_)?Cause::Heard:Cause::None;
    }
};
}
