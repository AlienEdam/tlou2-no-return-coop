#pragma once
#include "lib/enemy/types.hpp"
#include "knee_reaction.hpp"
#include <mutex>
#include <atomic>
#include <span>
#include <cstring>

namespace standalone::hostage {
using U=std::uint64_t;
using Bytes=std::span<const std::uint8_t>;
constexpr U Renew=30,Lease=125,EchoLimit=300;
struct Life {
    U spawner{},ordinal{},host{},guest{};
    bool operator==(const Life&)const=default;
};
struct Proof {Life life{};U generation{},number{},start{},sample{},end{};};
struct Packet {
    U magic{0x3144484e},hostBoot{},guestBoot{},run{},room{},host{},epoch{},sent{},echo{};
    Proof proof{};
};
static_assert(sizeof(Packet)==18*8);
inline bool Marker(Bytes b){return b.size()==sizeof(Packet)+32&&!std::memcmp(b.data(),"NHD1",4);}
class Channel {
    std::mutex lock;
    Proof local{},incoming{};
    U scope{},epoch{},nextSend{},peerEpoch{},peerTick{},localBook{},generation{},book{};
    bool mirrored{};
    std::atomic<U> until{},body{};
public:
    U PeerTick(U version){std::lock_guard guard(lock);return scope==version?peerTick:0;}
    void Connect(U version,U now){
        std::lock_guard guard(lock);
        if(scope==version)return;
        scope=version;epoch=now;nextSend=peerEpoch=peerTick=localBook=generation=book=0;
        local=incoming={};mirrored=false;until=body=0;
    }
    void Sample(U version,U now,Life life={},U gen=0,U binding=0,bool bridge=false){
        std::lock_guard guard(lock);
        if(!scope||version!=scope||now<epoch)return;
        const bool active=local.number&&!local.end;
        if(active&&life==local.life&&gen==local.generation&&binding==localBook&&now<local.sample+Lease){
            if(!bridge)local.sample=now;
            return;
        }
        if(bridge||!life.spawner||!gen||!binding){
            if(!active)return;
            local.end=now;
        }else{
            local={life,gen,local.number+1,now,now};localBook=binding;
            knee_reaction::OwnershipScan::Arrival({scope,life.spawner,life.ordinal,life.host,life.guest});
        }
        nextSend=0;
    }
    bool WoundFree(U version,U now,Life target,bool* busy=nullptr){
        std::unique_lock guard(lock,std::try_to_lock);
        if(busy)*busy=!guard;
        return guard&&version&&version==scope&&!(local.number&&!local.end&&local.life==target)&&
               !(now<until&&incoming.life==target);
    }
    Proof Pending(U version,U now){
        std::lock_guard guard(lock);
        return scope==version&&now<until?incoming:Proof{};
    }
    U Target(U now=::GetTickCount64())const{return now<until.load()?body.load():0;}
    void Bind(U version,const Proof& q,U actor=0,U gen=0,U binding=0,bool held=false,bool free=false){
        std::lock_guard guard(lock);
        if(scope!=version||q.number!=incoming.number||q.start!=incoming.start||incoming.end)return;
        if(!actor){body=0;return;}
        if((generation&&(generation!=gen||book!=binding))||(mirrored&&free)){
            incoming.end=1;until=body=0;return;
        }
        generation=gen;book=binding;mirrored|=held;body=actor;
    }
    bool Held(U version,U actor,Life life,U gen,U binding,U now){
        std::lock_guard guard(lock);
        return actor&&Target(now)==actor&&scope==version&&incoming.life==life&&generation==gen&&book==binding;
    }
    template<class Sign,class Tx> void Send(const nr_enemy::Link& link,U version,U now,Sign sign,Tx tx){
        Packet packet{};
        {
            std::lock_guard guard(lock);
            if(!version||scope!=version||now<epoch||!link.Fresh(now)||local.sample>now||local.end>now||now<nextSend)return;
            if(local.number&&!local.end&&now>=local.sample+Lease)local.end=now;
            packet={Packet{}.magic,link.hostBoot,link.joinBoot,link.run,link.encounter,link.host,epoch,now,peerTick,local};
            nextSend=now+(!nextSend&&local.number?1:Renew);
        }
        std::array<std::uint8_t,sizeof(Packet)+32> bytes{};
        std::memcpy(bytes.data(),&packet,sizeof(packet));
        auto mac=sign(Bytes(bytes).first(sizeof(packet)));
        std::copy(mac.begin(),mac.end(),bytes.begin()+sizeof(packet));tx(Bytes(bytes));
    }
    template<class Verify> bool Receive(Bytes b,const nr_enemy::Link& link,U version,U now,Verify verify){
        if(!Marker(b)||!link.Fresh(now)||!verify(b.first(sizeof(Packet)),b.last(32)))return false;
        Packet p;std::memcpy(&p,b.data(),sizeof p);
        auto q=p.proof;
        if(p.magic!=Packet{}.magic||p.hostBoot!=link.hostBoot||p.guestBoot!=link.joinBoot||p.run!=link.run||
           p.room!=link.encounter||p.host!=U(!link.host)||!p.epoch||p.sent<p.epoch||p.echo>now)return false;
        if(q.number&&(!q.life.spawner||!q.life.host||!q.life.guest||!q.generation||q.start<p.epoch||
           q.start>q.sample||q.sample>p.sent||(q.end&&(q.end<q.sample||q.end>p.sent))))return false;
        std::lock_guard guard(lock);
        if(!scope||scope!=version||p.epoch<peerEpoch||p.sent<peerTick)return false;
        if(peerEpoch!=p.epoch){incoming={};until=body=0;peerEpoch=p.epoch;}
        // A transition can share a clock tick with the preceding heartbeat.
        if(p.sent==peerTick&&q.number<=incoming.number&&!(q.end&&!incoming.end))return false;
        peerTick=p.sent;
        if(p.echo<epoch||now-p.echo>=EchoLimit||q.number<incoming.number)return true;
        if(q.number!=incoming.number){body=generation=book=0;mirrored=false;}
        else if(incoming.end||q.life!=incoming.life||q.generation!=incoming.generation||q.start!=incoming.start)return true;
        incoming=q;
        if(q.number&&!q.end)knee_reaction::OwnershipScan::Arrival(
            {scope,q.life.spawner,q.life.ordinal,q.life.host,q.life.guest});
        const U age=p.sent-q.sample;
        until=q.number&&!q.end&&age<Lease?(std::min)(now+Lease-age,p.echo+EchoLimit):0;
        return true;
    }
};
inline Channel channel;
}
