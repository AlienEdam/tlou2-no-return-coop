#pragma once
#include "awareness_state.hpp"
#include "enemy_wound_fiber.hpp"
#include "enemy_shot_evidence.hpp"
#include <deque>
#include <map>
#include <memory>
#include <iomanip>
#include <sstream>

namespace standalone::enemy_shots {
using Id=std::uint64_t;
using Binding=r20_awareness::Binding;
using Target=r20_awareness::Target;
using Link=nr_enemy::Link;
using Vec=std::array<float,3>;
enum class Player : unsigned { Host, Guest, World };
struct Launch {
    Vec position{},velocity{};std::array<float,4> rotation{};float scale{};
    bool Valid()const{
        const auto bounded=[](const auto& v,float limit){
            return std::all_of(v.begin(),v.end(),[&](float x){return std::isfinite(x)&&std::abs(x)<=limit;});
        };
        float speed2{},length2{};
        for(float v:velocity)speed2+=v*v;
        for(float q:rotation)length2+=q*q;
        return bounded(position,100000.f)&&bounded(velocity,20000.f)&&speed2>.0001f&&
            bounded(rotation,1.01f)&&std::abs(length2-1.f)<.02f&&std::isfinite(scale)&&scale>=0&&scale<=10000.f;
    }
};
struct Shot {
    Id weapon{};
    Player player{Player::World};
    Vec aim{},anchor{},direction{};
    bool hasAim{},hasAnchor{},hasDirection{},trackTarget{};
    std::array<std::uint32_t,2> counts{};
    std::array<float,7> tuning{};
    std::uint32_t flags{};
    std::optional<Launch> launch{};
    bool Valid()const{
        const auto finite=[](const auto& values){
            return std::all_of(values.begin(),values.end(),[](float v){return std::isfinite(v)&&std::abs(v)<=1000000.f;});
        };
        return (!launch||launch->Valid())&&weapon&&player<=Player::World&&finite(aim)&&finite(anchor)&&finite(direction)&&finite(tuning)&&
            (!hasAnchor||(player==Player::Guest&&hasAim))&&(!trackTarget||player!=Player::World)&&
            (hasAim||aim==Vec{})&&(hasAnchor||anchor==Vec{})&&(hasDirection||direction==Vec{})&&!(flags&0xfffe0000u);
    }
};
inline Vec Aim(const Shot& shot,const std::optional<Vec>& here,float& moved){
    moved=0;
    if(!shot.hasAim||shot.player!=Player::Guest||!shot.hasAnchor||!here||(!shot.anchor[0]&&!shot.anchor[2]))return shot.aim;
    Vec adjusted{};float distance2{};
    for(unsigned i=0;i<3;++i){const float delta=(*here)[i]-shot.anchor[i];distance2+=delta*delta;adjusted[i]=shot.aim[i]+delta;}
    if(!std::isfinite(distance2)||distance2>=16.f)return shot.aim;
    moved=std::sqrt(distance2);return adjusted;
}
struct Note {
    Link link{};Target enemy{};Id shot{},weapon{},order{};
    Player player{};const char* action{};float moved{};bool emitted{};unsigned nativeCalls{};Gate firstHostGate{},launchGate{};std::optional<Launch> launch{};
    Id contact{};int hpBefore{-1},hpAfter{-1};
    Id emittedAt{};unsigned book{},generation{};
};
class Journal {
    std::mutex mutex_;std::array<Note,160> rows_{};Id count_{};
    using Key=std::array<Id,9>;
    std::map<Key,std::map<std::string_view,Id>> byTarget_;
    Id uncounted_{};
    std::map<Id,std::map<std::string_view,Id>> items_;
    ServiceHistory service_;
public:
    void HostEmission(Note note,Id now,unsigned book,unsigned generation){
        note.emittedAt=now;note.book=book;note.generation=generation;
        Add(note);
    }
    void Accept(ShotService& s,const Link& l,const Target& t,Id serial,const Shot& shot){
        std::lock_guard lock(mutex_);
        service_.Accept(s,{l.hostBoot,l.joinBoot,l.run,l.encounter,t.spawner,t.ordinal,t.hostId,t.guestId},
                        serial,shot.weapon,static_cast<Id>(shot.player));
    }
    void Update(const ShotService& s){std::lock_guard lock(mutex_);service_.Update(s);}
    void Failed(Id token,Gate gate){std::lock_guard lock(mutex_);service_.Failed(token,gate);}
    void Finish(Id token,Id age,const char* reason,unsigned calls=0,QueueBlocker blocker={}){
        std::lock_guard lock(mutex_);service_.Finish(token,age,reason,calls,blocker);
    }
    void CountItem(Id weapon,std::string_view result){
        std::lock_guard lock(mutex_);
        if(weapon&&(items_.size()<256||items_.contains(weapon)))++items_[weapon][result];
    }
    void Add(Note r){
        std::lock_guard lock(mutex_);r.order=++count_;rows_[(count_-1)%rows_.size()]=r;
        if(r.link.host&&r.weapon&&(r.launch||std::string_view(r.action)=="host-fired-without-relay")&&
           (std::string_view(r.action)=="host-emitted"||std::string_view(r.action)=="host-unpublished"||
            std::string_view(r.action)=="host-fired-without-relay")&&(items_.size()<256||items_.contains(r.weapon)))
            ++items_[r.weapon]["seen"];
        const Key key{r.link.hostBoot,r.link.joinBoot,r.link.run,r.link.encounter,r.enemy.spawner,
                      r.enemy.ordinal,r.enemy.hostId,r.enemy.guestId,static_cast<Id>(r.player)};
        if(byTarget_.size()<4096||byTarget_.contains(key))++byTarget_[key][r.action];
        else ++uncounted_;
    }
    std::string Json(){
        std::array<Note,160> copy;Id end{};
        decltype(items_) items;decltype(byTarget_) totals;Id lost{};
        const auto service=std::make_unique<ServiceHistory>();
        {std::lock_guard lock(mutex_);copy=rows_;end=count_;totals=byTarget_;items=items_;lost=uncounted_;*service=service_;}
        const Id begin=end>copy.size()?end-copy.size():0;
        std::ostringstream out;out<<"{\"total\":"<<end<<",\"events\":[";
        for(auto i=begin;i<end;++i){
            const auto& r=copy[i%copy.size()];if(i!=begin)out<<',';
            out<<"{\"order\":"<<r.order<<",\"hostBoot\":"<<r.link.hostBoot<<",\"guestBoot\":"<<r.link.joinBoot
               <<",\"run\":"<<r.link.run<<",\"encounter\":"<<r.link.encounter<<",\"spawner\":"<<r.enemy.spawner
               <<",\"occurrence\":"<<r.enemy.ordinal<<",\"hostId\":"<<r.enemy.hostId<<",\"guestId\":"<<r.enemy.guestId
               <<",\"shot\":"<<r.shot<<",\"weapon\":"<<r.weapon<<",\"targetPlayer\":"<<static_cast<unsigned>(r.player)
               <<",\"event\":\""<<r.action<<"\",\"aimMovedM\":"<<r.moved<<",\"emitted\":"<<(r.emitted?"true":"false")<<",\"nativeCalls\":"<<r.nativeCalls
               <<",\"firstHostPredicate\":"<<std::quoted(Name(r.firstHostGate))<<",\"launchPredicate\":"<<std::quoted(Name(r.launchGate));
            if(r.emittedAt)out<<",\"emittedAt\":"<<r.emittedAt<<",\"book\":"<<r.book<<",\"generation\":"<<r.generation;
            if(r.contact)out<<",\"physicalContact\":"<<r.contact<<",\"hpBefore\":"<<r.hpBefore<<",\"hpAfter\":"<<r.hpAfter;
            if(r.launch){
                const auto array=[&](const auto& v){out<<'[';bool sep=false;for(float x:v){if(sep)out<<',';out<<x;sep=true;}out<<']';};
                out<<",\"releasePosition\":";array(r.launch->position);out<<",\"releaseRotation\":";array(r.launch->rotation);
                out<<",\"launchVelocity\":";array(r.launch->velocity);
            }
            out<<'}';
        }
        out<<"],\"uncounted\":"<<lost<<",\"byTarget\":[";bool comma=false;
        for(const auto& [k,events]:totals){
            if(comma)out<<',';comma=true;out<<"{\"target\":[";
            for(unsigned i=0;i<8;++i){if(i)out<<',';out<<k[i];}
            out<<"],\"targetPlayer\":"<<k[8]<<",\"events\":{";bool next=false;
            for(const auto& [name,n]:events){if(next)out<<',';next=true;out<<std::quoted(name)<<':'<<n;}
            out<<"}}";
        }
        out<<']';
        out<<",\"byItem\":[";comma=false;
        for(const auto& [id,events]:items){
            if(comma)out<<',';comma=true;out<<"{\"weapon\":"<<id<<",\"counts\":{";
            bool sep=false;for(const auto& [name,n]:events){if(sep)out<<',';sep=true;out<<std::quoted(name)<<':'<<n;}out<<"}}";
        }
        out<<']';service->Write(out);
        out<<'}';return out.str();
    }
};
inline Journal journal;
// Only a collision inside the exact emitter call has a proven serial. Delayed
// retail contacts retain their own hit ID when the engine exposes no parent.
struct ContactContext {Id scope{},shooter{},weapon{},serial{};};
inline enemy_wound_fiber::Slot<ContactContext> contactSource;
using Ticket=r20_awareness::ShotTicket;
struct Event {Id serial{},at{};Binding binding{};Ticket proof{};Shot shot{};ShotService service{};QueueBlocker blocker{};};
inline Gate RosterGate(const nr_enemy::View& v,const Link& l){
    if(!v.key)return Gate::RosterKey;
    if(v.key.run!=l.run||v.key.encounter!=l.encounter)return Gate::Room;
    if(!v.paired||!v.peerId||v.key.occurrence>=r20_awareness::Capacity)return Gate::Pair;
    if(!v.alive||v.killed||v.guestDeathReported)return Gate::LocalDead;
    if(!v.peerAlive||v.peerKilled)return Gate::PeerDead;
    return v.friendly?Gate::Friendly:Gate::None;
}
template<class Alive>
inline Gate ShooterLife(const nr_enemy::View& view,const Link& link,bool checkNative,Alive alive){
    const auto roster=RosterGate(view,link);
    if(roster!=Gate::None)return roster;
    return !checkNative||alive()?Gate::None:Gate::NativeLife;
}
template<class Mapping>
inline Gate MapGate(const Mapping* map,const nr_enemy::View& view,Id scope,unsigned generation,bool rosterOnly){
    if(!map)return rosterOnly?Gate::None:Gate::Slot;
    if(map->scope!=scope)return Gate::MapScope;
    if(map->id!=view.key.id)return Gate::LocalId;
    if(map->peerId!=view.peerId)return Gate::RemoteId;
    if(map->spawner!=view.key.spawner)return Gate::Spawner;
    if(map->occurrence!=view.key.occurrence)return Gate::Occurrence;
    return map->generation==generation?Gate::None:Gate::Generation;
}
inline Gate ReplayBinding(const Binding& current,Id currentScope,Id held,const Event& expected,Id scope){
    if(current!=expected.binding){
        const auto& target=expected.binding.target;
        if(current.book!=expected.binding.book)return Gate::Book;
        if(current.target.spawner!=target.spawner)return Gate::Spawner;
        if(current.target.ordinal!=target.ordinal)return Gate::Occurrence;
        if(current.target.guestId!=target.guestId)return Gate::LocalId;
        if(current.target.hostId!=target.hostId)return Gate::RemoteId;
        if(current.npc!=expected.binding.npc)return Gate::Generation;
        return Gate::SeatBinding;
    }
    if(currentScope!=scope)return Gate::Authority;
    return held==expected.shot.weapon?Gate::None:Gate::ExpectedWeapon;
}
inline constexpr Id LifeMs=1500,RetryMs=65;
inline constexpr unsigned Header=40,Body=130,LaunchBytes=44,Mac=32;
inline bool Marker(std::span<const std::uint8_t> data){return data.size()>=4&&std::memcmp(data.data(),"NES1",4)==0;}
inline void Write(nr_enemy::pose::Out& out,const Event& e,Id age){
    const auto& target=e.binding.target;const auto& s=e.shot;
    out.Put(target.spawner,8);out.Put(target.ordinal,2);out.Put(target.hostId,8);out.Put(target.guestId,8);
    out.Put(e.proof.origin,8);out.Put(e.proof.ticket,8);out.Put(age,2);out.Put(s.weapon,8);out.Put(static_cast<unsigned>(s.player),1);
    out.Put(unsigned(s.hasAim)|(unsigned(s.hasAnchor)<<1)|(unsigned(s.hasDirection)<<2)|(unsigned(s.trackTarget)<<3),1);
    for(const auto& vec:{s.aim,s.anchor,s.direction})for(float v:vec)out.F32(v);
    for(auto v:s.counts)out.Put(v,4);
    for(float v:s.tuning)out.F32(v);
    out.Put(s.flags,4);
    if(s.launch){
        for(float v:s.launch->position)out.F32(v);
        for(float v:s.launch->rotation)out.F32(v);
        for(float v:s.launch->velocity)out.F32(v);
        out.F32(s.launch->scale);
    }
}
inline bool Read(nr_enemy::pose::In& in,Event& e,Id now,bool launch=false){
    auto& t=e.binding.target;auto& s=e.shot;
    t.spawner=in.Get(8);t.ordinal=static_cast<std::uint16_t>(in.Get(2));t.hostId=in.Get(8);t.guestId=in.Get(8);
    e.proof={in.Get(8),in.Get(8)};const auto age=in.Get(2);if(age>=LifeMs||age>=now)return false;e.at=now-age;
    s.weapon=in.Get(8);s.player=static_cast<Player>(in.Get(1));const auto bits=in.Get(1);
    s.hasAim=(bits&1)!=0;s.hasAnchor=(bits&2)!=0;s.hasDirection=(bits&4)!=0;s.trackTarget=(bits&8)!=0;
    for(auto* vec:{&s.aim,&s.anchor,&s.direction})for(auto& v:*vec)v=in.F32();
    for(auto& v:s.counts)v=static_cast<std::uint32_t>(in.Get(4));
    for(auto& v:s.tuning)v=in.F32();
    s.flags=static_cast<std::uint32_t>(in.Get(4));
    if(launch){
        auto& v=s.launch.emplace();
        for(auto& x:v.position)x=in.F32();
        for(auto& x:v.rotation)x=in.F32();
        for(auto& x:v.velocity)x=in.F32();
        v.scale=in.F32();
    }
    return bits<16&&t&&e.proof.origin&&e.proof.ticket&&s.Valid()&&in.ok;
}
class Channel {
    Journal& evidence_;
    std::mutex mutex_;Link route_{};Id scope_{},next_{},accepted_{},ack_{},lastSent_{};
    std::deque<Event> pending_;
    bool Select(const Link& link,Id scope,Id now){
        if(!scope||scope<scope_||!link.Fresh(now))return false;
        if(scope!=scope_){
            if(!route_.host)for(const auto& e:pending_)
                evidence_.Finish(e.service.token,LocalObservationAge(now,e.at),"scope changed");
            route_=link;scope_=scope;pending_.clear();accepted_=ack_=lastSent_=0;
        }
        return route_.Same(link)&&route_.host==link.host;
    }
    // Sender ages can differ. A follower's deadline can pass while its head is still eligible.
    // Inspect the bounded queue only when the head leaves. Preserve the first blocker across promotions.
    void LeavingHead(Id now){
        const auto& head=pending_.front();
        for(size_t i=1;i<pending_.size();++i){
            auto& e=pending_[i];
            if(!e.blocker.serial&&LocalObservationAge(now,e.at)>=LifeMs)
                e.blocker={head.serial,head.service.token,head.service.failed};
        }
    }
    void Expire(const Link& l,Id now){
        if(!l.host&&!pending_.empty()&&LocalObservationAge(now,pending_.front().at)>=LifeMs)LeavingHead(now);
        while(!pending_.empty()&&LocalObservationAge(now,pending_.front().at)>=LifeMs){
            const auto& e=pending_.front();
            if(e.shot.launch)evidence_.CountItem(e.shot.weapon,"expired");
            if(!l.host)evidence_.Finish(e.service.token,LocalObservationAge(now,e.at),"shot-expired",0,e.blocker);
            evidence_.Add({l,e.binding.target,e.serial,e.shot.weapon,0,e.shot.player,"shot-expired"});
            pending_.pop_front();lastSent_=0;
        }
    }
public:
    explicit Channel(Journal& evidence=journal):evidence_(evidence){}
    Id Publish(const Link& l,Id scope,Id now,const Binding& b,const Shot& s,Ticket proof={},bool launchCap=false){
        if((s.launch&&!launchCap)||!l.host||!b.Valid(true)||!s.Valid())return 0;
        std::lock_guard lock(mutex_);if(!Select(l,scope,now))return 0;Expire(l,now);
        if(pending_.size()>=128||next_==UINT64_MAX)return 0;
        pending_.push_back({++next_,now,b,proof,s});return next_;
    }
    template<class Sign,class Tx,class Lookup> void Send(const Link& l,Id scope,Id now,Sign sign,Tx tx,Lookup lookup){
        Event e{};Id serial{},age{};
        {
            std::lock_guard lock(mutex_);if(!Select(l,scope,now))return;Expire(l,now);
            if(l.host){
                if(pending_.empty()||(lastSent_&&LocalObservationAge(now,lastSent_)<RetryMs))return;
                auto& first=pending_.front();if(!first.proof.ticket)first.proof=lookup(first.binding);
                if(!first.proof.ticket)return;
                lastSent_=now;e=first;serial=e.serial;age=LocalObservationAge(now,e.at);
            }else{serial=std::exchange(ack_,0);if(!serial)return;}
        }
        nr_enemy::pose::Out out;out.Put(0x3153454e,4);out.Put(e.shot.launch?2:1,1);out.Put(l.host,1);out.Put(0,2);
        out.Put(l.hostBoot,8);out.Put(l.joinBoot,8);out.Put(l.run,4);out.Put(l.encounter,4);out.Put(serial,8);
        if(l.host)Write(out,e,age);
        auto mac=sign(std::span<const std::uint8_t>(out.bytes));out.bytes.insert(out.bytes.end(),mac.begin(),mac.end());
        tx(std::span<const std::uint8_t>(out.bytes));
    }
    template<class Verify,class Lookup> bool Receive(std::span<const std::uint8_t> data,const Link& l,Id scope,Id now,Verify verify,Lookup lookup,bool launchCap=false){
        if(!Marker(data))return false;
        const bool launch=data.size()>4&&data[4]==2;
        if((launch&&(l.host||!launchCap))||!l.Fresh(now)||data.size()!=Header+Mac+(l.host?0:Body)+(launch?LaunchBytes:0))return true;
        const auto payload=data.first(data.size()-Mac);
        if(!verify(payload,data.last(Mac)))return true;
        nr_enemy::pose::In in{payload};in.Get(4);
        if(in.Get(1)!=(launch?2u:1u)||in.Get(1)!=unsigned(!l.host)||in.Get(2)||in.Get(8)!=l.hostBoot||in.Get(8)!=l.joinBoot||
           in.Get(4)!=l.run||in.Get(4)!=l.encounter)return true;
        Event e;e.serial=in.Get(8);if(!e.serial||(!l.host&&!Read(in,e,now,launch))||!in.ok||in.at!=payload.size())return true;
        std::lock_guard lock(mutex_);if(!Select(l,scope,now))return true;Expire(l,now);
        if(l.host){
            if(!pending_.empty()&&pending_.front().serial==e.serial){pending_.pop_front();lastSent_=0;}
        }else if(e.serial==accepted_){
            ack_=e.serial;if(launch)evidence_.CountItem(e.shot.weapon,"duplicate packet");
        }
        else if(e.serial>accepted_&&pending_.size()<128){
            const auto local=lookup(e.binding.target,e.proof);
            if(!local||!local->Valid(false)||local->target!=e.binding.target)return true;
            e.binding=*local;
            if(launch)evidence_.CountItem(e.shot.weapon,"received");
            e.service={0,now,LocalObservationAge(now,e.at),pending_.empty()?e.serial:pending_.front().serial,pending_.size()+1};
            evidence_.Accept(e.service,l,e.binding.target,e.serial,e.shot);
            pending_.push_back(e);ack_=accepted_=e.serial;
            evidence_.Add({l,e.binding.target,e.serial,e.shot.weapon,0,e.shot.player,"guest-received",0,false,0,Gate::None,Gate::None,e.shot.launch});
        }
        return true;
    }
    std::optional<Event> Front(const Link& l,Id scope,Id now){
        std::lock_guard lock(mutex_);if(l.host||!Select(l,scope,now))return {};Expire(l,now);
        if(pending_.empty())return {};
        auto& e=pending_.front();auto& s=e.service;
        if(!s.attempts)s.first=now;
        ++s.attempts;s.last=now;evidence_.Update(s);return e;
    }
    void Failed(const Event& attempt,Gate gate){
        std::lock_guard lock(mutex_);
        if(!pending_.empty()&&pending_.front().service.token==attempt.service.token){
            auto& service=pending_.front().service;
            if(service.failed!=Gate::None)return;
            service.failed=gate;
            if(attempt.shot.launch)evidence_.CountItem(attempt.shot.weapon,Name(gate));
        }
        // Authenticated intake can expire this token while the service thread evaluates stock.
        evidence_.Failed(attempt.service.token,gate);
    }
    bool Consume(const Link& l,Id scope,Id serial,Id now,const char* reason="consumed"){
        std::lock_guard lock(mutex_);if(l.host||!Select(l,scope,now))return false;Expire(l,now);
        if(pending_.empty()||pending_.front().serial!=serial)return false;
        LeavingHead(now);
        const auto& e=pending_.front();
        if(reason)evidence_.Finish(e.service.token,LocalObservationAge(now,e.at),reason);
        pending_.pop_front();return true;
    }
};
inline Channel channel;
}
