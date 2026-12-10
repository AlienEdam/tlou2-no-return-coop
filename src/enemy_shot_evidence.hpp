#pragma once
#include <array>
#include <cstdint>
#include <iomanip>
#include <map>
#include <sstream>
#include <string_view>

namespace standalone::enemy_shots {
using Id=std::uint64_t;
// These are results of predicates the replay already evaluates, in its original order.
enum class Gate { None, Authority, Shooter, ShooterType, Map, Generation, SeatBinding, Partner,
                  Gun, GunMethod, WeaponId, Settings, HeldChanged, ExpectedWeapon, LocalAction,
                  PairedAction, SeatTarget, Parameters, ReplayContext, ParameterCopy, Emitter, Release, Velocity, Capability, Queue, SourceHandle, ShotFields, ProjectileMethod,
                  RosterKey, Room, Pair, LocalDead, PeerDead, Friendly, Slot, MapScope, LocalId, RemoteId,
                  Spawner, Occurrence, Book, NativeLife };
inline constexpr const char* Name(Gate gate){
    constexpr const char* names[]{"none","authority","shooter","shooter class","map","generation","seat binding",
        "partner ownership","gun","gun method","gun weapon id","gun settings","held weapon changed",
        "held versus expected weapon","local melee animation","paired animation","seat target","gun parameters",
        "replay context","stock parameter copy","held versus emitting object","release transform","launch velocity",
        "launch capability","publication queue","emitting handle","shot fields","native projectile method",
        "map: no roster key","map: run or encounter","map: roster unpaired","map: local death","map: peer death",
        "map: friendly","map: playback slot unavailable","map: scope","map: local actor","map: peer actor",
        "map: spawner","map: occurrence","map: roster book","native shooter life"};
    return names[static_cast<unsigned>(gate)];
}
struct ShotService {
    Id token{},accepted{},senderAge{},head{},place{},first{},last{},attempts{};
    Gate failed{};
};
struct QueueBlocker {Id serial{},token{};Gate failure{};};
// Access is serialized by Journal. A token belongs to exactly one full-key row, even after wrap.
class ServiceHistory {
    struct Row {
        std::array<Id,8> target{};
        Id serial{},weapon{},player{};
        ShotService service{};
        Id terminalAge{};QueueBlocker blocker{};
        const char* terminal{};
        unsigned nativeCalls{};
    };
    std::array<Row,256> rows_{};
    Id count_{};
    std::map<std::string_view,Id> predicates_,outcomes_;
    Row* Find(Id token){
        if(!token)return nullptr;
        auto& row=rows_[(token-1)%rows_.size()];
        return row.service.token==token?&row:nullptr;
    }
public:
    void Accept(ShotService& service,const std::array<Id,8>& target,Id serial,Id weapon,Id player){
        service.token=++count_;
        rows_[(count_-1)%rows_.size()]={target,serial,weapon,player,service};
    }
    void Update(const ShotService& service){
        if(auto* row=Find(service.token))row->service=service;
    }
    void Failed(Id token,Gate failure){
        if(auto* row=Find(token);row&&failure!=Gate::None&&row->service.failed==Gate::None){
            row->service.failed=failure;++predicates_[Name(failure)];
        }
    }
    void Finish(Id token,Id age,const char* reason,unsigned calls,QueueBlocker blocker={}){
        if(auto* row=Find(token)){
            if(row->terminal)return;
            row->terminal=reason;row->terminalAge=age;row->nativeCalls=calls;
            row->blocker=blocker;
            ++outcomes_[reason];
        }
    }
    void Write(std::ostream& out)const{
        const Id begin=count_>rows_.size()?count_-rows_.size():0;
        out<<",\"shotService\":{\"dropped\":"<<begin<<",\"rows\":[";
        for(Id i=begin;i<count_;++i){
            const auto& row=rows_[i%rows_.size()];const auto& s=row.service;
            if(i!=begin)out<<',';
            out<<"{\"target\":[";
            for(unsigned j=0;j<row.target.size();++j){if(j)out<<',';out<<row.target[j];}
            out<<"],\"shot\":"<<row.serial<<",\"weapon\":"<<row.weapon<<",\"targetPlayer\":"<<row.player
               <<",\"acceptedTick\":"<<s.accepted<<",\"senderAgeMs\":"<<s.senderAge
               <<",\"headAtAcceptance\":"<<s.head<<",\"queuePlace\":"<<s.place<<",\"serviceAttempts\":"<<s.attempts
               <<",\"firstServiceTick\":";if(s.attempts)out<<s.first;else out<<"null";
            out<<",\"lastServiceTick\":";if(s.attempts)out<<s.last;else out<<"null";
            out<<",\"firstFailedPredicate\":";if(s.failed!=Gate::None)out<<std::quoted(Name(s.failed));else out<<"null";
            out<<",\"terminalAgeMs\":";if(row.terminal)out<<row.terminalAge;else out<<"null";
            out<<",\"terminalReason\":";if(row.terminal)out<<std::quoted(row.terminal);else out<<"null";
            out<<",\"serviceState\":"<<std::quoted(s.attempts?"attempted":row.blocker.serial?"never-front":row.terminal?"no-service":"pending")
               <<",\"blockedByHead\":"<<row.blocker.serial<<",\"blockingPredicate\":";
            auto blockingGate=row.blocker.failure;
            if(row.blocker.token){
                const auto& head=rows_[(row.blocker.token-1)%rows_.size()];
                if(head.service.token==row.blocker.token)blockingGate=head.service.failed;
            }
            if(blockingGate!=Gate::None)out<<std::quoted(Name(blockingGate));else out<<"null";
            out<<",\"nativeCalls\":"<<row.nativeCalls<<'}';
        }
        const auto totals=[&](const auto& counts){
            bool comma=false;out<<'{';
            for(auto [reason,n]:counts){if(comma)out<<',';comma=true;out<<std::quoted(reason)<<':'<<n;}
            out<<'}';
        };
        out<<"],\"firstFailureTotals\":";totals(predicates_);
        out<<",\"terminalTotals\":";totals(outcomes_);out<<'}';
    }
};
}
