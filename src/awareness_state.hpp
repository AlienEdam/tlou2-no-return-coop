#pragma once
#include "lib/enemy/types.hpp"
#include "lib/enemy/pose_wire.hpp"
#include "enemy_awareness.hpp"
#include <limits>
#include <mutex>
#include <optional>

namespace standalone::r20_awareness {
using Id=std::uint64_t;
inline constexpr Id HeartbeatMs=180,LifetimeMs=750;
inline constexpr unsigned Capacity=128;
enum class Stun : std::uint8_t { Unknown, Clear, Active };
// Legacy guests issue plain tickets. Echoing the capability in a ticket preserves
// the original request, reply and shot receipts when either endpoint is older.
inline constexpr Id StunTicketBit=Id{1}<<63;
inline constexpr unsigned StunShift=14;
static_assert(LifetimeMs<(1u<<StunShift));
struct State {
    bool engaged{};Id expiresAt{},revision{},origin{},sightRevision{};enemy_awareness::Sight sight{};Id weapon{};
    Stun stun{Stun::Unknown};
    bool GuestExposed(bool ordinary)const{
        // The ordinary guest loses a stock stealth opportunity only after P1 confirms P2 was fully spotted.
        return engaged&&(!ordinary||(sightRevision&&sight.player[1]==2));
    }
};
struct Target {
    Id spawner{},hostId{},guestId{};
    std::uint16_t ordinal{};
    bool operator==(const Target&)const=default;
    explicit operator bool()const{return spawner&&hostId&&guestId&&ordinal<Capacity;}
};
struct Owner {
    Id id{};std::uintptr_t slot{};std::uint32_t generation{};
    bool operator==(const Owner&)const=default;
    explicit operator bool()const{return id&&slot&&generation;}
};
template<class Actor> Owner Identity(const Actor& a){return {a.id,a.handle.slot,a.handle.generation};}
// All three canonical handles are local to this endpoint. Only a fresh per-binding
// ticket crosses the network. Host and guest native generation numbers can differ.
struct Binding {
    Target target{};std::uint32_t book{};Owner npc{},seat0{},seat1{};
    bool operator==(const Binding&)const=default;
    bool Valid(bool host)const{
        return target&&book&&npc&&seat0&&seat1&&npc.id==(host?target.hostId:target.guestId)&&
            npc.id!=seat0.id&&npc.id!=seat1.id&&seat0.id!=seat1.id&&
            npc.slot!=seat0.slot&&npc.slot!=seat1.slot&&seat0.slot!=seat1.slot;
    }
};
struct ShotTicket {Id origin{},ticket{};};
inline unsigned PlayerBit(Id target,const std::array<Id,2>& players){
    return !target?0u:target==players[0]?1u:target==players[1]?2u:0u;
}
inline bool Engaged(unsigned observed,unsigned relayed,unsigned assisted,unsigned directSight,Id target,const std::array<Id,2>& players){
    const unsigned selected=PlayerBit(target,players);
    const unsigned independent=observed&~(relayed|assisted)&3u;
    return selected&&(independent||(observed&selected&directSight));
}
struct Counts {Id requests{},snapshots{},positive{},clear{},rejected{};};
class Authority {
    struct Request {Id ticket{},at{},origin{};};
    static constexpr unsigned RequestCount=static_cast<unsigned>(LifetimeMs/HeartbeatMs)+1;
    struct Row {
        Binding binding{};
        Id sampled{},origin{},serial{};
        bool live{},engaged{},dirty{};
        enemy_awareness::Sight sight{};Id sightRevision{},weapon{};
        Stun stun{Stun::Unknown};
        // Host remembers only this guest's latest challenge for the exact spawn.
        Request newest{};
        // Guest retains requests issued during the bounded lifetime to tolerate reordering.
        std::array<Request,RequestCount> requests{};
        unsigned cursor{};
        std::optional<State> state;
    };
    enum Verdict : unsigned {Clear,Exposed,Bind};
    struct Record {Target target{};Id ticket{},origin{},serial{};unsigned age{};Verdict verdict{Clear};Id sightRevision{};enemy_awareness::Sight sight{};Id weapon{};Stun stun{Stun::Unknown};};
    static constexpr unsigned MaxBatch=8;
    static constexpr std::size_t HeaderBytes=32,MacBytes=32,RequestBytes=42,AnswerBytes=72;
    static constexpr std::uint32_t Magic=0x4832414e; // NA2H
    std::mutex mutex_;
    std::array<Row,Capacity> rows_{};
    std::array<std::atomic<Id>,Capacity> revisions_{};
    nr_enemy::Link link_{};
    Id scope_{},nextTicket_{},nextOrigin_{},nextSerial_{},nextSight_{};
    std::uint32_t book_{};
    unsigned sendCursor_{};
    bool active_{};
    Counts counts_{};

    bool Current(const nr_enemy::Link& link,Id scope,Id now)const{
        return active_&&scope_==scope&&link_.Same(link)&&link_.host==link.host&&link.Fresh(now);
    }
    static Id Deadline(Id now,Id remaining){
        constexpr Id top=(std::numeric_limits<Id>::max)();
        return now>top-remaining?top:now+remaining;
    }
    Row* Find(const Target& target){
        const auto it=std::find_if(rows_.begin(),rows_.end(),[&](const auto& row){return row.binding.target==target;});
        return it==rows_.end()?nullptr:&*it;
    }
    Id Advance(unsigned index){return revisions_[index].fetch_add(1,std::memory_order_acq_rel)+1;}
    void ClearRows(){
        for(unsigned i=0;i<Capacity;++i)Advance(i);
        rows_.fill({});
    }
    bool SelectBook(std::uint32_t book){
        if(!book||book<book_)return false;
        if(book!=book_){ClearRows();book_=book;}
        return true;
    }
public:
    Id Revision(unsigned index)const{return index<Capacity?revisions_[index].load(std::memory_order_acquire):0;}
    static bool Marker(std::span<const std::uint8_t> data){return data.size()>=4&&std::memcmp(data.data(),"NA2H",4)==0;}
    // The script owns room selection. A delayed worker pass can never recreate a
    // room or binding after the script retired it.
    void Begin(const nr_enemy::Link& link,Id scope,Id now,bool active){
        std::lock_guard guard(mutex_);
        if(!scope||scope<scope_)return;
        active=active&&link.Fresh(now);
        if(scope!=scope_||!link_.Same(link)||link_.host!=link.host||active!=active_){
            ClearRows();book_=0;sendCursor_=0;scope_=scope;link_=link;active_=active;
        }
    }
    void Forget(const nr_enemy::Link& link,Id scope,unsigned index,Id now){
        std::lock_guard guard(mutex_);
        if(index>=rows_.size()||!Current(link,scope,now))return;
        auto& row=rows_[index];
        if(!row.live)return;
        if(!link.host){Advance(index);row={};return;}
        // Give the receiver an explicit final clear if it still has a live request.
        row.live=false;row.sampled=now;row.engaged=false;row.dirty=true;
    }
    Id ObserveHost(const nr_enemy::Link& link,Id scope,unsigned index,const Binding& binding,Id now,bool engaged,const enemy_awareness::Sight& sight={},Id weapon=0,Stun stun=Stun::Unknown){
        std::lock_guard guard(mutex_);
        if(!link.host||index>=rows_.size()||!Current(link,scope,now)||!binding.Valid(true)||!sight.Valid()||!SelectBook(binding.book))return 0;
        auto& row=rows_[index];
        if(!row.live||row.binding!=binding){
            const auto pending=row.binding.target==binding.target?row.newest:Request{};
            row={};row.binding=binding;row.origin=++nextOrigin_;row.newest=pending;
        }
        if(row.sight!=sight){
            row.sight=sight;row.sightRevision=sight.Known()?++nextSight_:0;row.dirty=true;
        }
        row.dirty|=!row.live||row.engaged!=engaged||row.weapon!=weapon||row.stun!=stun;
        row.weapon=weapon;row.stun=stun;
        row.live=true;row.engaged=engaged;row.sampled=now;
        return row.sightRevision;
    }
    void UpdateHostStun(const nr_enemy::Link& link,Id scope,unsigned index,const Binding& binding,Id now,Stun stun){
        std::lock_guard guard(mutex_);
        if(!link.host||index>=rows_.size()||!Current(link,scope,now))return;
        auto& row=rows_[index];
        if(row.live&&row.binding==binding&&row.stun!=stun){row.stun=stun;row.dirty=true;}
    }
    std::optional<State> Guest(const nr_enemy::Link& link,Id scope,unsigned index,const Binding& binding,Id now){
        std::lock_guard guard(mutex_);
        if(link.host||index>=rows_.size()||!Current(link,scope,now)||!binding.Valid(false)||!SelectBook(binding.book))return {};
        auto& row=rows_[index];
        if(!row.live||row.binding!=binding){Advance(index);row={};row.binding=binding;row.live=true;}
        row.sampled=now;
        if(row.state&&row.state->expiresAt>now)return row.state;
        return {};
    }
    std::optional<State> ReadGuestState(const nr_enemy::Link& link,Id scope,const Binding& binding,Id now){
        std::lock_guard guard(mutex_);
        if(link.host||!binding.Valid(false)||!Current(link,scope,now))return {};
        const auto* row=Find(binding.target);
        if(row&&row->live&&row->binding==binding&&row->state&&row->state->expiresAt>now)return row->state;
        return {};
    }
    struct StunnedCopy {
        Binding binding{};
        unsigned slot{};
        Id revision{}, until{};
    };
    // The input worker copies fresh bindings and releases the lock before reading actors.
    std::optional<unsigned> TryStunnedCopies(const nr_enemy::Link& link,Id scope,Id now,
            std::array<StunnedCopy,Capacity>& out){
        std::unique_lock lock(mutex_,std::try_to_lock);
        if(!lock.owns_lock()||link.host||!Current(link,scope,now))return {};
        unsigned count{};
        for(unsigned i=0;i<rows_.size();++i){
            const auto& row=rows_[i];
            if(row.live&&row.state&&row.state->stun==Stun::Active&&row.state->expiresAt>now)
                out[count++]={row.binding,i,row.state->revision,row.state->expiresAt};
        }
        return count;
    }
    Id GuestWeapon(const nr_enemy::Link& link,Id scope,const Binding& binding,Id now){
        const auto state=ReadGuestState(link,scope,binding,now);
        return state?state->weapon:0;
    }
    Counts Stats(){std::lock_guard guard(mutex_);return counts_;}
    ShotTicket HostShot(const nr_enemy::Link& link,Id scope,const Binding& binding,Id now){
        std::lock_guard guard(mutex_);
        if(!link.host||!Current(link,scope,now))return {};
        const auto* row=Find(binding.target);
        if(!row||!row->live||row->binding!=binding||!row->origin||row->newest.origin!=row->origin||
           !row->newest.ticket||LocalObservationAge(now,row->newest.at)>=LifetimeMs)return {};
        return {row->origin,row->newest.ticket};
    }
    std::optional<Binding> GuestShot(const nr_enemy::Link& link,Id scope,const Target& target,ShotTicket proof,Id now){
        std::lock_guard guard(mutex_);
        if(link.host||!Current(link,scope,now)||!proof.ticket||!proof.origin)return {};
        const auto* row=Find(target);
        if(!row||!row->live||row->origin!=proof.origin)return {};
        for(const auto& request:row->requests)
            if(request.ticket==proof.ticket&&request.origin==proof.origin&&LocalObservationAge(now,request.at)<LifetimeMs)return row->binding;
        return {};
    }

    bool GuestShotOwner(const nr_enemy::Link& link,Id scope,const Binding& binding,Id origin,Id now){
        std::lock_guard guard(mutex_);
        if(link.host||!origin||!Current(link,scope,now))return false;
        const auto* row=Find(binding.target);
        return row&&row->live&&row->origin==origin&&row->binding==binding;
    }

    template<class Sign,class Tx> void Send(const nr_enemy::Link& link,Id scope,Id now,Sign& sign,Tx& tx){
        std::array<Record,MaxBatch> batch{};unsigned count{};
        {
            std::lock_guard guard(mutex_);
            if(!Current(link,scope,now))return;
            for(unsigned scanned=0;scanned<Capacity&&count<MaxBatch;++scanned){
                auto& row=rows_[sendCursor_++%Capacity];
                if(!row.sampled||LocalObservationAge(now,row.sampled)>=LifetimeMs)continue;
                if(link.host){
                    if(!row.newest.ticket||!row.dirty||LocalObservationAge(now,row.newest.at)>=LifetimeMs)continue;
                    const auto verdict=!row.engaged?Clear:row.newest.origin==row.origin?Exposed:Bind;
                    batch[count++]={row.binding.target,row.newest.ticket,row.origin,++nextSerial_,
                        static_cast<unsigned>(LocalObservationAge(now,row.sampled)),verdict};
                    if(row.live&&row.newest.origin==row.origin&&row.sightRevision){
                        batch[count-1].sightRevision=row.sightRevision;batch[count-1].sight=row.sight;
                    }
                    if(row.live&&row.newest.origin==row.origin){
                        batch[count-1].weapon=row.weapon;
                        if(row.newest.ticket&StunTicketBit)batch[count-1].stun=row.stun;
                    }
                    if(!row.live&&row.newest.origin==row.origin&&(row.newest.ticket&StunTicketBit))
                        batch[count-1].stun=Stun::Clear;
                    row.dirty=false;++counts_.snapshots;
                }else{
                    if(!row.live||(row.newest.ticket&&LocalObservationAge(now,row.newest.at)<HeartbeatMs))continue;
                    row.newest={StunTicketBit|++nextTicket_,now,row.origin};
                    row.requests[row.cursor++%RequestCount]=row.newest;
                    batch[count++]={row.binding.target,row.newest.ticket,row.origin};++counts_.requests;
                }
            }
        }
        if(!count)return;
        nr_enemy::pose::Out w;
        w.bytes.reserve(HeaderBytes+count*(link.host?AnswerBytes:RequestBytes)+MacBytes);
        w.Put(Magic,4);w.Put(3,1);w.Put(link.host,1);w.Put(count,1);w.Put(0,1);
        w.Put(link.hostBoot,8);w.Put(link.joinBoot,8);w.Put(link.run,4);w.Put(link.encounter,4);
        for(unsigned i=0;i<count;++i){
            const auto& record=batch[i];const auto& target=record.target;
            w.Put(target.spawner,8);w.Put(target.ordinal,2);w.Put(target.hostId,8);w.Put(target.guestId,8);w.Put(record.ticket,8);
            w.Put(record.origin,8);
            if(link.host){
                w.Put(record.serial,8);w.Put(record.age|(static_cast<unsigned>(record.stun)<<StunShift),2);w.Put(record.verdict,1);w.Put(record.sightRevision,8);
                w.Put(record.sight.player[0],1);w.Put(record.sight.player[1],1);w.Put(record.sight.target,1);w.Put(record.weapon,8);
            }
        }
        const auto mac=sign(std::span<const std::uint8_t>(w.bytes));w.bytes.insert(w.bytes.end(),mac.begin(),mac.end());
        tx(std::span<const std::uint8_t>(w.bytes));
    }
    template<class Verify> bool Receive(std::span<const std::uint8_t> data,const nr_enemy::Link& link,Id scope,Id now,Verify& verify){
        if(!Marker(data))return false;
        if(!link.Fresh(now)||data.size()<HeaderBytes+MacBytes||data.size()>HeaderBytes+MaxBatch*AnswerBytes+MacBytes)return true;
        const auto payload=data.first(data.size()-MacBytes);
        if(!verify(payload,data.last(MacBytes)))return true;
        nr_enemy::pose::In r{payload};r.Get(4);
        if(r.Get(1)!=3||r.Get(1)!=static_cast<unsigned>(!link.host))return true;
        const auto count=r.Get(1);
        if(!count||count>MaxBatch||r.Get(1)||r.Get(8)!=link.hostBoot||r.Get(8)!=link.joinBoot||r.Get(4)!=link.run||r.Get(4)!=link.encounter||
           payload.size()!=HeaderBytes+count*(link.host?RequestBytes:AnswerBytes))return true;
        std::array<Record,MaxBatch> batch{};
        for(unsigned i=0;i<count;++i){
            auto& record=batch[i];auto& target=record.target;
            target.spawner=r.Get(8);target.ordinal=static_cast<std::uint16_t>(r.Get(2));target.hostId=r.Get(8);target.guestId=r.Get(8);
            record.ticket=r.Get(8);record.origin=r.Get(8);
            if(!target||!record.ticket)return true;
            for(unsigned j=0;j<i;++j)if(batch[j].target==target)return true;
            if(!link.host){
                record.serial=r.Get(8);
                const auto encodedAge=static_cast<unsigned>(r.Get(2));
                const auto stun=encodedAge>>StunShift;
                if(stun>static_cast<unsigned>(Stun::Active)||(stun&&!(record.ticket&StunTicketBit)))return true;
                record.age=encodedAge&((1u<<StunShift)-1);record.stun=static_cast<Stun>(stun);
                const auto flag=r.Get(1);
                if(!record.origin||!record.serial||record.age>=LifetimeMs||flag>Bind)return true;
                record.verdict=static_cast<Verdict>(flag);
                record.sightRevision=r.Get(8);
                for(auto& level:record.sight.player)level=static_cast<std::uint8_t>(r.Get(1));
                record.sight.target=static_cast<std::uint8_t>(r.Get(1));record.weapon=r.Get(8);
                if(!record.sight.Valid()||static_cast<bool>(record.sightRevision)!=record.sight.Known()||
                   (!record.sightRevision&&record.sight!=enemy_awareness::Sight{})||(flag==Bind&&(record.sightRevision||record.weapon||stun)))return true;
            }
        }
        if(!r.ok||r.at!=payload.size())return true;
        std::lock_guard guard(mutex_);
        if(!Current(link,scope,now))return true;
        for(unsigned i=0;i<count;++i){
            const auto& record=batch[i];auto* row=Find(record.target);
            if(!row||!row->sampled||LocalObservationAge(now,row->sampled)>=LifetimeMs){++counts_.rejected;continue;}
            if(link.host){
                if(record.ticket<=row->newest.ticket){++counts_.rejected;continue;}
                row->newest={record.ticket,now,record.origin};row->dirty=true;continue;
            }
            const auto issue=std::find_if(row->requests.begin(),row->requests.end(),[&](const Request& request){return request.ticket==record.ticket;});
            if(!row->live||record.serial<=row->serial||record.origin<row->origin||issue==row->requests.end()||
               ((record.verdict==Exposed||record.sightRevision||record.weapon||record.stun!=Stun::Unknown)&&issue->origin!=record.origin)||
               (record.sightRevision&&row->state&&row->origin==record.origin&&row->state->sightRevision&&
                (record.sightRevision<row->state->sightRevision||
                 (record.sightRevision==row->state->sightRevision&&record.sight!=row->state->sight)))||
               LocalObservationAge(now,issue->at)>=LifetimeMs){++counts_.rejected;continue;}
            // An extremely delayed datagram cannot obtain another lifetime on arrival.
            // The source age and the locally issued challenge bound opposite legs.
            const Id until=(std::min)(Deadline(issue->at,LifetimeMs),Deadline(now,LifetimeMs-record.age));
            const unsigned index=static_cast<unsigned>(row-rows_.data());
            const bool changed=record.origin!=row->origin||!row->state||row->state->expiresAt<=now||
                row->state->engaged!=(record.verdict==Exposed)||row->state->sightRevision!=record.sightRevision||row->state->weapon!=record.weapon||row->state->stun!=record.stun;
            if(changed)Advance(index);
            if(record.origin!=row->origin){row->newest={};row->requests={};row->state.reset();}
            row->origin=record.origin;row->serial=record.serial;
            if(record.verdict==Bind)continue;
            row->state=State{record.verdict==Exposed,until,Revision(index),record.origin,record.sightRevision,record.sight,record.weapon,record.stun};
            if(record.verdict==Exposed)++counts_.positive;else ++counts_.clear;
        }
        return true;
    }
};
}
