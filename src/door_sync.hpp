#pragma once
#include "breakable_glass.hpp"
#include <deque>
#include <optional>

namespace standalone::doors {
using breakables::Id;
using breakables::Seat;
using breakables::Span;

// Twelve Weeks DoorOpenEvent. Zero is a valid unresolved animation leaf.
struct Opening {
    Id door{}, state{};
    bool operator==(const Opening&) const = default;
};
static_assert(sizeof(Opening)==16);

struct Packet {
    Seat from{};
    Id serial{}, ack{};
    Opening opening{};
};
inline constexpr unsigned Magic=0x3152444e; // NDR1
inline bool Marker(Span bytes){return bytes.size()>=4 && !std::memcmp(bytes.data(),"NDR1",4);}
inline std::vector<std::uint8_t> Encode(const Packet& p,unsigned magic=Magic){
    nr_enemy::pose::Out out;
    const auto& room=p.from.room;
    out.Put(magic,4);out.Put(p.from.host,1);
    for(Id word:{room.host,room.guest,room.hostBody,room.guestBody,room.rules,room.place.node,room.place.sub})out.Put(word,8);
    out.Put(room.place.start,4);out.Put(static_cast<unsigned>(room.scene),1);
    out.Put(p.serial,8);out.Put(p.ack,8);
    if(p.serial){out.Put(p.opening.door,8);out.Put(p.opening.state,8);}
    return std::move(out.bytes);
}
inline bool Decode(Span bytes,Packet& result,unsigned magic=Magic){
    nr_enemy::pose::In in{bytes};
    if(in.Get(4)!=magic)return false;
    Packet p;
    const Id host=in.Get(1);
    if(host>1)return false;
    p.from.host=host!=0;
    auto& room=p.from.room;
    room.host=in.Get(8);room.guest=in.Get(8);room.hostBody=in.Get(8);room.guestBody=in.Get(8);
    room.rules=in.Get(8);room.place.node=in.Get(8);room.place.sub=in.Get(8);
    room.place.start=static_cast<unsigned>(in.Get(4));room.scene=static_cast<native_join::Scene>(in.Get(1));
    p.serial=in.Get(8);p.ack=in.Get(8);
    if(p.serial){p.opening={in.Get(8),in.Get(8)};if(!p.opening.door)return false;}
    if(!in.ok||in.at!=bytes.size()||!room)return false;
    result=p;return true;
}

// send-event takes the event SID, recipient SID and one stock boxed symbol.
template<class Box,class Send>
bool Dispatch(Opening opening,Id eventSid,Box box,Send send){
    const Id value=box(7,opening.state);
    if(!value||value==UINT64_MAX)return false;
    return send(std::array<Id,3>{eventSid,opening.door,value});
}

enum class State {Unavailable,Closed,Open};
enum class Outcome {Pending,AlreadyOpen,Opened,Unconfirmed};
struct Delivery {
    Id serial{}, since{};
    Opening opening{};
    bool submitted{}, localFirst{};
};
// Poll an asynchronous stock opening without submitting it a second time.
template<class Read,class Apply>
Outcome Reconcile(Delivery& d,Id now,Read read,Apply apply){
    auto state=read(d.opening.door);
    if(state==State::Open)return d.submitted?Outcome::Opened:Outcome::AlreadyOpen;
    if(now-d.since>=2000)return Outcome::Unconfirmed;
    if(state==State::Unavailable||d.submitted||d.localFirst)return Outcome::Pending;
    d.submitted=true;
    if(!apply(d.opening))return Outcome::Unconfirmed;
    return read(d.opening.door)==State::Open?Outcome::Opened:Outcome::Pending;
}

class Channel {
    struct Sent {Id serial,at;Opening opening;};
    const unsigned magic_;
    mutable std::mutex mutex_;
    Seat seat_{};
    Id heard_{},next_{},received_{},sendAt_{};
    bool bound_{};
    std::deque<Sent> outgoing_;
    std::optional<Delivery> incoming_;
    std::deque<Sent> localAttempts_;
    bool busy_{};
    std::atomic_bool pending_{},watchLocal_{};
    bool Paired(Id now)const{return bound_&&heard_&&(now<heard_||now-heard_<=4000);}
public:
    explicit Channel(unsigned magic=Magic):magic_(magic){}
    std::atomic<Id> published{},confirmed{},alreadyOpen{},unconfirmed{};
    bool Pending()const{return pending_.load(std::memory_order_acquire);}
    void Bind(Seat seat){
        std::lock_guard lock(mutex_);
        if(!seat.room){
            if(incoming_)received_=incoming_->serial;
            bound_=false;watchLocal_=false;heard_=sendAt_=0;outgoing_.clear();incoming_.reset();localAttempts_.clear();pending_=busy_=false;
            return;
        }
        if(seat!=seat_){
            seat_=seat;watchLocal_=false;heard_=next_=received_=sendAt_=0;
            outgoing_.clear();incoming_.reset();localAttempts_.clear();pending_=busy_=false;
        }
        bound_=true;
    }
    Seat Current(Id now)const{
        std::lock_guard lock(mutex_);return Paired(now)?seat_:Seat{};
    }
    void Publish(Seat seat,Opening opening,Id now){
        std::lock_guard lock(mutex_);
        if(!opening.door||!Paired(now)||seat!=seat_||outgoing_.size()>=32||next_==UINT64_MAX)return;
        Sent event{++next_,now,opening};
        outgoing_.push_back(event);sendAt_=0;
        while(!localAttempts_.empty()&&((now>=localAttempts_.front().at&&now-localAttempts_.front().at>=2000)||localAttempts_.size()>=32))localAttempts_.pop_front();
        localAttempts_.push_back(event);watchLocal_=true;++published;
        if(incoming_ && incoming_->opening.door==opening.door && !incoming_->submitted)incoming_->localFirst=true;
    }
    bool WatchingLocal()const{return watchLocal_.load(std::memory_order_acquire);}
    // Forget a local start once stock reaches open. If it subsequently closes,
    // a fresh peer opening can drive it immediately.
    template<class Read> void ObserveLocal(Seat actual,Id now,Read read){
        if(!WatchingLocal())return;
        std::array<Sent,32> active{};size_t count{};
        {
            std::lock_guard lock(mutex_);
            if(actual!=seat_||!bound_)return;
            for(const auto& event:localAttempts_)active[count++]=event;
        }
        for(size_t i=0;i<count;++i){
            const auto& event=active[i];
            if(now<event.at || (now-event.at<2000 && read(event.opening.door)!=State::Open))continue;
            std::lock_guard lock(mutex_);
            if(seat_!=actual)return;
            std::erase_if(localAttempts_,[&](const Sent& entry){return entry.serial==event.serial;});
            watchLocal_=!localAttempts_.empty();
        }
    }
    template<class Sign,class Transmit> void Send(Id now,Sign sign,Transmit transmit){
        Packet p;
        {
            std::lock_guard lock(mutex_);
            if(!bound_||now<sendAt_)return;
            p.from=seat_;p.ack=received_;
            // Send can hold a clock read just before the publish it now sees.
            while(!outgoing_.empty()&&now>=outgoing_.front().at&&now-outgoing_.front().at>=2500)outgoing_.pop_front();
            if(Paired(now)&&!outgoing_.empty()){
                p.serial=outgoing_.front().serial;p.opening=outgoing_.front().opening;
            }
            sendAt_=now+(p.serial?100:750);
        }
        auto bytes=Encode(p,magic_);
        auto mac=sign(Span(bytes));bytes.insert(bytes.end(),mac.begin(),mac.end());transmit(Span(bytes));
    }
    template<class Verify> bool Receive(Span wire,Id now,Verify verify){
        constexpr size_t HelloBytes=4+1+7*8+4+1+2*8;
        if(wire.size()!=HelloBytes+32 && wire.size()!=HelloBytes+16+32)return false;
        Packet p;const auto data=wire.first(wire.size()-32);
        if(!verify(data,wire.last(32))||!Decode(data,p,magic_))return false;
        std::lock_guard lock(mutex_);
        if(!bound_||p.from.room!=seat_.room||p.from.host==seat_.host)return false;
        if(!Paired(now))sendAt_=0;
        heard_=now;
        if(!outgoing_.empty()&&p.ack==outgoing_.front().serial){outgoing_.pop_front();sendAt_=0;}
        if(!p.serial)return true;
        if(p.serial<=received_){sendAt_=0;return true;}
        if(incoming_)return incoming_->serial!=p.serial||incoming_->opening==p.opening;
        const bool local=std::any_of(localAttempts_.begin(),localAttempts_.end(),[&](const Sent& attempt){
            return attempt.opening.door==p.opening.door&&now-attempt.at<2000;
        });
        incoming_=Delivery{p.serial,now,p.opening,false,local};pending_=true;return true;
    }
    template<class Present> void Drain(Seat actual,Id now,Present present){
        if(!Pending())return;
        Delivery d;
        {
            std::lock_guard lock(mutex_);
            if(!incoming_||busy_||actual!=seat_||!Paired(now))return;
            d=*incoming_;busy_=true;
        }
        const auto result=present(d);
        std::lock_guard lock(mutex_);
        if(seat_!=actual||!incoming_||incoming_->serial!=d.serial)return;
        busy_=false;incoming_->submitted=d.submitted;
        if(result==Outcome::Pending)return;
        if(result==Outcome::Opened)++confirmed;
        else if(result==Outcome::AlreadyOpen)++alreadyOpen;
        else ++unconfirmed;
        received_=d.serial;sendAt_=0;incoming_.reset();pending_=false;
    }
};
inline Channel channel;
inline std::atomic_bool enabled{true};
}
