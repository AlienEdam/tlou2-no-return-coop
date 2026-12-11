#pragma once
#include "enemy_wound_protocol.hpp"
#include "hit_candidate.hpp"
#include "lib/enemy/pose_wire.hpp"
#include <vector>

namespace standalone::hit_visuals {
using enemy_wounds::Id;
using enemy_wounds::Bytes;
using enemy_wounds::Room;
using enemy_wounds::Outcome;
using enemy_wounds::Decision;
using enemy_wounds::Verdict;
using Vec=enemy_wound_native::Vec;
enum class Family:unsigned char {Unknown,Infected,Human};
enum class Kind:unsigned char {Injury,Blood,BurstRequest,MaskRequest,Skin,Candidate=6};
struct Key {
    hits::Scope scope{};
    hits::Target target{};
    Id damage{};
    unsigned generation{};
    bool host{};
    unsigned child{}; // High half is the original emitter ordinal plus one, low half its child sequence.
    bool operator==(const Key&)const=default;
};
struct Impact {
    Id weapon{},joint{};
    Vec point{},ray{};
    hits::HealthChange hp{};
    Family family{};
    bool located{};
    bool operator==(const Impact&)const=default;
};
inline bool Geometry(const Impact& i){
    return std::all_of(i.point.begin(),i.point.end(),[](float v){return std::isfinite(v)&&std::abs(v)<=12;})&&
        std::abs(enemy_wound_native::Dot(i.ray,i.ray)-1.f)<.02f;
}
inline bool Valid(const Impact& i){
    return i.weapon&&i.family>=Family::Infected&&i.family<=Family::Human&&i.hp.Valid()&&
        (i.located?Geometry(i):(i.point==Vec{}&&i.ray==Vec{}));
}
inline constexpr Id BulletMask=enemy_wound_blood::Sid("bm-bullet-wound-cloth");
struct MaskPair {Id key{},value{};bool operator==(const MaskPair&)const=default;};
constexpr unsigned MaxMaskParams=10;
inline bool MaskScalar(MaskPair pair){
    using enemy_wound_blood::Sid;
    constexpr std::array keys{Sid("posU"),Sid("posV"),Sid("index"),Sid("pos-u"),Sid("pos-v"),Sid("scale"),Sid("opacity"),
        Sid("rotation"),Sid("rateMult"),Sid("gravMult"),Sid("emitLife"),Sid("thickness"),Sid("spriteScale"),
        Sid("offsetX"),Sid("offsetY"),Sid("offsetZ"),Sid("offset-x"),Sid("offset-y"),Sid("offset-z")};
    return std::find(keys.begin(),keys.end(),pair.key)!=keys.end()&&pair.value<=UINT32_MAX&&
        std::isfinite(std::bit_cast<float>(static_cast<std::uint32_t>(pair.value)));
}
struct Skin {
    Id group{},joint{};
    enemy_wound_blood::Quad point{},rotation{};
    unsigned count{};std::array<MaskPair,MaxMaskParams> params{};
    bool operator==(const Skin&)const=default;
};
inline bool Valid(const Skin& s){
    return s.group==BulletMask&&s.joint&&enemy_wound_blood::Bounded(s.point,12)&&enemy_wound_blood::Rotation(s.rotation)&&
        s.count<=MaxMaskParams&&std::all_of(s.params.begin(),s.params.begin()+s.count,MaskScalar);
}
struct Component {
    Kind kind{};
    Outcome stock{};
    Skin skin{};
    hit_candidates::Recipe candidate{};
    bool Blood()const{return kind==Kind::Blood||kind==Kind::BurstRequest||kind==Kind::Candidate;}
    bool Derived()const{return kind==Kind::BurstRequest||kind==Kind::MaskRequest;}
};
inline Component Captured(const Outcome& o){return {o.index()?Kind::Blood:Kind::Injury,o};}
inline bool Valid(const Component& c){
    if(c.kind==Kind::Candidate)return hit_candidates::Valid(c.candidate);
    if(c.kind==Kind::Skin)return Valid(c.skin);
    if(c.Derived())return true;
    return (c.kind==Kind::Injury||c.kind==Kind::Blood)&&c.stock.index()==unsigned(c.kind)&&enemy_wounds::Valid(c.stock);
}
constexpr unsigned MaxComponents=64, WindowMs=40;
inline bool Complete(std::vector<Component>& parts){
    const bool spray=std::any_of(parts.begin(),parts.end(),[](const Component& c){
        return c.kind==Kind::Blood&&std::get<1>(c.stock).kind==enemy_wound_blood::Kind::Spray;
    });
    if(!spray)parts.push_back({Kind::BurstRequest});
    return parts.size()<=MaxComponents;
}
struct Packet {
    Key key{};
    Impact impact{};
    std::array<Id,2> seats{};
    unsigned ordinal{},total{},age{};
    Id digest{};
    bool ack{};
    Component part{};
    Id localStart{}; // Receiver clock estimate. Never serialized.
};
inline enemy_wound_blood::Quad Facing(Vec ray){
    // Rotate the emitter's forward axis onto the measured incoming direction.
    const float w=1.f+ray[2];
    if(w<.000001f)return {0,1,0,0};
    const float norm=std::sqrt(w*w+ray[0]*ray[0]+ray[1]*ray[1]);
    return {-ray[1]/norm,ray[0]/norm,0,w/norm};
}
template<class Blood,class Injury,class Mask> Verdict RenderComponent(const Packet& p,Blood blood,Injury injury,Mask mask){
    switch(p.part.kind){
    case Kind::Candidate:return {Decision::Refused,"candidate renderer unavailable"};
    case Kind::Blood:return blood(std::get<1>(p.part.stock));
    case Kind::Injury:return injury(std::get<0>(p.part.stock));
    case Kind::Skin:return mask(p);
    // Older senders can request a mask without witnessing a wound on their own model.
    case Kind::MaskRequest:return {Decision::Refused,"shooter supplied no stock wound"};
    case Kind::BurstRequest:{
        if(!p.impact.located)return {Decision::Refused,"missing measured burst geometry"};
        enemy_wound_blood::Fields burst{};burst.kind=enemy_wound_blood::Kind::Spray;
        burst.group=enemy_wound_blood::Sid("squib-blood");
        burst.point={p.impact.point[0],p.impact.point[1],p.impact.point[2],1};burst.rotation=Facing(p.impact.ray);
        return blood(burst);
    }}
    return {Decision::Refused,"unknown visual component"};
}

inline bool Marker(Bytes w){return w.size()>=4&&w[0]=='N'&&w[1]=='H'&&w[2]=='V'&&w[3]=='1';}
inline void Write(const Component& c,auto& put){
    put(unsigned(c.kind),1);
    if(c.kind==Kind::Candidate){
        const auto& r=c.candidate;put(r.group,8);put(r.joint,8);put(unsigned(r.owner),1);
        for(const auto& q:{r.point,r.rotation})for(float n:q)put(std::bit_cast<unsigned>(n),4);
    }else if(c.kind==Kind::Skin){
        put(c.skin.group,8);put(c.skin.joint,8);
        for(auto q:{c.skin.point,c.skin.rotation})for(float n:q)put(std::bit_cast<unsigned>(n),4);
        put(c.skin.count,1);for(unsigned n=0;n<c.skin.count;++n){put(c.skin.params[n].key,8);put(c.skin.params[n].value,4);}
    }else if(!c.Derived())std::visit([&](const auto& f){Put(f,put);},c.stock);
}
inline Id Mix(const Component& c,Id h=14695981039346656037ULL){
    auto add=[&](Id x,unsigned size){for(unsigned j=0;j<size;++j){h=(h^static_cast<unsigned char>(x))*1099511628211ULL;x>>=8;}};
    Write(c,add);return h;
}
inline Id Digest(const std::vector<Component>& parts){
    Id h=14695981039346656037ULL;for(const auto& c:parts)h=Mix(c,h);return h;
}
inline std::vector<std::uint8_t> Encode(const Packet& p){
    nr_enemy::pose::Out out;out.bytes.reserve(320);
    auto put=[&](Id n,unsigned size){out.Put(n,size);};
    const auto& k=p.key;const auto& i=p.impact;
    put(0x3156484e,4);put(p.ack,1);put(k.host,1);put(k.scope.hostBoot,8);put(k.scope.guestBoot,8);
    put(k.scope.run,4);put(k.scope.encounter,4);for(auto seat:p.seats)put(seat,8);
    put(k.target.spawner,8);put(k.target.occurrence,2);put(k.target.guestId,8);put(k.target.hostId,8);
    put(k.damage,8);put(k.generation,4);put(k.child,4);put(p.digest,8);put(p.total,1);put(p.ordinal,1);put(p.age,2);
    if(!p.ack){
        put(i.weapon,8);put(i.joint,8);put(unsigned(i.family),1);put(i.located,1);
        out.F32(i.hp.before);out.F32(i.hp.after);
        if(i.located){for(float n:i.point)out.F32(n);for(float n:i.ray)out.F32(n);}
        Write(p.part,put);
    }
    return out.bytes;
}
inline bool Decode(Bytes bytes,Packet& p){
    if(!Marker(bytes)||bytes.size()>384)return false;
    nr_enemy::pose::In in{bytes};auto get=[&](unsigned n){return in.Get(n);};
    get(4);auto ack=get(1),host=get(1);if(ack>1||host>1)return false;
    p.ack=ack!=0;auto& k=p.key;k.host=host!=0;
    k.scope={get(8),get(8),unsigned(get(4)),unsigned(get(4))};p.seats={get(8),get(8)};
    k.target={get(8),static_cast<std::uint16_t>(get(2)),get(8),get(8)};
    k.damage=get(8);k.generation=unsigned(get(4));k.child=unsigned(get(4));p.digest=get(8);
    p.total=unsigned(get(1));p.ordinal=unsigned(get(1));p.age=unsigned(get(2));
    if(!k.scope||!k.target||!k.damage||!k.generation||!p.seats[0]||!p.seats[1]||
       !p.total||p.total>MaxComponents||p.ordinal>=p.total||p.age>=enemy_wounds::LifetimeMs)return false;
    if(!p.ack){
        auto& i=p.impact;i.weapon=get(8);i.joint=get(8);i.family=Family(get(1));auto loc=get(1);if(loc>1)return false;
        i.located=loc!=0;i.hp={in.F32(),in.F32()};
        if(i.located){for(float& n:i.point)n=in.F32();for(float& n:i.ray)n=in.F32();}
        auto& c=p.part;c.kind=Kind(get(1));
        if(c.kind==Kind::Candidate){auto& f=c.candidate;f.group=get(8);f.joint=get(8);f.owner=hit_candidates::Owner(get(1));
            for(auto* q:{&f.point,&f.rotation})for(auto& n:*q)n=in.F32();}
        else if(c.kind==Kind::Skin){c.skin.group=get(8);c.skin.joint=get(8);for(auto* q:{&c.skin.point,&c.skin.rotation})for(auto& n:*q)n=in.F32();
            c.skin.count=unsigned(get(1));if(c.skin.count>MaxMaskParams)return false;
            for(unsigned n=0;n<c.skin.count;++n)c.skin.params[n]={get(8),get(4)};}
        else if(c.kind==Kind::Injury){if(!Get(c.stock.emplace<0>(),get))return false;}
        else if(c.kind==Kind::Blood){if(!Get(c.stock.emplace<1>(),get))return false;}
        if(!Valid(i)||!Valid(c))return false;
        if(c.kind==Kind::Candidate){if(p.total!=1||(k.child>>16)!=0xffff||!(k.child&65535))return false;}
        else if(k.child&&(!(k.child&65535)||(k.child>>16)>MaxComponents||!(k.child>>16)||p.total!=1||c.kind!=Kind::Blood||
           std::get<1>(c.stock).kind!=enemy_wound_blood::Kind::WorldDecal))return false;
    }else if(p.ordinal||p.age)return false;
    return in.ok&&in.at==bytes.size();
}
}
