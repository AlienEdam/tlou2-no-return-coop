#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <compare>
#include <cstdint>
#include <iomanip>
#include <limits>
#include <locale>
#include <map>
#include <mutex>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace standalone::enemy_motion {
using Id=std::uint64_t;
using Point=std::array<float,3>;
struct Room {
    Id hostBoot{},guestBoot{};
    unsigned run{},encounter{};
    auto operator<=>(const Room&)const=default;
    explicit operator bool()const{return hostBoot&&guestBoot&&hostBoot!=guestBoot&&run&&encounter;}
};
struct Actor {
    Room room{};
    Id spawner{},hostId{},guestId{};
    unsigned occurrence{},generation{},kind{};
    bool host{};
    Id bodyAddress{},handle{},rigAddress{},model{},segment{};
    auto operator<=>(const Actor&)const=default;
};
struct Context {
    const char* nav="unobserved";
    const char* writer="unobserved";
    const char* root="unobserved";
    const char* owner="unobserved";
    std::optional<Point> stock,beforeJob;
    Id navFrame{},callerRva{};
};
struct Draw {
    Actor actor{};
    Id frame{},us{};
    std::optional<Point> rig;
    Context context{};
    int wireAgeMs=-1;
    bool visible{},alive{};
    std::optional<Point> body,wire;
};
struct Clock {
    Room room{};
    Id sentUs{},atUs{};
    bool hostReceive{};
    Id segment{};
};
struct Relocation {
    Actor actor{};
    Id frame{},us{};
    const char* cause{};
    const char* nav{};
    Point before{},after{},target{};
    Id navFrame{};
};
inline Id Micros(double ms){
    return std::isfinite(ms)&&ms>0&&ms<1.e14?static_cast<Id>(ms*1000.+.5):0;
}
inline float Distance(const Point& a,const Point& b){
    return std::hypot(a[0]-b[0],a[1]-b[1],a[2]-b[2]);
}
inline const char* Kind(unsigned kind){
    constexpr const char* names[]{"untyped","runner","stalker","clicker","shambler","bloater"};
    return kind<std::size(names)?names[kind]:"untyped";
}
inline void WriteRoom(std::ostream& out,const Room& r){
    out<<r.hostBoot<<','<<r.guestBoot<<','<<r.run<<','<<r.encounter;
}
inline void WritePoint(std::ostream& out,const Point& p){
    out<<'['<<p[0]<<','<<p[1]<<','<<p[2]<<']';
}
struct Batch {
    struct Boundary {Room room;bool opened;Id draws,drops,segment;};
    std::vector<Boundary> boundaries;
    std::vector<Draw> draws;
    std::vector<Clock> clocks;
    std::vector<Relocation> relocations;
    bool Empty()const{return draws.empty()&&clocks.empty()&&relocations.empty()&&boundaries.empty();}
    void Clear(){draws.clear();clocks.clear();relocations.clear();boundaries.clear();}
    std::string Encode(Id seq)const{
        std::ostringstream out;
        out.imbue(std::locale::classic());out.precision(std::numeric_limits<float>::max_digits10);
        std::map<Actor,unsigned> ids;
        std::vector<Actor> actors;
        const auto actorId=[&](const Actor& a){
            const auto [it,added]=ids.try_emplace(a,static_cast<unsigned>(actors.size()));
            if(added)actors.push_back(a);
            return it->second;
        };
        std::map<std::string_view,unsigned> labels;
        std::vector<std::string_view> names;
        const auto label=[&](const char* s){
            const auto [it,added]=labels.try_emplace(s,static_cast<unsigned>(names.size()));
            if(added)names.push_back(s);
            return it->second;
        };
        out<<"{\"v\":1,\"batch\":"<<seq<<",\"draws\":[";
        bool comma=false;
        for(const auto& d:draws){
            if(comma)out<<',';comma=true;
            out<<'['<<actorId(d.actor)<<','<<d.frame<<','<<d.us<<','<<d.alive<<','<<d.visible<<',';
            if(d.rig)WritePoint(out,*d.rig);else out<<"null";
            out<<','<<label(d.context.nav)<<','<<label(d.context.writer)<<','<<label(d.context.root)
               <<','<<label(d.context.owner)<<','<<d.wireAgeMs;
            for(const auto* value:{&d.body,&d.wire,&d.context.stock,&d.context.beforeJob}){
                out<<',';if(*value)WritePoint(out,**value);else out<<"null";
            }
            out<<','<<d.context.navFrame<<','<<d.context.callerRva<<']';
        }
        out<<"],\"relocations\":[";comma=false;
        for(const auto& e:relocations){
            if(comma)out<<',';comma=true;
            out<<'['<<actorId(e.actor)<<','<<e.frame<<','<<e.us<<','<<label(e.cause)<<','<<label(e.nav)<<',';
            WritePoint(out,e.before);out<<',';WritePoint(out,e.after);out<<',';WritePoint(out,e.target);out<<','<<e.navFrame<<']';
        }
        out<<"],\"actors\":[";comma=false;
        for(const auto& a:actors){
            if(comma)out<<',';comma=true;
            out<<'[';WriteRoom(out,a.room);
            out<<','<<a.spawner<<','<<a.occurrence<<','<<a.hostId<<','<<a.guestId<<','<<a.generation
               <<','<<std::quoted(Kind(a.kind))<<','<<a.host<<','<<a.bodyAddress<<','<<a.handle
               <<','<<a.rigAddress<<','<<a.model<<','<<a.segment<<']';
        }
        out<<"],\"labels\":[";comma=false;
        for(auto s:names){if(comma)out<<',';comma=true;out<<std::quoted(s);}
        out<<"],\"clocks\":[";comma=false;
        for(const auto& c:clocks){
            if(comma)out<<',';comma=true;
            out<<'[';WriteRoom(out,c.room);out<<','<<c.sentUs<<','<<c.atUs<<','<<c.hostReceive<<','<<c.segment<<']';
        }
        out<<"],\"rooms\":[";comma=false;
        for(const auto& e:boundaries){
            if(comma)out<<',';comma=true;
            out<<'[';WriteRoom(out,e.room);out<<','<<e.opened<<','<<e.draws<<','<<e.drops<<','<<e.segment<<']';
        }
        out<<"]}\n";return out.str();
    }
};
class Journal {
    std::mutex lock_;
    Room room_{};
    Id roomDraws_{},roomDrops_{},segment_{};
    Batch active_,writing_; // Only the status writer touches writing_ after the swap.
    std::vector<Relocation> detail_;
    std::atomic<Id> observed_{},dropped_{},saved_{},errors_{},batches_{},relocations_{};
    // Backpressure only. Successfully drained batches have no encounter-length limit.
    static constexpr size_t QueueLimit=131072,DetailLimit=4096;
public:
    std::atomic<Id> rosterBusy{},unstableReads{};
    void SetRoom(Room r){
        std::lock_guard g(lock_);
        if(room_==r)return;
        if(room_)active_.boundaries.push_back({room_,false,roomDraws_,roomDrops_,segment_});
        room_=r;roomDraws_=roomDrops_=0;
        if(room_)active_.boundaries.push_back({room_,true,0,0,++segment_});
    }
    Room CurrentRoom(){std::lock_guard g(lock_);return room_;}
    void Timing(bool hostReceive,double echo,double arrival){
        const auto sent=Micros(echo),at=Micros(arrival);
        if(!sent||!at)return;
        std::lock_guard g(lock_);
        if(!room_)return;
        if(active_.clocks.size()>=QueueLimit){++dropped_;return;}
        active_.clocks.push_back({room_,sent,at,hostReceive,segment_});
    }
    void Observe(const Draw& d){
        if(!d.actor.room||!d.frame||!d.us||!d.actor.generation||!d.actor.spawner)return;
        std::lock_guard g(lock_);
        if(d.actor.room!=room_)return;
        ++observed_;++roomDraws_;
        if(active_.draws.size()>=QueueLimit){++dropped_;++roomDrops_;return;}
        active_.draws.emplace_back(d).actor.segment=segment_;
    }
    void Relocated(const Relocation& e){
        if(!e.actor.room||!e.actor.generation)return;
        std::lock_guard g(lock_);
        if(e.actor.room!=room_)return;
        ++relocations_;
        if(detail_.size()<DetailLimit)detail_.push_back(e);
        if(active_.relocations.size()>=QueueLimit){++dropped_;return;}
        active_.relocations.emplace_back(e).actor.segment=segment_;
    }
    template<class Sink> void Drain(Sink sink){
        if(writing_.Empty()){
            std::lock_guard g(lock_);
            if(active_.Empty())return;
            std::swap(writing_,active_);
        }
        if(!sink(writing_.Encode(batches_.load()+1))){++errors_;return;}
        saved_+=writing_.draws.size();++batches_;writing_.Clear();
    }
    std::string Status(){
        std::vector<Relocation> detail;
        Id count;
        {std::lock_guard g(lock_);detail=detail_;count=relocations_.load();}
        std::ostringstream out;out.imbue(std::locale::classic());
        out<<"{\"sampleEveryFrames\":1,\"observations\":"<<observed_<<",\"savedDraws\":"<<saved_
           <<",\"batches\":"<<batches_<<",\"queueDrops\":"<<dropped_<<",\"writeFailures\":"<<errors_
           <<",\"busyRosterReads\":"<<rosterBusy<<",\"unstableDrawReads\":"<<unstableReads
           <<",\"relocationCount\":"<<count<<",\"additionalRelocationsInMotionFile\":"<<count-detail.size()
           <<",\"relocations\":[";
        bool comma=false;
        for(const auto& e:detail){
            if(comma)out<<',';comma=true;
            out<<"{\"room\":[";WriteRoom(out,e.actor.room);
            out<<"],\"spawner\":"<<e.actor.spawner<<",\"occurrence\":"<<e.actor.occurrence
               <<",\"hostId\":"<<e.actor.hostId<<",\"guestId\":"<<e.actor.guestId<<",\"generation\":"<<e.actor.generation
               <<",\"archetype\":"<<std::quoted(Kind(e.actor.kind))<<",\"frame\":"<<e.frame<<",\"us\":"<<e.us
               <<",\"cause\":"<<std::quoted(e.cause)<<",\"navigation\":"<<std::quoted(e.nav)<<",\"navigationFrame\":"<<e.navFrame
               <<",\"bodyGapBeforeM\":"<<Distance(e.before,e.target)<<",\"bodyGapAfterM\":"<<Distance(e.after,e.target)<<'}';
        }
        out<<"]}";return out.str();
    }
};
inline Journal journal;
inline Actor GuestActor(Id spawner,unsigned occurrence,Id host,Id guest,unsigned generation,unsigned kind){
    return {journal.CurrentRoom(),spawner,host,guest,occurrence,generation,kind,false};
}
}
