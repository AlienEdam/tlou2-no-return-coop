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
// From the game's own Capture display: ten or more enemies are a number, fewer are
// icons. It crosses out "most seen minus alive" from the start of its row. The row's
// length is not in the script; nine is inferred, as icons are only used below ten.
// Then 14 enemies with 5 alive cross out all nine. Start the row again when the
// number turns into icons.
inline constexpr int FirstNumber=10;
struct Icons {
    int most{};
    bool Restart(int shown,bool opening){
        const bool again=opening||(shown>0&&shown<FirstNumber&&most>=FirstNumber);
        most=again?shown:(std::max)(most,shown);
        return again;
    }
};
using Boxes=std::array<Box,2>;
template<class Read> bool Decode(std::span<const Id> args,Read read,Boxes& boxes){
    Boxes b{};
    if(args.size()!=4||args[0]!=assault_waves::UpdateEnemies||args[1]!=Widget||!args[2]||!args[3]||
       !read(args[2],b[0])||!read(args[3],b[1])||b[0].tag!=encounter_start::IntTag||b[0].payload>127||
       b[1].tag!=encounter_start::BoolTag||b[1].payload>1)return false;
    boxes=b;return true;
}
// Enemies this player can still see. A dead or departed one never counts.
template<class Book,class Member> int Living(const Book& book,unsigned run,unsigned encounter,Member member){
    int n=0;
    const bool known=book.TryCaptureRoster(run,encounter,[&](const auto& v,unsigned,bool gone,Id died,Id,bool){
        n+=v.key&&member(v)&&v.alive&&!v.killed&&!v.peerKilled&&!gone&&!died;
    });
    return known?n:-1;
}
struct Row {Id tick{},version{};unsigned run{};bool host{},stock{};int raw{},living{},shown{};};
class Counter {
    std::mutex lock_;
    std::atomic<Id> active_{};
    Id next_{};
    int raw_{},shown_{};
    Icons icons_{};
    std::array<Row,128> rows_{};
    Id total_{};
    void Add(Id tick,Id version,unsigned run,bool host,bool stock,int living){
        rows_[total_++%rows_.size()]={tick,version,run,host,stock,raw_,living,shown_};
    }
public:
    // The game's own update. Returns the number to draw. Sets opening to restart the icons.
    int Stock(Id version,unsigned run,bool host,int raw,int living,Id now,bool& opening){
        std::lock_guard guard(lock_);
        if(active_!=version)icons_={};
        raw_=raw;shown_=(std::max)(raw,living);active_=version;next_=now+CheckMs;
        opening=icons_.Restart(shown_,opening);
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
    int Follow(Id version,unsigned run,bool host,int living,Id now,bool& opening){
        std::lock_guard guard(lock_);
        if(active_!=version||living<0)return -1;
        const int wanted=(std::max)(raw_,living);
        if(wanted==shown_)return -1;
        shown_=wanted;opening=icons_.Restart(wanted,false);Add(now,version,run,host,false,living);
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
