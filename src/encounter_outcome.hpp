#pragma once
#include "lib/run-join/encounter-start/start_core.hpp"
#include "wave_trace.hpp"
#include <array>
#include <atomic>
#include <cstdint>
#include <mutex>
#include <sstream>

namespace standalone::encounter_outcome {
using Id=std::uint64_t;
using encounter_start::Sid;
enum class Event : unsigned { Encounter, DirectorSuccess, Complete, Credited, PlayerDied, ObjectiveFailed,
    RunFailed, Abandoned, Score, Statistics, PostFlow, Retirement, Removed, Hideout, Returned,
    CompleteBanner, FailedBanner, FirstReturnBanner, NpcDied, AllWavesCompleted, Count };
inline constexpr std::array Names{"encounter", "assault success", "encounter complete", "credited encounter",
    "player died", "player encounter failed", "run failed", "run abandoned", "encounter score",
    "statistics page", "post flow complete", "partner retirement", "partner removed", "hideout entry",
    "returned partner", "complete banner", "failed banner", "first return banner", "npc died", "all waves completed"};
static_assert(Names.size()==static_cast<std::size_t>(Event::Count));
inline bool LocalResult(Event event){
    switch(event){
    case Event::DirectorSuccess:case Event::Complete:case Event::Credited:case Event::ObjectiveFailed:
    case Event::RunFailed:case Event::Abandoned:case Event::Score:case Event::Statistics:
    case Event::PostFlow:case Event::CompleteBanner:case Event::FailedBanner:case Event::Hideout:return true;
    default:return false;
    }
}
inline Event Message(Id sid){
    switch(sid){
    case Sid("all-waves-completed"):return Event::AllWavesCompleted;
    case Sid("encounter-complete"):return Event::Complete;
    case Sid("rogue-encounter-complete"):return Event::Credited;
    case Sid("rogue-run-failed"):return Event::RunFailed;
    case Sid("player-died"):return Event::PlayerDied;
    case Sid("player-encounter-failed"):return Event::ObjectiveFailed;
    case Sid("rogue-run-abandoned"):return Event::Abandoned;
    case Sid("post-flow-complete"):return Event::PostFlow;
    case Sid("started-animating-post-scores"):return Event::Statistics;
    // r219: the retail death event the buddy check reads, if it passes this hook.
    case Sid("npc-died"):return Event::NpcDied;
    default:return Event::Count;
    }
}
inline Event Banner(Id cipher){
    if(cipher==Sid("ENCOUNTER_MISSION_COMPLETE"))return Event::CompleteBanner;
    if(cipher==Sid("ENCOUNTER_MISSION_FAILED")||cipher==Sid("ENCOUNTER_MISSION_TIME_EXPIRED"))return Event::FailedBanner;
    return Event::Count;
}
struct Seat { Id handle{},id{},look{}; unsigned generation{}; int dead{-1}; float hp{-1}; };
struct Sample {
    Id tick{},liveSequence{},symbol{},argument{},vmEvent{};
    unsigned scene{};
    Seat player{},partner{};
};
struct Point { Sample first{},last{}; unsigned count{}; };
struct ReturnKey {
    Id token{},ticket{},start{};
    bool operator==(const ReturnKey&)const=default;
};
struct Encounter {
    Id sequence{},ticket{},map{};
    bool joinedGuest{},postFinished{};
    wave_trace::Room creditedRoom{};
    Id creditedAt{};
    std::array<Point,static_cast<unsigned>(Event::Count)> points{};
};
class Journal {
    mutable std::mutex mutex_;
    std::array<Encounter,16> records_{};
    Id count_{};
    std::atomic<Id> active_{},postFlowToken_{},postFlowStart_{};
    static Point& At(Encounter& e,Event kind){return e.points[static_cast<unsigned>(kind)];}
    static void Record(Point& point,const Sample& sample){
        if(!point.count++)point.first=sample;
        point.last=sample;
    }
    static void WriteSeat(std::ostream& out,const Seat& s){
        out<<"{\"handle\":"<<s.handle<<",\"generation\":"<<s.generation<<",\"id\":"<<s.id<<",\"look\":"<<s.look<<",\"hp\":";
        if(s.hp<0)out<<"null";else out<<s.hp;
        out<<",\"life\":\""<<(s.dead<0?"unknown":s.dead?"dead":"alive")<<"\"}";
    }
    static void Write(std::ostream& out,const Sample& s){
        out<<"{\"tick\":"<<s.tick<<",\"liveSequence\":"<<s.liveSequence<<",\"scene\":"<<s.scene
           <<",\"symbol\":"<<s.symbol<<",\"argument\":"<<s.argument<<",\"vmEvent\":"<<s.vmEvent<<",\"physical\":";
        WriteSeat(out,s.player);out<<",\"partner\":";WriteSeat(out,s.partner);out<<'}';
    }
public:
    Id Active()const{return active_.load(std::memory_order_acquire);}
    // A quiet peer can suspend the producer between removal and destruction.
    // Only the latest local record is eligible. The caller also checks that
    // the live flow still owns this attempt (including its offline results).
    bool ScoredReturn(ReturnKey key,Id partner,unsigned generation,Id local,unsigned localGeneration)const{
        if(!key.token||!key.ticket||!key.start||!partner||!generation||!local||!localGeneration||local==partner)return false;
        std::unique_lock guard(mutex_,std::try_to_lock);
        if(!guard||key.token!=count_)return false;
        const auto& e=records_[(count_-1)%records_.size()];
        if(e.ticket!=key.ticket||e.sequence!=key.start||e.postFinished)return false;
        auto point=[&](Event kind)->const Point&{return e.points[static_cast<unsigned>(kind)];};
        for(auto kind:{Event::RunFailed,Event::ObjectiveFailed,Event::FailedBanner,Event::Abandoned,Event::PostFlow})
            if(point(kind).count)return false;
        const auto& score=point(Event::Score).last;
        const auto& hub=point(Event::Hideout).first;
        auto carried=[&](const Seat& s){return s.handle==partner&&s.generation==generation;};
        return score.tick&&score.tick<hub.tick&&score.liveSequence==key.start&&
            (!hub.liveSequence||hub.liveSequence==key.start)&&carried(score.partner)&&carried(hub.partner)&&
            hub.player.handle==local&&hub.player.generation==localGeneration;
    }
    Id ScoreToken(Id sequence)const{
        std::lock_guard guard(mutex_);
        if(!count_)return 0;
        const auto& e=records_[(count_-1)%records_.size()];
        return e.sequence==sequence&&!e.postFinished?count_:0;
    }
    bool AwaitingScore(Id token)const{
        std::lock_guard guard(mutex_);
        if(!token||token!=count_)return false;
        const auto& e=records_[(count_-1)%records_.size()];
        return !e.postFinished&&(e.points[static_cast<unsigned>(Event::RunFailed)].count||
            e.points[static_cast<unsigned>(Event::Complete)].count||e.points[static_cast<unsigned>(Event::ObjectiveFailed)].count);
    }
    Id ClosingStart()const{
        const auto token=Active();
        return token&&postFlowToken_.load(std::memory_order_acquire)==token?postFlowStart_.load():0;
    }
    // The encounter producer is suspended on disconnect. Its last *local*
    // failed result still belongs to this attempt until a new encounter begins.
    bool FailedScoreTicket(Id token,Id ticket,bool scoreStarted)const{
        if(!token||!ticket)return false;
        std::lock_guard guard(mutex_);
        if(token!=count_)return false;
        const auto& saved=records_[(token-1)%records_.size()];
        return saved.ticket==ticket&&saved.points[static_cast<unsigned>(Event::RunFailed)].count&&
               (scoreStarted||saved.points[static_cast<unsigned>(Event::Statistics)].count)&&
               !saved.points[static_cast<unsigned>(Event::PostFlow)].count;
    }
    // A disconnected guest can receive the last local result after Suspend.
    // Anonymous completion then belongs only to the already-held latest failure.
    Id GuestResult(Event kind,Id captured,Id sequence,Id held){
        std::lock_guard guard(mutex_);
        if(!count_||(captured&&captured!=count_))return 0;
        auto& e=records_[(count_-1)%records_.size()];
        if(!e.joinedGuest||(sequence&&sequence!=e.sequence))return 0;
        if(kind==Event::PostFlow){
            if(!captured&&!sequence&&held!=count_)return 0;
            e.postFinished=true;
        }else if(kind!=Event::RunFailed||e.postFinished)return 0;
        return count_;
    }
    Id TicketOf(Id token,bool unfinishedGuest=false)const{
        std::lock_guard guard(mutex_);
        if(!token||token!=count_)return 0;
        const auto& e=records_[(token-1)%records_.size()];
        return unfinishedGuest&&(!e.joinedGuest||e.postFinished)?0:e.ticket;
    }
    void Suspend(){active_.store(0,std::memory_order_release);}
    // Losing the peer suspends recording and clears the network sequence.
    // The last local encounter still identifies the guest awaiting a frame.
    bool UnfinishedGuest(Id ticket,Id sequence,Id map)const{
        std::lock_guard guard(mutex_);
        if(!count_||!ticket||!sequence||!map)return false;
        const auto& e=records_[(count_-1)%records_.size()];
        if(!e.joinedGuest||e.ticket!=ticket||e.sequence!=sequence||e.map!=map||e.postFinished)return false;
        for(unsigned i=0;i<e.points.size();++i)
            if(e.points[i].count&&LocalResult(static_cast<Event>(i)))return false;
        return true;
    }
    void Begin(Id ticket,Id seq,Id map,const Sample& start,bool joinedGuest=false){
        if(!ticket||!seq||!map)return;
        std::lock_guard guard(mutex_);
        if(count_){auto& last=records_[(count_-1)%records_.size()];
            if(last.ticket==ticket&&last.sequence==seq&&last.map==map){active_.store(count_,std::memory_order_release);return;}}
        auto& e=records_[count_++%records_.size()];e={};e.ticket=ticket;e.sequence=seq;e.map=map;e.joinedGuest=joinedGuest;
        Record(At(e,Event::Encounter),start);active_.store(count_,std::memory_order_release);
    }
    // The room can survive a presence gap. A new local attempt gets its own
    // record even if the peer, board sequence and map are all reused.
    bool OpenForBirths(Id sequence,Id sub,Id attempt)const{
        std::lock_guard guard(mutex_);
        if(!count_||active_!=count_||!sequence||!sub||!attempt)return false;
        const auto& e=records_[(count_-1)%records_.size()];
        if(e.ticket!=attempt||e.sequence!=sequence||e.map!=sub||e.postFinished)return false;
        for(auto event:{Event::Credited,Event::Score,Event::RunFailed,Event::ObjectiveFailed,Event::Complete,
                        Event::Abandoned,Event::PostFlow,Event::Retirement,Event::Hideout,Event::Statistics})
            if(e.points[static_cast<unsigned>(event)].count)return false;
        return true;
    }
    Id GuestCredit(wave_trace::Room room)const{
        std::lock_guard guard(mutex_);
        if(!count_||!room.run)return 0;
        const auto& e=records_[(count_-1)%records_.size()];
        return e.creditedRoom==room?e.creditedAt:0;
    }
    void Note(Id token,Event kind,const Sample& s,wave_trace::Room room={}){
        if(!token||kind==Event::Count)return;
        std::lock_guard guard(mutex_);
        if(token!=count_||token!=active_.load())return;
        auto& e=records_[(token-1)%records_.size()];
        const bool returning=At(e,Event::PostFlow).count||At(e,Event::Hideout).count;
        if(s.liveSequence&&s.liveSequence!=e.sequence&&!returning)return;
        if((kind==Event::CompleteBanner||kind==Event::FailedBanner)&&
           returning&&!At(e,Event::FirstReturnBanner).count)
            Record(At(e,Event::FirstReturnBanner),s);
        Record(At(e,kind),s);
        if(kind==Event::Credited&&e.joinedGuest&&!returning&&!e.creditedAt&&s.tick&&
           room.host&&room.guest&&room.host!=room.guest&&room.encounter&&room.run==e.sequence&&s.liveSequence==e.sequence){
            e.creditedRoom=room;e.creditedAt=s.tick;
        }
        if(kind==Event::PostFlow&&(!s.liveSequence||s.liveSequence==e.sequence))e.postFinished=true;
        if(kind==Event::PostFlow&&s.liveSequence==e.sequence){
            postFlowStart_=e.sequence;
            postFlowToken_.store(token,std::memory_order_release);
        }
    }
    std::string Json()const{
        decltype(records_) copy;Id n;
        {std::lock_guard g(mutex_);copy=records_;n=count_;}
        std::ostringstream o;o.imbue(std::locale::classic());o<<"{\"total\":"<<n<<",\"encounters\":[";
        const auto start=n>copy.size()?n-copy.size():0;
        for(Id i=start;i<n;++i){const auto& e=copy[i%copy.size()];if(i!=start)o<<',';
            o<<"{\"sequence\":"<<e.sequence<<",\"attempt\":"<<e.ticket<<",\"map\":"<<e.map<<",\"events\":{";
            bool comma=false;for(unsigned j=0;j<e.points.size();++j){const auto& p=e.points[j];if(!p.count)continue;
                if(comma)o<<',';comma=true;o<<'\"'<<Names[j]<<"\":{\"count\":"<<p.count<<",\"first\":";
                Write(o,p.first);o<<",\"last\":";Write(o,p.last);o<<'}';}
            o<<"}}";
        }
        o<<"]}";return o.str();
    }
};
inline Journal journal;
}
