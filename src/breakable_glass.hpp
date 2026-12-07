#pragma once
#include "lib/enemy/pose_wire.hpp"
#include "lib/join-run/body.hpp"
#include <map>
#include <compare>
#include <set>
#include <mutex>

namespace standalone::breakables {
using Id=std::uint64_t;
using Span=std::span<const std::uint8_t>;
enum class Cause:std::uint8_t {Shot=1,Melee=2};
struct Key {
    Id object{},type{},joint{};
    std::uint32_t slot{};
    auto operator<=>(const Key&) const=default;
};
struct Impact {
    std::array<float,4> point{},direction{};
    float magnitude{};
    std::uint32_t flags{};
    std::array<float,5> response{};
    Id sourceClass{}; // A retail symbol. The byte index is private to each physics world.
    bool operator==(const Impact&) const=default;
};
// Bits index authored rigid slots, with leading and trailing empty bytes omitted.
struct Pieces {
    std::uint16_t first{};
    std::vector<std::uint8_t> bits;
    static constexpr size_t MaxBytes=4096; // Stock child indices are nonnegative int16.
    bool Valid()const{
        return bits.empty()?first==0:(bits.front()&&bits.back()&&first+bits.size()<=MaxBytes);
    }
    bool Contains(unsigned index)const{
        const auto byte=index/8;
        return byte>=first&&byte-first<bits.size()&&(bits[byte-first]&(1u<<(index%8)));
    }
    bool operator==(const Pieces&)const=default;
};
inline Pieces Detached(const std::vector<std::uint16_t>& before,const std::vector<std::uint16_t>& after){
    std::array<std::uint8_t,Pieces::MaxBytes> mask{};
    for(auto i:before)if(i<32768)mask[i/8]|=static_cast<std::uint8_t>(1u<<(i%8));
    for(auto i:after)if(i<32768)mask[i/8]&=static_cast<std::uint8_t>(~(1u<<(i%8)));
    const auto first=std::find_if(mask.begin(),mask.end(),[](auto v){return v!=0;});
    if(first==mask.end())return {};
    const auto end=std::find_if(mask.rbegin(),mask.rend(),[](auto v){return v!=0;}).base();
    return {static_cast<std::uint16_t>(first-mask.begin()),{first,end}};
}
struct Break {
    Key key{};
    Id before{},after{};
    Cause cause{};
    Impact impact{};
    Pieces detached{};
    bool operator==(const Break&) const=default;
};
inline constexpr Id Collapsed=1;
inline constexpr Id StateBit=Id{1}<<63;
inline bool Valid(const Break& e){
    const auto& hit=e.impact;
    if(!e.detached.Valid()||!e.key.object||!e.key.type||e.key.slot>UINT16_MAX||!(e.before&StateBit)||
       (e.after!=Collapsed&&!(e.after&StateBit))||e.before==e.after||
       (e.cause!=Cause::Shot&&e.cause!=Cause::Melee)||(hit.flags&~15u))return false;
    auto finite=[](float x){return std::isfinite(x)&&std::abs(x)<=1000000.f;};
    if(!std::all_of(hit.point.begin(),hit.point.end(),finite)||!std::all_of(hit.direction.begin(),hit.direction.end(),finite)||
       !std::all_of(hit.response.begin(),hit.response.end(),finite)||!finite(hit.magnitude)||(!hit.sourceClass&&hit.response.back()!=0))return false;
    const auto& d=hit.direction;
    const float length=d[0]*d[0]+d[1]*d[1]+d[2]*d[2];
    return length>0.000001f&&length<=1000000.f;
}
struct Room {
    Id host{},guest{},hostBody{},guestBody{},rules{};
    native_join::Place place{};
    native_join::Scene scene{};
    explicit operator bool()const{
        return host&&guest&&host!=guest&&hostBody&&guestBody&&rules&&native_join::SamePlace(scene,place,scene,place);
    }
    bool operator==(const Room&)const=default;
};
struct Seat {
    Room room{};
    bool host{};
    bool operator==(const Seat&)const=default;
};
enum class Kind:std::uint8_t {Impact=1,Ack,Refused,Fragment,Offer};
struct Packet {Seat from{};Id serial{};Kind kind{};Break change{};};
inline constexpr std::uint32_t Magic=0x3152424e; // NBR1
inline constexpr size_t HeaderSize=4+1+1+8*7+4+1+8;
inline constexpr size_t ChangeSize=8*3+4+8*2+1+4*(4+4+1+1+5)+8+2;
inline constexpr size_t Chunk=928,MaxPayload=HeaderSize+ChangeSize+Pieces::MaxBytes;
inline bool Marker(Span bytes){
    return bytes.size()>=4&&bytes[0]=='N'&&bytes[1]=='B'&&bytes[2]=='R'&&bytes[3]=='1';
}
inline nr_enemy::pose::Out Header(const Packet& p){
    nr_enemy::pose::Out o;
    o.bytes.reserve(HeaderSize+ChangeSize+32);
    o.Put(Magic,4);o.Put(static_cast<unsigned>(p.kind),1);o.Put(p.from.host,1);
    const auto& r=p.from.room;
    for(Id v:{r.host,r.guest,r.hostBody,r.guestBody,r.rules,r.place.node,r.place.sub})o.Put(v,8);
    o.Put(r.place.start,4);o.Put(static_cast<unsigned>(r.scene),1);o.Put(p.serial,8);
    return o;
}
inline std::vector<std::uint8_t> Encode(const Packet& p){
    auto o=Header(p);
    if(p.kind!=Kind::Impact)return std::move(o.bytes);
    const auto& e=p.change;
    for(Id v:{e.key.object,e.key.type,e.key.joint})o.Put(v,8);
    o.Put(e.key.slot,4);o.Put(e.before,8);o.Put(e.after,8);o.Put(static_cast<unsigned>(e.cause),1);
    for(float v:e.impact.point)o.F32(v);
    for(float v:e.impact.direction)o.F32(v);
    o.F32(e.impact.magnitude);o.Put(e.impact.flags,4);
    for(float v:e.impact.response)o.F32(v);
    o.Put(e.impact.sourceClass,8);o.Put(e.detached.first,2);
    o.bytes.insert(o.bytes.end(),e.detached.bits.begin(),e.detached.bits.end());
    return std::move(o.bytes);
}
inline bool ReadHeader(nr_enemy::pose::In& in,Packet& p){
    if(in.Get(4)!=Magic)return false;
    p.kind=static_cast<Kind>(in.Get(1));
    const auto host=in.Get(1);
    if(host>1||(p.kind!=Kind::Impact&&p.kind!=Kind::Ack&&p.kind!=Kind::Refused&&p.kind!=Kind::Fragment&&p.kind!=Kind::Offer))return false;
    p.from.host=host!=0;
    auto& r=p.from.room;
    r.host=in.Get(8);r.guest=in.Get(8);r.hostBody=in.Get(8);r.guestBody=in.Get(8);
    r.rules=in.Get(8);r.place.node=in.Get(8);r.place.sub=in.Get(8);
    r.place.start=static_cast<std::uint32_t>(in.Get(4));r.scene=static_cast<native_join::Scene>(in.Get(1));p.serial=in.Get(8);
    return in.ok&&r&&p.serial;
}
inline bool Decode(Span data,Packet& p){
    if(data.size()<HeaderSize||data.size()>MaxPayload)return false;
    nr_enemy::pose::In in{data};
    if(!ReadHeader(in,p)||p.kind==Kind::Fragment)return false;
    if(p.kind==Kind::Impact){
        auto& e=p.change;
        e.key.object=in.Get(8);e.key.type=in.Get(8);e.key.joint=in.Get(8);e.key.slot=static_cast<std::uint32_t>(in.Get(4));
        e.before=in.Get(8);e.after=in.Get(8);e.cause=static_cast<Cause>(in.Get(1));
        for(float& v:e.impact.point)v=in.F32();
        for(float& v:e.impact.direction)v=in.F32();
        e.impact.magnitude=in.F32();e.impact.flags=static_cast<std::uint32_t>(in.Get(4));
        for(float& v:e.impact.response)v=in.F32();
        e.impact.sourceClass=in.Get(8);e.detached.first=static_cast<std::uint16_t>(in.Get(2));
        if(!in.ok)return false;
        const auto remainder=data.subspan(in.at);e.detached.bits.assign(remainder.begin(),remainder.end());
        in.at=data.size();if(!Valid(e))return false;
    }
    return in.ok&&in.at==data.size();
}
enum class Result {Wait,Already,Applied,Refused};
// Only this entry point may submit a received impact. Never retry a native call after entry.
template<class Find,class State,class Apply,class Known,class Attached>
Result Reconcile(const Break& e,Find find,State state,Apply apply,Known known,Attached attached){
    const auto rigid=find(e.key);
    if(!rigid)return Result::Wait;
    const auto current=state(rigid);
    if(current==Collapsed||current==e.after)return Result::Already;
    if(!current)return Result::Wait;
    if(current!=e.before){
        // A predecessor that never arrived must run first. A predecessor already
        // visited on this PC can also have a different, locally broken successor.
        if(e.detached.bits.empty()||!known(e.before))return Result::Wait;
        const int remaining=attached(rigid,e.detached);
        if(remaining<0)return Result::Wait;
        if(!remaining)return Result::Already;
    }
    if(!apply(rigid,e.impact))return Result::Refused;
    const Id after=state(rigid);
    if(after==e.after||after==Collapsed)return Result::Applied;
    return after&&!e.detached.bits.empty()&&attached(rigid,e.detached)==0?Result::Applied:Result::Refused;
}
class Channel {
    struct Row {Break change{};Id tried{};bool busy{};};
    mutable std::mutex mutex_;
    Seat seat_{};
    Id refreshed_{},next_{},cursor_{},heardAt_{},nextOffer_{};
    std::atomic_bool bound_{};
    std::atomic_bool enabled_{},pending_{};
    std::map<Key,std::set<Id>> witnessed_;
    struct Assembly {std::vector<std::uint8_t> data;unsigned received{};};
    std::map<Id,Assembly> fragments_;
    std::map<Id,Row> outgoing_,incoming_;
    std::map<Id,Kind> done_,replies_;
    bool Bound(Id now)const{return bound_&&(now<refreshed_||now-refreshed_<500);}
    bool Negotiated(Id now)const{return heardAt_&&(now<heardAt_||now-heardAt_<=4500);}
    bool Fresh(Id now)const{return Bound(now)&&Negotiated(now);}
    bool MaySend(const Packet& p,Id now)const{
        std::lock_guard lock(mutex_);
        return seat_==p.from&&Bound(now)&&(p.kind==Kind::Offer||Negotiated(now));
    }
    bool Accept(const Packet& p){
        const auto prior=done_.find(p.serial);
        if(prior!=done_.end()){replies_[p.serial]=prior->second;return true;}
        if(incoming_.contains(p.serial))return true;
        if(incoming_.size()+fragments_.size()>=512)return false;
        incoming_.emplace(p.serial,Row{p.change});pending_=true;return true;
    }
    bool Fragment(Packet outer,nr_enemy::pose::In& in){
        const auto total=static_cast<size_t>(in.Get(2)),index=static_cast<size_t>(in.Get(1));
        if(!in.ok||total<=Chunk||total>MaxPayload||index>=(total+Chunk-1)/Chunk)return false;
        const size_t offset=index*Chunk,n=(std::min)(Chunk,total-offset);
        if(in.bytes.size()!=in.at+n)return false;
        if(const auto done=done_.find(outer.serial);done!=done_.end()){replies_[outer.serial]=done->second;return true;}
        if(incoming_.contains(outer.serial))return true;
        if(!fragments_.contains(outer.serial)&&fragments_.size()+incoming_.size()>=512)return false;
        auto& a=fragments_[outer.serial];
        if(a.data.empty())a.data.resize(total);
        if(a.data.size()!=total)return false;
        const auto bytes=in.bytes.subspan(in.at,n);const unsigned bit=1u<<index;
        if(a.received&bit)return std::equal(bytes.begin(),bytes.end(),a.data.begin()+offset);
        std::copy(bytes.begin(),bytes.end(),a.data.begin()+offset);a.received|=bit;
        if(a.received!=((1u<<((total+Chunk-1)/Chunk))-1u))return true;
        auto whole=std::move(a.data);fragments_.erase(outer.serial);
        Packet p;
        return Decode(whole,p)&&p.from==outer.from&&p.serial==outer.serial&&p.kind==Kind::Impact&&Accept(p);
    }
public:
    bool Enabled()const{return enabled_.load(std::memory_order_relaxed);}
    bool Pending()const{return Enabled()&&pending_.load(std::memory_order_relaxed);}
    void Bind(Seat seat,Id now){
        std::lock_guard lock(mutex_);
        bound_=static_cast<bool>(seat.room);refreshed_=now;
        if(bound_&&seat_!=seat){
            seat_=seat;next_=cursor_=drainCursor_=0;outgoing_.clear();incoming_.clear();done_.clear();replies_.clear();
            witnessed_.clear();fragments_.clear();pending_=false;heardAt_=nextOffer_=0;
        }
        enabled_=Fresh(now);
    }
    Seat Current(Id now)const{std::lock_guard lock(mutex_);return Fresh(now)?seat_:Seat{};}
    bool Known(Seat expected,const Key& key,Id state)const{
        std::lock_guard lock(mutex_);if(seat_!=expected)return false;
        const auto it=witnessed_.find(key);return it!=witnessed_.end()&&it->second.contains(state);
    }
    bool Publish(Seat expected,const Break& e,Id now){
        if(!Valid(e))return false;
        std::lock_guard lock(mutex_);
        if(!Fresh(now)||seat_!=expected||next_==UINT64_MAX)return false;
        outgoing_.emplace(++next_,Row{e});witnessed_[e.key].insert({e.before,e.after});return true;
    }
    template<class Verify> bool Receive(Span wire,Id now,Verify verify){
        if(wire.size()<HeaderSize+32||wire.size()>HeaderSize+3+Chunk+32)return false;
        Packet p;
        const auto data=wire.first(wire.size()-32);nr_enemy::pose::In in{data};
        if(!Marker(data)||!verify(data,wire.last(32))||!ReadHeader(in,p))return false;
        std::lock_guard lock(mutex_);
        if(!Bound(now)||p.from.room!=seat_.room||p.from.host==seat_.host)return false;
        if(p.kind==Kind::Offer){
            if(p.serial!=1||data.size()!=HeaderSize)return false;
            if(!Negotiated(now))nextOffer_=0;
            heardAt_=now;enabled_=true;return true;
        }
        if(!Negotiated(now))return false;
        if(p.kind==Kind::Fragment)return Fragment(p,in);
        if(data.size()>Chunk||!Decode(data,p))return false;
        if(p.kind==Kind::Impact)return Accept(p);
        outgoing_.erase(p.serial);return true;
    }
    template<class Sign,class Transmit> void Send(Id now,Sign sign,Transmit transmit){
        if(!bound_.load(std::memory_order_relaxed))return;
        std::array<Packet,16> batch{};size_t count{};
        {
            std::lock_guard lock(mutex_);
            if(!Bound(now))return;
            const bool negotiated=Negotiated(now);
            if(!nextOffer_||now>=nextOffer_){
                batch[count++]={seat_,1,Kind::Offer,{}};
                nextOffer_=now+(negotiated?1500:1000);
            }
            while(negotiated&&count<8&&!replies_.empty()){
                const auto it=replies_.begin();batch[count++]={seat_,it->first,it->second,{}};replies_.erase(it);
            }
            auto it=outgoing_.upper_bound(cursor_);
            for(size_t left=negotiated?outgoing_.size():0;left&&count<batch.size();--left){
                if(it==outgoing_.end())it=outgoing_.begin();
                auto& row=it->second;cursor_=it->first;
                if(!row.tried||now-row.tried>=120){row.tried=now;batch[count++]={seat_,it->first,Kind::Impact,row.change};}
                ++it;
            }
        }
        for(size_t i=0;i<count;++i){
            const auto emit=[&](std::vector<std::uint8_t>& bytes){
                const auto mac=sign(Span(bytes));bytes.insert(bytes.end(),mac.begin(),mac.end());
                if(MaySend(batch[i],now))transmit(Span(bytes));
            };
            auto bytes=Encode(batch[i]);
            if(bytes.size()<=Chunk){emit(bytes);continue;}
            Packet outer{batch[i].from,batch[i].serial,Kind::Fragment,{}};
            // Large, sparse destructibles stay inside the existing 1280-byte UDP budget.
            for(size_t start=0;start<bytes.size();start+=Chunk){
                auto fragment=Header(outer);fragment.Put(bytes.size(),2);fragment.Put(start/Chunk,1);
                const auto n=(std::min)(Chunk,bytes.size()-start);
                fragment.bytes.insert(fragment.bytes.end(),bytes.begin()+start,bytes.begin()+start+n);
                emit(fragment.bytes);
            }
        }
    }
    template<class Present> void Drain(Id now,Present present){
        // A missing object or preceding fragment cannot keep another pane out of the next batch.
        std::array<Packet,12> batch{};size_t count{};
        {
            std::lock_guard lock(mutex_);
            if(!Fresh(now))return;
            auto it=incoming_.upper_bound(drainCursor_);
            for(size_t left=incoming_.size();left&&count<batch.size();--left){
                if(it==incoming_.end())it=incoming_.begin();
                auto& row=it->second;drainCursor_=it->first;
                if(!row.busy&&(!row.tried||now-row.tried>=32)){
                    row.busy=true;row.tried=now;batch[count++]={seat_,it->first,Kind::Impact,row.change};
                }
                ++it;
            }
        }
        for(size_t i=0;i<count;++i){
            const auto& p=batch[i];
            auto result=Result::Wait;
            if(Current(now)==p.from){
                try{result=present(p.from,p.change);}catch(...){result=Result::Refused;}
            }
            std::lock_guard lock(mutex_);
            if(seat_!=p.from)continue;
            const auto it=incoming_.find(p.serial);if(it==incoming_.end())continue;
            if(result==Result::Wait){
                // A fully broken owner can already have streamed out. Only an observed
                // transition for this exact body can settle its missing predecessor.
                const auto witness=witnessed_.find(p.change.key);
                if(witness==witnessed_.end()||(!witness->second.contains(Collapsed)&&!witness->second.contains(p.change.after))){
                    it->second.busy=false;continue;
                }
                result=Result::Already;
            }
            if(result!=Result::Refused)witnessed_[p.change.key].insert({p.change.before,p.change.after});
            const auto reply=result==Result::Refused?Kind::Refused:Kind::Ack;
            done_[p.serial]=replies_[p.serial]=reply;incoming_.erase(it);pending_=!incoming_.empty();
        }
    }
private:
    Id drainCursor_{};
};
inline Channel channel;
}
