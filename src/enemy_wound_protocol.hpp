#pragma once
#include "enemy_ping_wire.hpp"
#include "hit_types.hpp"
#include "enemy_wound_native_fields.hpp"
#include "enemy_wound_blood_fields.hpp"
#include <variant>

namespace standalone::enemy_wounds {
using Id=std::uint64_t;
using Bytes=std::span<const std::uint8_t>;
using Room=enemy_ping::Room;
using Outcome=std::variant<enemy_wound_native::Fields,enemy_wound_blood::Fields>;
enum class Decision {Pending,Presented,Refused};
struct Verdict {
    Decision state;
    const char* reason;
    const char* nativeResult{};
    constexpr Verdict(Decision value,const char* detail=nullptr,const char* output=nullptr):
        state(value),reason(detail),nativeResult(output){}
    constexpr operator Decision()const{return state;}
};
struct CaptureResult {
    Id serial{};
    const char* reason{};
    bool waiting{};
    unsigned component{};
};
enum class Kind:std::uint8_t {Offer=1,Receipt,Hello,SurfaceGeometry};
enum class Feature:unsigned {Injury=1,Blood=2};
constexpr unsigned LifetimeMs=6000,RetryMs=100,Capacity=128;
constexpr unsigned Prefix=91,MacSize=32;
constexpr unsigned Maximum=Prefix+std::max<unsigned>(enemy_wound_native::WireBytes,enemy_wound_blood::WireBytes)+MacSize;
static_assert(Maximum<=1200);
using Buffer=std::array<std::uint8_t,Maximum>;
inline bool Valid(const Outcome& o){return std::visit([](const auto& f){return Valid(f);},o);}
inline hits::Scope Scope(const nr_enemy::Link& l){return {l.hostBoot,l.joinBoot,l.run,l.encounter};}
inline bool Marker(Bytes w){return w.size()>=4&&w[0]=='N'&&w[1]=='E'&&w[2]=='W'&&w[3]=='1';}
struct Header {
    hits::Scope scope{};
    std::array<Id,2> seats{};
    hits::Target target{};
    Id serial{},previous{};
    unsigned age{};
    Kind kind{Kind::Offer};
    unsigned type{};
    bool host{};
};
inline unsigned FieldSize(unsigned type){return type==0?enemy_wound_native::WireBytes:enemy_wound_blood::WireBytes;}
inline bool Fits(const Header& h,const Room& r){return h.host!=r.link.host&&h.scope==Scope(r.link)&&h.seats==r.bodies;}
inline unsigned Encode(Buffer& out,const Header& h,const Outcome& fields){
    std::size_t n{};bool complete=true;
    auto put=[&](Id v,unsigned count){
        if(count>8||count>out.size()-MacSize-n){complete=false;return;}
        for(unsigned i=0;i<count;++i)out[n++]=static_cast<std::uint8_t>(v>>(8*i));
    };
    put(0x3157454e,4);put(static_cast<unsigned>(h.kind),1);put(h.host,1);put(h.type,1);
    put(h.scope.hostBoot,8);put(h.scope.guestBoot,8);put(h.scope.run,4);put(h.scope.encounter,4);
    put(h.seats[0],8);put(h.seats[1],8);put(h.serial,8);put(h.previous,8);
    put(h.target.spawner,8);put(h.target.occurrence,2);put(h.target.guestId,8);put(h.target.hostId,8);put(h.age,2);
    if(h.kind==Kind::Offer)std::visit([&](const auto& value){Put(value,put);},fields);
    return complete&&n==Prefix+(h.kind==Kind::Offer?FieldSize(h.type):0)?static_cast<unsigned>(n):0;
}
inline bool Decode(Bytes w,Header& h,Outcome& fields){
    if(!Marker(w)||w.size()<Prefix||w[4]<1||w[4]>4||w[5]>1||w[6]>(w[4]==3?15:1))return false;
    h.kind=static_cast<Kind>(w[4]);h.host=w[5]!=0;h.type=w[6];
    const bool offer=h.kind==Kind::Offer;
    if(w.size()!=Prefix+(offer?FieldSize(h.type):0))return false;
    std::size_t n=7;bool complete=true;
    auto get=[&](unsigned count){
        Id v{};if(count>8||count>w.size()-n){complete=false;return v;}
        for(unsigned i=0;i<count;++i)v|=Id(w[n++])<<(8*i);return v;
    };
    h.scope={get(8),get(8),static_cast<unsigned>(get(4)),static_cast<unsigned>(get(4))};
    h.seats={get(8),get(8)};h.serial=get(8);h.previous=get(8);
    h.target={get(8),static_cast<std::uint16_t>(get(2)),get(8),get(8)};h.age=static_cast<unsigned>(get(2));
    if(!h.scope||!h.seats[0]||!h.seats[1])return false;
    if(h.kind==Kind::SurfaceGeometry)return !h.type&&h.serial==1&&!h.previous&&!h.age&&h.target==hits::Target{};
    if(h.kind==Kind::Hello)return h.serial==1&&!h.previous&&!h.age&&h.target==hits::Target{};
    if(!h.target||!h.serial||h.previous>=h.serial||h.age>=LifetimeMs||(!offer&&h.age))return false;
    if(!offer)return true;
    if(h.type==0)fields.emplace<0>();else fields.emplace<1>();
    return std::visit([&](auto& value){return Get(value,get)&&Valid(value);},fields)&&complete&&n==w.size();
}
// A short content fingerprint lets both reports identify the same selected visual after the event is gone.
inline Id Fingerprint(const Outcome& o){
    Id value=14695981039346656037ULL;
    auto add=[&](Id v,unsigned n){for(unsigned i=0;i<n;++i){value^=static_cast<std::uint8_t>(v>>(i*8));value*=1099511628211ULL;}};
    add(o.index(),1);std::visit([&](const auto& f){Put(f,add);},o);return value;
}
}
