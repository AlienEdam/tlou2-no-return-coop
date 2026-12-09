#pragma once
#include "hit_types.hpp"
#include <algorithm>
#include <mutex>
#include <vector>

namespace standalone::hits {
// Only the hit service can create this witness, after an authenticated measured
// hit lost its original binding before entering stock damage.
struct RelocatedLethal {
    Scope scope{};Target target{};Stamp original{};
    Time serial{},received{};float before{};
    Event contact{};
    bool operator==(const RelocatedLethal& s)const{
        return scope==s.scope&&target==s.target&&original==s.original&&serial==s.serial&&received==s.received;
    }
    bool Changed(const Stamp& current)const{
        return original&&current&&original.book==current.book&&original.generation==current.generation&&
               original!=current;
    }
    bool SameLife(const nr_enemy::View& row)const{
        return row.key&&row.key.run==scope.run&&row.key.encounter==scope.encounter&&row.key.book==original.book&&
               row.key.spawner==target.spawner&&row.key.occurrence==target.occurrence&&row.key.id==target.hostId&&
               row.paired&&row.peerId==target.guestId&&!row.friendly&&row.alive&&!row.killed&&
               row.observedHostGeneration==original.generation;
    }
    bool CanSettle(const nr_enemy::View& row,const Stamp& current,float hp,bool pairReady)const{
        return SameLife(row)&&Changed(current)&&pairReady&&row.reportedShot==serial&&
               std::isfinite(hp)&&hp>0&&hp<=before;
    }
    template<class Book> bool Credit(Book& book,const nr_enemy::View& row,const Stamp& current,
                                     float hp,bool pairReady,Time now)const{
        return CanSettle(row,current,hp,pairReady)&&book.NotePlayerLethal(row,scope.hostBoot,scope.guestBoot,target.guestId,
            {serial,received,current.generation,true,false,true},now);
    }
};
class RelocatedShots {
    std::mutex lock_;
    std::vector<RelocatedLethal> pending_;
    std::size_t cursor_{};
public:
    void Remember(const Event& e,const Progress& progress,const nr_enemy::View& row,const Stamp& fresh){
        if(progress.issued||!TerminalImpact(e)||!Valid(e)||!progress.service.received)return;
        RelocatedLethal shot{e.scope,e.target,progress.victim,e.serial,progress.service.received,e.health.before,e};
        if(!shot.Changed(fresh)||!shot.SameLife(row))return;
        std::lock_guard g(lock_);
        std::erase_if(pending_,[&](const auto& p){return p.scope!=e.scope;});
        if(pending_.size()<encounter_join::MaxEnemies&&std::find(pending_.begin(),pending_.end(),shot)==pending_.end())
            pending_.push_back(shot);
    }
    std::optional<RelocatedLethal> Next(const Scope& scope){
        std::lock_guard g(lock_);
        std::erase_if(pending_,[&](const auto& p){return p.scope!=scope;});
        if(pending_.empty())return {};
        return pending_[cursor_++%pending_.size()];
    }
    void Finish(const RelocatedLethal& shot){std::lock_guard g(lock_);std::erase(pending_,shot);}
};
}
