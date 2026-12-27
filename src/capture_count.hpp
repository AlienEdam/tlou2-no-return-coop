#pragma once
#include "capture_events.hpp"

// Capture redraws its enemy icons from the wave manager's own count when an NPC
// dies. In r826 play that count was zero while the last enemy was still alive.
// Display only: never draw fewer enemies than the living roster, and follow it down.
namespace standalone::capture_count {
using Id=std::uint64_t;
using Box=encounter_start::Box;
inline constexpr Id Widget=encounter_start::Sid("canvas.hudRoot.hud-siege1");
inline constexpr Id CheckMs=100;
using Boxes=std::array<Box,2>;
template<class Read> bool Decode(std::span<const Id> args,Read read,Boxes& boxes){
    Boxes b{};
    if(args.size()!=4||args[0]!=assault_waves::UpdateEnemies||args[1]!=Widget||!args[2]||!args[3]||
       !read(args[2],b[0])||!read(args[3],b[1])||b[0].tag!=encounter_start::IntTag||b[0].payload>127||
       b[1].tag!=encounter_start::BoolTag||b[1].payload>1)return false;
    boxes=b;return true;
}
// Enemies this player can still see. A dead or departed one never counts.
template<class Book> int Living(const Book& book,unsigned run,unsigned encounter){
    int n=0;
    const bool known=book.TryCaptureRoster(run,encounter,[&](const auto& v,unsigned,bool gone,Id died,Id,bool){
        n+=v.key&&v.alive&&!v.killed&&!v.peerKilled&&!gone&&!died;
    });
    return known?n:-1;
}
struct Row {Id tick{},version{};unsigned run{};bool host{},stock{};int raw{},living{},shown{};};
class Counter {
    std::mutex lock_;
    std::atomic<Id> active_{};
    Id next_{};
    int raw_{},shown_{};
    std::array<Row,128> rows_{};
    Id total_{};
    void Add(Id tick,Id version,unsigned run,bool host,bool stock,int living){
        rows_[total_++%rows_.size()]={tick,version,run,host,stock,raw_,living,shown_};
    }
public:
    // The game's own update. Returns the number to draw.
    int Stock(Id version,unsigned run,bool host,int raw,int living,Id now){
        std::lock_guard guard(lock_);
        raw_=raw;shown_=(std::max)(raw,living);active_=version;next_=now+CheckMs;
        Add(now,version,run,host,true,living);
        return shown_;
    }
    bool Due(Id version,Id now){
        if(!version||active_.load(std::memory_order_relaxed)!=version)return false;
        std::unique_lock guard(lock_,std::try_to_lock);
        if(!guard||now<next_)return false;
        next_=now+CheckMs;return true;
    }
    // Between the game's updates. Returns a new number to draw, or -1.
    int Follow(Id version,unsigned run,bool host,int living,Id now){
        std::lock_guard guard(lock_);
        if(active_!=version||living<0)return -1;
        const int wanted=(std::max)(raw_,living);
        if(wanted==shown_)return -1;
        shown_=wanted;Add(now,version,run,host,false,living);
        return wanted;
    }
    void Stop(){active_=0;}
    std::string Json(){
        std::lock_guard guard(lock_);
        std::ostringstream o;o<<"{\"total\":"<<total_<<",\"rows\":[";
        for(Id i=total_>rows_.size()?total_-rows_.size():0,first=i;i<total_;++i){
            const auto& r=rows_[i%rows_.size()];
            o<<(i==first?"":",")<<"{\"tick\":"<<r.tick<<",\"scope\":"<<r.version<<",\"run\":"<<r.run<<",\"host\":"<<r.host
             <<",\"stock\":"<<r.stock<<",\"game\":"<<r.raw<<",\"living\":"<<r.living<<",\"shown\":"<<r.shown<<'}';
        }
        o<<"]}";return o.str();
    }
};
inline Counter counter;
template<class Native> Id* Send(Native original,Id* out,void* context,int count,bool opening){
    const Box number{static_cast<Id>(count),0,encounter_start::IntTag},start{Id{opening},0,encounter_start::BoolTag};
    const std::array<Id,4> args{assault_waves::UpdateEnemies,Widget,reinterpret_cast<Id>(&number),reinterpret_cast<Id>(&start)};
    return original(out,args.size(),args.data(),context);
}
}
