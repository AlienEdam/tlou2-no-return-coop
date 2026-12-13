#pragma once
#include "stage_priority.hpp"
#include "lib/enemy/pose_wire.hpp"
#include <span>

namespace standalone::stage_priority {
using Bytes=std::span<const std::uint8_t>;
constexpr unsigned Header=37, RowBytes=81, Mac=32;
inline bool Marker(Bytes b){return b.size()>=Header+Mac&&b[0]=='N'&&b[1]=='S'&&b[2]=='P'&&b[3]=='1';}
struct Publisher {Id scope{},sent{},sequence{},lastActive{};};
inline Publisher publisher;
template<class Link,class Sign,class Tx>
void Send(const Link& link,Id scope,Id now,Sign sign,Tx tx){
    if(!scope||!link.host||!link.Fresh(now))return;
    auto& p=publisher;
    if(p.scope!=scope)p={scope};
    if(now<p.sent||now-p.sent<40)return;
    p.sent=now;
    const auto entries=decisions.Snapshot(scope,now);
    unsigned count{};
    for(const auto& e:entries)if(e.through)++count;
    if(count)p.lastActive=now;
    else if(!p.lastActive||now-p.lastActive>Lifetime)return;
    nr_enemy::pose::Out out;out.Put(0x3150534e,4);
    out.Put(link.hostBoot,8);out.Put(link.joinBoot,8);out.Put(link.run,4);out.Put(link.encounter,4);
    out.Put(++p.sequence,8);out.Put(count,1);
    for(const auto& e:entries)if(e.through){
        const auto& v=e.verdict;
        out.Put(v.target.spawner,8);out.Put(v.target.occurrence,2);out.Put(v.target.hostId,8);out.Put(v.target.guestId,8);
        out.Put(v.wire,8);out.Put(v.partnerEpisode,8);out.Put(v.enemyEpisode,8);out.Put(v.enemyMove,8);
        out.Put(v.partnerStart,8);out.Put(v.enemyStart,8);out.Put(v.partnerGeneration,4);out.Put(unsigned(v.winner()),1);out.Put(e.through-now,2);
    }
    const auto tag=sign(Bytes(out.bytes));out.bytes.insert(out.bytes.end(),tag.begin(),tag.end());tx(Bytes(out.bytes));
}
template<class Link,class Verify>
bool Receive(Bytes data,const Link& link,Id scope,Id now,Verify verify){
    if(!Marker(data)||!scope||link.host||!link.Fresh(now))return false;
    const auto payload=data.first(data.size()-Mac);
    const unsigned count=data[Header-1];
    if(count>16||payload.size()!=Header+count*RowBytes||!verify(payload,data.last(Mac)))return false;
    nr_enemy::pose::In in{payload};in.Get(4);
    if(in.Get(8)!=link.hostBoot||in.Get(8)!=link.joinBoot||in.Get(4)!=link.run||in.Get(4)!=link.encounter)return false;
    const auto sequence=in.Get(8);in.Get(1);
    std::array<Entry,16> entries{};
    for(unsigned i=0;i<count;++i){
        auto& e=entries[i];auto& v=e.verdict;
        v.target.spawner=in.Get(8);v.target.occurrence=static_cast<std::uint16_t>(in.Get(2));
        v.target.hostId=in.Get(8);v.target.guestId=in.Get(8);
        v.wire=in.Get(8);v.partnerEpisode=in.Get(8);v.enemyEpisode=in.Get(8);v.enemyMove=in.Get(8);
        v.partnerStart=in.Get(8);v.enemyStart=in.Get(8);v.partnerGeneration=static_cast<std::uint32_t>(in.Get(4));
        const auto winner=in.Get(1),life=in.Get(2);
        if(!v.target||!v.wire||!v.partnerEpisode||!v.enemyMove||v.winner()==Winner::Unknown||
           winner!=unsigned(v.winner())||!life||life>Lifetime)return false;
        e.through=now+life;
    }
    return in.ok&&in.at==payload.size()&&decisions.Receive(scope,sequence,entries);
}
}

