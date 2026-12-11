#pragma once
#include "world_resources.hpp"
#include "lib/join-run/body.hpp"
#include <set>

namespace standalone::world_resources::loot {
constexpr Id Scavenge=0xf5757dd1c39e00cbULL, Dropped=0x84a6c51e953c0fafULL;
constexpr Id Domain(const char* name){
    Id h=0xcbf29ce484222325ULL;
    while(*name)h=(h^static_cast<unsigned char>(*name++))*0x100000001b3ULL;
    return h;
}
struct Enemy {
    Id spawner{};
    unsigned occurrence{};
    explicit operator bool() const{return Named(spawner)&&occurrence<=UINT16_MAX;}
};
inline Key Producer(Enemy enemy,unsigned incarnation){
    if(!enemy||!incarnation)return {};
    return {MakeAnchor(Kind::Pickup,Domain("world-loot-producer"),enemy.spawner,0,
                       {float(enemy.occurrence),0,0}),incarnation};
}
inline Anchor EnemySlots(Enemy enemy,unsigned generation){
    if(!enemy||!generation)return {};
    // These three unsigned 16-bit integers have exact float representations on both seats.
    return MakeAnchor(Kind::Pickup,Domain("world-loot-enemy"),enemy.spawner,0,
                      {float(enemy.occurrence),float(generation>>16),float(generation&0xffff)});
}
inline Enemy ReadProducer(const Key& key){
    if(!key.Valid()||key.anchor.level!=Domain("world-loot-producer"))return {};
    const auto value=std::bit_cast<float>(key.anchor.position[0]);
    if(value<0||value>UINT16_MAX||value!=std::floor(value))return {};
    const Enemy enemy{key.anchor.spawner,static_cast<unsigned>(value)};
    return Producer(enemy,key.occurrence)==key?enemy:Enemy{};
}
inline Anchor LooseSlots(const std::array<float,3>& point){
    return MakeAnchor(Kind::Pickup,Domain("world-loot-runtime"),Dropped,0,point);
}
inline Anchor ScavengeSpot(const std::array<float,3>& point){
    return MakeAnchor(Kind::Pickup,Domain("world-loot-placement"),Scavenge,0,point);
}
inline Key ContainerChild(Key box){
    // The stock openable persists one child and holds its process handle.
    if(!box.Valid()||box.anchor.kind!=Kind::Container)return {};
    box.anchor.kind=Kind::Pickup;
    box.anchor.level=box.anchor.level?box.anchor.level:Domain("world-loot-container");
    box.anchor.spawner=(box.anchor.spawner^Domain("world-loot-container-child"));
    return box;
}
struct Contents {
    Id item{},art{},bundle{};
    int amount{},ammo{};
    bool operator==(const Contents&) const=default;
    bool Valid() const{return Named(item)&&amount>=-1&&ammo>=-1;}
};
enum class Type : unsigned {Offer=1,Poll,World,Box,Generation,NeedGeneration,PersonalOffer};
struct Entry {
    Type type{};
    Key key{};
    Contents contents{};
    native_join::Body pose{};
    unsigned generation{};
    bool operator==(const Entry& b) const{
        return type==b.type&&key==b.key&&contents==b.contents&&pose.v==b.pose.v&&generation==b.generation;
    }
    bool Valid() const{
        if(!key.Valid())return false;
        if(type==Type::World)return key.anchor.kind==Kind::Pickup&&contents.Valid()&&native_join::ValidBody(pose)&&!generation;
        if(pose.v!=native_join::Body{}.v)return false;
        if(type==Type::Box)return key.anchor.kind==Kind::Container&&!generation&&
            (contents==Contents{}||(contents.Valid()&&!contents.bundle&&!contents.ammo&&contents.amount>0));
        return type==Type::Generation&&ReadProducer(key)&&generation&&contents==Contents{};
    }
};
// The guest acknowledges a contiguous prefix. Rows are immutable for this encounter,
// including host choices made before pairing and the empty result of opening a drawer.
class Catalog {
    std::map<std::pair<Type,Key>,std::size_t> index_;
    std::vector<Entry> entries_;
    Room room_{};
    Pair pair_{};
    bool host_{},peer_{},linked_{},personal_{};
    std::size_t acknowledged_{};
    Id receiptFloor_{};
public:
    void Link(Room room,Pair pair,bool host,bool linked){
        if(host!=host_||(room!=room_&&!room.Signs(room_))){index_.clear();entries_.clear();acknowledged_=0;receiptFloor_=0;}
        if(host!=host_||pair!=pair_){
            peer_=false;personal_=false;acknowledged_=0;receiptFloor_=0;
            if(!host){index_.clear();entries_.clear();}
        }
        room_=room;pair_=pair;host_=host;linked_=linked&&bool(pair);
    }
    void Offer(){if(linked_)peer_=true;}
    void PersonalOffer(){if(linked_)personal_=true;}
    bool Personal() const{return linked_&&peer_&&personal_;}
    bool Enabled() const{return peer_;}
    bool Linked() const{return linked_;}
    const auto& Rows() const{return entries_;}
    const Entry* Find(Type type,const Key& key) const{
        auto it=index_.find({type,key});return it==index_.end()?nullptr:&entries_[it->second];
    }
    bool Publish(const Entry& e){
        if(!host_||!room_||!e.Valid())return false;
        auto [it,added]=index_.emplace(std::make_pair(e.type,e.key),entries_.size());
        if(added)entries_.push_back(e);
        return added||entries_[it->second]==e;
    }
    bool Ack(Id n){
        if(!host_||!peer_||n>entries_.size())return false;
        acknowledged_=std::max(acknowledged_,static_cast<std::size_t>(n));return true;
    }
    std::size_t Acked() const{return acknowledged_;}
    Id ReceiptFloor() const{return receiptFloor_;}
    void RequireReceipts(Id floor){receiptFloor_=std::max(receiptFloor_,floor);}
    bool Accept(Id sequence,const Entry& e){
        if(host_||!peer_||!e.Valid()||!sequence||sequence>entries_.size()+1)return false;
        if(sequence<=entries_.size())return entries_[sequence-1]==e;
        if(!index_.emplace(std::make_pair(e.type,e.key),entries_.size()).second)return false;
        entries_.push_back(e);return true;
    }
};
}
