#pragma once
#include "enemy_awareness.hpp"
#include "enemy_evaluation_fiber.hpp"
#include "lib/run-join/encounter-start/pins.hpp"
#include <array>
#include <cstdint>
#include <mutex>
#include <string>

namespace standalone::exposure_cue {
using Id=std::uint64_t;
inline constexpr Id Sound=0xdded8477bb675322ULL; // sfx-hud-stealth-notification
inline constexpr std::uintptr_t ScriptReturn=0x41d78f,PerceptionReturn=0x69983b;
using Pin=encounter_start_pin::Target;
inline constexpr Pin Play{"play-spot-player-stinger",0x41d700,283,0xcacb94246aaf3a23ULL};
inline constexpr Pin Register{"play-spot-player-stinger registration",0x87560,73,0x0efdeefd07550599ULL};
inline constexpr Pin Natural{"npc-spot-player stock HUD notification",0x6997fa,143,0x9d6a2734fb451965ULL};
inline constexpr Id Grace=120,Overlap=750,Quiet=2000,MaximumDelay=750;
inline constexpr unsigned Capacity=128;
struct Body {
    Id id{},entry{},generation{};
    bool operator==(const Body&)const=default;
    explicit operator bool()const{return id&&entry&&generation;}
};
struct Room {
    Id hostBoot{},guestBoot{};unsigned run{},encounter{};bool host{};
    Body local{},partner{};
    bool operator==(const Room&)const=default;
    explicit operator bool()const{return hostBoot&&guestBoot&&run&&encounter&&local&&partner&&
        local.id!=partner.id&&local.entry!=partner.entry;}
};
inline bool Recent(Id now,Id at,Id window){return at&&at<=now&&now-at<=window;}
enum class Sight { Unknown, Clear, Exposed };
inline Sight LocalSight(bool host,Id revision,bool engaged,const enemy_awareness::Sight& sight){
    const auto level=sight.player[host?0:1];
    if(!revision||!sight.Valid()||level==enemy_awareness::Unknown)return Sight::Unknown;
    if(level!=2)return Sight::Clear;
    if(!engaged||sight.target>=2)return Sight::Unknown;
    return Sight::Exposed;
}
struct Ticket {Room room{};Id serial{};explicit operator bool()const{return serial!=0;}};
struct Counts {Id episodes{},stock{},covered{},requested{},delivered{},suppressed{},silent{},expired{};};
struct NativeRequest {Room room{};Id serial{};bool pass{true},tracked{},ours{};};
class Tracker {
    mutable std::mutex mutex_;
    Room room_{},naturalRoom_{};
    Id epoch_{},sequence_{},episode_{},confirmedAt_{},started_{},quiet_{},stockAt_{},played_{},doing_{},syntheticFlight_{},naturalFlight_{};
    Room naturalFlightRoom_{};
    unsigned contacts_{};
    bool complete_{},entered_{},deferred_{};
    unsigned failedSpawns_{};
    std::array<bool,Capacity> rows_{};
    Counts counts_{};
    void ResetRows(){
        rows_={};contacts_=0;episode_=confirmedAt_=started_=quiet_=played_=doing_=syntheticFlight_=0;complete_=entered_=deferred_=false;failedSpawns_=0;
    }
    void Retire(unsigned index,Id now){
        if(index>=rows_.size()||!rows_[index])return;
        rows_[index]=false;
        if(--contacts_==0)quiet_=now;
    }
    bool IsCurrent(const Ticket& t)const{return t&&room_==t.room&&episode_==t.serial;}
public:
    void Reset(){
        std::lock_guard lock(mutex_);
        ResetRows();room_=naturalRoom_=naturalFlightRoom_={};stockAt_=naturalFlight_=0;++epoch_;
    }
    void Suspend(){
        std::lock_guard lock(mutex_);
        if(episode_)complete_=true;
        doing_=0;
    }
    void Forget(unsigned index,Id now){
        std::lock_guard lock(mutex_);Retire(index,now);
    }
    // Only a fresh native P1 sample or authenticated P1 sight for P2 reaches this entry.
    // An expired ticket or an unknown level never establishes a fresh period of stealth.
    Ticket Observe(const Room& room,unsigned index,Id now,Id expires,Sight sight){
        if(!room||index>=rows_.size()||!now||expires<=now||sight==Sight::Unknown)return {};
        std::lock_guard lock(mutex_);
        if(room_!=room){
            if(room_||(naturalFlight_&&naturalFlightRoom_!=room))++epoch_;
            if(naturalFlightRoom_!=room){naturalFlight_=0;naturalFlightRoom_={};}
            if(naturalRoom_!=room){stockAt_=0;naturalRoom_={};}
            ResetRows();room_=room;
        }
        if(!contacts_&&episode_&&quiet_&&now>=quiet_&&now-quiet_>=Quiet){
            episode_=confirmedAt_=started_=quiet_=played_=doing_=syntheticFlight_=0;complete_=entered_=deferred_=false;failedSpawns_=0;
        }
        if(sight==Sight::Clear){Retire(index,now);return {};}
        if(!rows_[index]){rows_[index]=true;++contacts_;}
        quiet_=0;confirmedAt_=now;
        if(!episode_){episode_=++sequence_;started_=now;++counts_.episodes;}
        if(complete_||doing_)return {};
        if(naturalRoom_==room&&Recent(now,stockAt_,Overlap)){
            complete_=true;++counts_.covered;return {};
        }
        if(!Recent(now,started_,MaximumDelay)){complete_=true;++counts_.expired;return {};}
        if(now-started_<Grace||(naturalFlight_&&naturalFlightRoom_==room))return {};
        doing_=episode_;entered_=deferred_=false;return {room,episode_};
    }
    bool Issue(const Ticket& t){
        std::lock_guard lock(mutex_);
        if(!IsCurrent(t)||doing_!=t.serial||!contacts_||complete_)return false;
        entered_=true;++counts_.requested;return true;
    }
    void Finish(const Ticket& t,bool called){
        std::lock_guard lock(mutex_);
        if(!IsCurrent(t)||doing_!=t.serial)return;
        doing_=0;
        if(called&&!complete_&&!deferred_){complete_=true;++counts_.silent;}
        entered_=false;
    }
    // Both original sites explicitly support a null sound process. Never borrow a sound handle.
    NativeRequest Before(const Room& room,Id now,const Ticket& ours){
        if(!room)return {room,0,!static_cast<bool>(ours)};
        std::lock_guard lock(mutex_);
        if(ours){
            if(!IsCurrent(ours)||room!=ours.room||doing_!=ours.serial||!entered_||!contacts_||complete_||
                (naturalFlight_&&naturalFlightRoom_==room)||(naturalRoom_==room&&Recent(now,stockAt_,Overlap))){
                if(IsCurrent(ours)&&!complete_){
                    if(naturalRoom_==room&&Recent(now,stockAt_,Overlap)){complete_=true;++counts_.covered;}
                    else deferred_=true;
                }
                return {room,0,false};
            }
            syntheticFlight_=ours.serial;
            return {room,ours.serial,true,true,true};
        }
        if(room==room_&&((syntheticFlight_&&syntheticFlight_==episode_)||(played_&&(Recent(now,played_,Overlap)||
            (contacts_&&Recent(now,confirmedAt_,MaximumDelay)))))){
            ++counts_.suppressed;return {room,0,false};
        }
        if(naturalFlightRoom_!=room){naturalFlightRoom_=room;naturalFlight_=0;}
        ++naturalFlight_;return {room,epoch_,true,true,false};
    }
    void After(const NativeRequest& request,Id now,bool submitted){
        if(!request.tracked)return;
        std::lock_guard lock(mutex_);
        if(!request.ours){
            if(request.serial!=epoch_||(room_&&room_!=request.room))return;
            if(naturalFlightRoom_==request.room&&naturalFlight_)--naturalFlight_;
            if(submitted){
                naturalRoom_=request.room;stockAt_=now;++counts_.stock;
                if(room_==request.room&&episode_&&!complete_&&contacts_){complete_=true;++counts_.covered;}
            }
            return;
        }
        if(room_!=request.room||episode_!=request.serial)return;
        syntheticFlight_=0;
        if(submitted){played_=now;complete_=true;++counts_.delivered;}
        else deferred_=++failedSpawns_<2;
    }
    Counts Snapshot()const{std::lock_guard lock(mutex_);return counts_;}
    std::string Json()const{
        const auto c=Snapshot();
        return "{\"episodes\":"+std::to_string(c.episodes)+",\"stockSubmitted\":"+std::to_string(c.stock)+
            ",\"stockCovered\":"+std::to_string(c.covered)+",\"scriptRequests\":"+std::to_string(c.requested)+
            ",\"supplementSubmitted\":"+std::to_string(c.delivered)+",\"duplicateStockSkipped\":"+std::to_string(c.suppressed)+
            ",\"scriptWithoutSound\":"+std::to_string(c.silent)+",\"expired\":"+std::to_string(c.expired)+"}";
    }
};
inline Tracker tracker;
inline r21_enemy_evaluation::FiberValues<Ticket> submitting;
inline std::atomic<bool> available{};
inline Ticket Invoking(){
    const auto* t=submitting.Any()?submitting.Current():nullptr;
    return t?*t:Ticket{};
}
template<class Game,class Current>
void Dispatch(Tracker& control,const Ticket& ticket,Game& game,Current current){
    if(!ticket)return;
    struct Job {Game& game;bool called{};} job{game};
    if(current()&&control.Issue(ticket)){
        submitting.Within(&ticket,[](void* raw){
            auto& action=*static_cast<Job*>(raw);
            if(submitting.Current()){action.called=true;action.game.Call(Play,0,nullptr);}
        },&job);
    }
    control.Finish(ticket,job.called);
}
}
