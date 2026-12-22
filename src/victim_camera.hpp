// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <sstream>
#include <vector>
#include <type_traits>
#include <utility>

namespace standalone::victim_camera {
using Id=std::uint64_t;
using Vec=std::array<float,3>;
enum class Kind {Set,Reset,Direct,Lock,Command,Animated,Detected,Zero,Readback,Killed,Quiet,Kill,
                 Protected,Playback,FirstDown,Released,Pair,Manager,Render};
inline constexpr std::array Names{"set","reset","direct","look-lock","rescue-look-lock","animated","detected","zero",
    "readback","melee-killed","quiet","kill","protected","playback","first-down","released","pair","manager","render"};
struct Seat {
    Id actor{},slot{},generation{};
    explicit operator bool()const{return actor&&slot&&generation;}
    bool operator==(const Seat&)const=default;
};
struct Control {
    Id table{},generation{},selector{};
    float blend{-1},phase{-1};
    bool matches{};
    bool operator==(const Control&)const=default;
};
struct View {
    Vec position{},forward{};
    std::array<float,4> rotation{};
    float fov{};
    Control head{},next{};
    Id pending{},source{},line{},function{},managerGeneration{};
    unsigned index{};
    bool valid{},stack{},request{};
};
struct Pair {
    Id enemy{},generation{},action{},allocation{},definition{},otherAction{},otherAllocation{};
    std::array<Id,2> info{},clips{};
    std::array<float,2> phases{-1,-1};
    std::array<Id,2> refs{};
    Vec victim{},attacker{};
    bool registered{},contributing{},readable{},finisher{},roots{};
    bool operator==(const Pair&)const=default;
};
struct Row {
    Id ordinal{},serial{},begin{},tick{},us{},frame{},render{},binding{},episode{},caller{},selector{},line{},clip{},subject{},value{};
    Kind kind{};
    Seat seat{};
    View view{};
    Pair pair{};
    std::array<unsigned,4> blend{};
    Id start{},infoRef{},source{},startAddress{};
    bool hasBlend{},hasStart{},returned{},passed{},known{},layers{};
};
inline constexpr Id WindowMs=34000,TailMs=1500,FrameMs=16;
struct Window {
    Seat seat{};
    Id first{},start{},until{},limit{},binding{},episode{},action{},renders{},samples{},lastSample{},down{},ended{},lethal{};
    bool layers{},force{};
    View prior{},lastRequest{};
    Id bucket{},burst{};
    Pair pair{};
};
inline bool SameRequest(const View& a,const View& b){
    return a.request==b.request&&a.pending==b.pending&&a.source==b.source&&a.line==b.line&&a.function==b.function;
}
inline bool Change(const View& a,const View& b){
    return a.valid!=b.valid||a.stack!=b.stack||a.managerGeneration!=b.managerGeneration||
        a.head.table!=b.head.table||a.head.generation!=b.head.generation||a.head.selector!=b.head.selector||
        a.next.table!=b.next.table||a.next.generation!=b.next.generation||
        a.next.selector!=b.next.selector||!SameRequest(a,b);
}
// Only the status worker allocates or formats. Never wait for another writer
// or the reader. First rows survive saturation, later rows rotate in order.
template<size_t Capacity=8192,size_t Keep=128> class Journal {
    static_assert(Keep<Capacity);
    struct Slot {std::atomic_flag busy{};Row row{};};
    std::array<Slot,Capacity> slots_{};
    std::array<Row,96> recent_{};
    Id recentCount_{};
    std::atomic_flag busy_{};
    std::atomic<Id> deadline_{},drops_{},sequence_{};
    Window w_{};
    Id count_{},epoch_{},lastBinding_{},lastEpisode_{},lastAction_{};
    Seat lastSeat_{};
    struct Guard {std::atomic_flag& flag;~Guard(){flag.clear(std::memory_order_release);}};
    static size_t Index(Id i){return i<Keep?i:Keep+(i-Keep)%(Capacity-Keep);}
    void Save(const Row& row){
        auto& slot=slots_[Index(count_++)];
        if(slot.busy.test_and_set(std::memory_order_acquire)){++drops_;return;}
        slot.row=row;slot.row.ordinal=count_-1;slot.busy.clear(std::memory_order_release);
    }
public:
    bool enabled=true;
    bool Live(Id now)const{return enabled&&now&&now<=deadline_.load(std::memory_order_acquire);}
    void Put(Row r){
        if(!enabled||!r.tick||!r.seat)return;
        if(busy_.test_and_set(std::memory_order_acquire)){++drops_;return;}
        Guard guard{busy_};
        const auto seq=++sequence_;
        const bool protectedEvent=r.kind==Kind::Protected;
        const bool detect=r.kind==Kind::Detected;
        const bool zero=r.kind==Kind::Zero;
        const bool fresh=protectedEvent&&r.binding&&r.episode&&
            (r.binding!=lastBinding_||r.episode!=lastEpisode_||r.seat!=lastSeat_);
        const bool newAction=detect&&r.pair.allocation&&(r.pair.allocation!=lastAction_||r.seat!=lastSeat_);
        const bool active=r.seat==w_.seat&&r.tick>=w_.start&&r.tick<=w_.until;
        if(protectedEvent&&!fresh)return;
        if(detect&&!newAction)return;
        if(!active&&r.kind<=Kind::Animated){
            r.serial=seq;recent_[recentCount_++%recent_.size()]=r;return;
        }
        if(!active||(fresh&&w_.episode)){
            if(!fresh&&!newAction&&!zero&&r.kind!=Kind::Killed)return;
            if(!fresh&&!newAction&&lastSeat_==r.seat&&lastEpisode_&&r.tick<=w_.start+WindowMs)return;
            w_={};w_.seat=r.seat;w_.first=seq;w_.start=r.tick;w_.until=w_.limit=r.tick+WindowMs;w_.force=true;
            count_=0;++epoch_;lastEpisode_=lastBinding_=lastAction_=0;lastSeat_=r.seat;
            for(Id i=recentCount_>(Id)recent_.size()?recentCount_-recent_.size():0;i<recentCount_;++i){
                const auto& pre=recent_[i%recent_.size()];
                if(pre.seat==r.seat&&r.tick>=pre.tick&&r.tick-pre.tick<=350){
                    if(!count_)w_.first=pre.serial;
                    Save(pre);
                }
            }
            recentCount_=0;
            deadline_.store(w_.until,std::memory_order_release);
        }
        if(!w_.episode&&!w_.lethal&&(zero||r.kind==Kind::Killed)){
            w_.lethal=r.tick;w_.ended=0;w_.until=w_.limit;
            deadline_.store(w_.until,std::memory_order_release);
        }
        if(protectedEvent){
            w_.binding=lastBinding_=r.binding;w_.episode=lastEpisode_=r.episode;
            w_.until=w_.limit;w_.ended=0;w_.force=true;deadline_.store(w_.until,std::memory_order_release);
        }
        if(detect)w_.action=lastAction_=r.pair.allocation;
        if(r.kind==Kind::Playback||r.kind==Kind::FirstDown||r.kind==Kind::Released){
            if(!w_.episode||r.binding!=w_.binding||r.episode!=w_.episode)return;
            if(r.kind==Kind::Playback){if(w_.layers)return;w_.layers=true;w_.ended=0;}
            else if(r.kind==Kind::FirstDown){
                if(w_.down&&!w_.layers)return;
                w_.down=r.tick;w_.layers=false;
            }else if(w_.ended)return;
            w_.force=true;
        }
        if(r.kind==Kind::FirstDown||r.kind==Kind::Released||
           (!w_.episode&&(r.kind==Kind::Quiet||r.kind==Kind::Kill||r.kind==Kind::Reset))){
            // Never let resets or repeat commands slide the hard limit.
            if(!w_.ended)w_.ended=r.tick;
            w_.until=(std::min)(w_.until,w_.ended+TailMs);
            deadline_.store(w_.until,std::memory_order_release);
        }
        if(r.kind==Kind::Playback){
            w_.until=w_.limit;
            deadline_.store(w_.until,std::memory_order_release);
        }
        if(r.kind==Kind::Pair&&w_.pair==r.pair)return;
        if(r.kind==Kind::Pair||detect)w_.pair=r.pair;
        else r.pair=w_.pair;
        for(unsigned i=0;i<2;++i)if(r.startAddress&&r.startAddress==r.pair.refs[i])r.infoRef=i+1;
        r.startAddress=0;
        if(r.kind==Kind::Manager&&(!r.view.request||SameRequest(w_.lastRequest,r.view)))return;
        if(r.view.request)w_.lastRequest=r.view;
        if(r.kind==Kind::Render){
            ++w_.renders;
            if(!w_.force&&r.tick<w_.lastSample+FrameMs&&!Change(w_.prior,r.view))return;
            if(r.tick>=w_.bucket+FrameMs){w_.bucket=r.tick;w_.burst=0;}
            if(w_.burst>=4)return;
            ++w_.burst;
            w_.prior=r.view;w_.force=false;w_.lastSample=r.tick;++w_.samples;
        }
        r.serial=seq;r.render=w_.renders;r.layers=w_.layers;
        r.binding=w_.binding;r.episode=w_.episode;
        Save(r);
    }
    struct Snapshot {Window window;std::vector<Row> rows;Id epoch{},count{},drops{},overwritten{},gaps{};};
    Snapshot Read(){
        Snapshot s{};
        if(busy_.test_and_set(std::memory_order_acquire))return s;
        s.window=w_;s.count=count_;s.epoch=epoch_;s.drops=drops_.load();
        busy_.clear(std::memory_order_release);
        s.overwritten=s.count>Capacity?s.count-Capacity:0;
        s.rows.reserve(static_cast<size_t>((std::min)(s.count,Id{Capacity})));
        for(Id i=0;i<s.count;++i){
            if(i==Keep)i+=s.overwritten;
            auto& cell=slots_[Index(i)];
            if(cell.busy.test_and_set(std::memory_order_acquire)){++s.gaps;continue;}
            const auto row=cell.row;cell.busy.clear(std::memory_order_release);
            if(row.ordinal==i&&row.serial>=s.window.first&&row.seat==s.window.seat)s.rows.push_back(row);
            else ++s.gaps;
        }
        if(busy_.test_and_set(std::memory_order_acquire))return {};
        const bool same=epoch_==s.epoch;busy_.clear(std::memory_order_release);
        return same?std::move(s):Snapshot{};
    }
};
inline Journal<> journal;
// The return value is the journal's observed selector, for recording only.
using CameraTap=Id(*)(Kind,Id,Id,Id,Id,Id,const void*,const void*,const void*,bool,bool,Id);
inline CameraTap tap{};
inline void (*rendered)(Id){};
inline void (*beforeSet)(Id){};
inline void (*stamp)(Row&){};
inline Id Request(Kind kind,Id actor,Id generation,Id caller,Id function=0,Id line=0,
                    const void* selector=nullptr,const void* blend=nullptr,const void* start=nullptr,
                    bool returned=false,bool known=true,Id begin=0){
    if(tap&&journal.enabled)return tap(kind,actor,generation,caller,function,line,selector,blend,start,returned,known,begin);
    return 0;
}

inline void Injury(Id now,Seat seat,Id binding,Id episode){
    if(!journal.enabled||!seat)return;
    Row r{};r.tick=now;r.seat=seat;r.binding=binding;r.episode=episode;r.kind=Kind::Protected;
    if(stamp)stamp(r);
    journal.Put(r);
}
inline void Patient(Id now,Seat seat,Id binding,Id episode,bool down,bool playing){
    if(!journal.enabled||!seat||!episode||!binding)return;
    Row r{};r.tick=now;r.seat=seat;r.binding=binding;r.episode=episode;
    if(stamp)stamp(r);
    r.kind=!down?Kind::Released:playing?Kind::Playback:Kind::FirstDown;journal.Put(r);
}
}
