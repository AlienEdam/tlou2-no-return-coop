#pragma once
#include "lib/enemy/types.hpp"
#include <mutex>
#include <span>
#include <cstring>

namespace standalone::hostage {
using U=std::uint64_t;
using Bytes=std::span<const std::uint8_t>;
constexpr U Lease=350;
struct Life {
    U spawner{},ordinal{},host{},guest{};
    bool operator==(const Life&)const=default;
};
struct Proof {
    Life life{};
    U generation{},number{},start{},sample{},end{};
};
struct Packet {
    U magic{0x3144484e},hostBoot{},guestBoot{},run{},room{},host{},epoch{},sent{},echo{};
    Proof proof{};
};
static_assert(sizeof(Packet)==18*8);
inline bool Marker(Bytes b){return b.size()==sizeof(Packet)+32&&!std::memcmp(b.data(),"NHD1",4);}
struct Interval {
    Proof proof{};
    U book{};
    bool Includes(Life life,U at,U generation,U binding)const{
        return proof.number&&proof.life==life&&book==binding&&proof.generation==generation&&
            at>=proof.start&&(!proof.end||at<proof.end)&&at<=proof.sample+Lease;
    }
};
class Channel {
    std::mutex lock;
    U scope{},epoch{},lastSend{},peerEpoch{},received{},peerTick{},counter{};
    std::array<Interval,32> history{};
    Proof incoming{};
    Interval remote{};
    U remoteNumber{};
public:
    void Connect(U version,U now){
        std::lock_guard guard(lock);
        if(scope==version)return;
        scope=version;epoch=now;lastSend=peerEpoch=received=peerTick=counter=remoteNumber=0;
        history={};incoming={};remote={};
    }
    Proof Pending(U version,U now){
        std::lock_guard guard(lock);
        return version==scope&&incoming.number&&!incoming.end&&now<=incoming.sample+Lease?incoming:Proof{};
    }
    void Sample(U version,U now,Life life,U generation,U book,bool peer=false,U number=0){
        std::lock_guard guard(lock);
        if(!scope||scope!=version||now<epoch)return;
        auto& row=peer?remote:history[counter%history.size()];
        auto& q=row.proof;
        if(peer&&(number!=incoming.number||incoming.end||now>incoming.sample+Lease))return;
        if(!peer&&(!received||now>received+Lease))life={};
        if(q.number&&!q.end){
            if(life==q.life&&generation==q.generation&&book==row.book&&now<=q.sample+Lease&&(!peer||number==q.number)){
                q.sample=peer?incoming.sample:now;return;
            }
            q.end=now;
            if(!peer)lastSend=0;
        }
        if(!life.spawner||!generation||!book)return;
        if(peer){
            if(number==remoteNumber&&(generation!=q.generation||book!=row.book))return;
            remoteNumber=number;
            remote={{life,generation,number,now,incoming.sample},book};
        }else{
            ++counter;history[counter%history.size()]={{life,generation,counter,now,now},book};lastSend=0;
        }
    }
    bool Held(U version,Life life,U generation,U book,bool partnerAttack,U at){
        std::lock_guard guard(lock);
        if(!scope||version!=scope||!at)return false;
        if(!partnerAttack)return !incoming.end&&remote.proof.number==incoming.number&&remote.Includes(life,at,generation,book);
        for(const auto& row:history)if(row.Includes(life,at,generation,book))return true;
        return false;
    }
    template<class Sign,class Tx> void Send(const nr_enemy::Link& link,U version,U now,Sign sign,Tx tx){
        Packet packet{};
        {
            std::lock_guard guard(lock);
            if(!version||scope!=version||now<epoch||!link.Fresh(now)||(lastSend&&now<lastSend+50))return;
            auto q=history[counter%history.size()].proof;
            if(q.sample>now||q.end>now)return;
            if(q.number&&!q.end&&now>q.sample+Lease)q.end=q.sample+Lease;
            packet={Packet{}.magic,link.hostBoot,link.joinBoot,link.run,link.encounter,link.host,epoch,now,peerTick,q};
            lastSend=now;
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
        if(!scope||scope!=version||p.epoch<peerEpoch||p.sent<=peerTick)return false;
        if(peerEpoch!=p.epoch){incoming={};remote={};remoteNumber=received=0;peerEpoch=p.epoch;}
        peerTick=p.sent;
        // The echoed local send bounds the packet age even across a same-boot reconnect.
        if(p.echo<epoch||now-p.echo>=Lease)return true;
        received=now;
        if(q.number<incoming.number||(q.number==incoming.number&&incoming.number&&
           (incoming.end||q.life!=incoming.life||q.generation!=incoming.generation)))return true;
        if(q.number&&!q.end){
            const U age=now-p.echo+(p.sent-q.sample);
            if(age>=Lease)return true;
            q.sample=now-age;
        }
        incoming=q;return true;
    }
};
inline Channel channel;
}
