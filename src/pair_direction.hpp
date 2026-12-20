#pragma once
#include "hit_types.hpp"
#include "lib/enemy/types.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <cstring>
#include <mutex>
#include <span>

namespace standalone::pair_direction {
using U=std::uint64_t;
using Bytes=std::span<const std::uint8_t>;
using Target=hits::Target;
inline constexpr U Capability=0xf9;
inline std::atomic<U> peerScope{};
constexpr U Renew=30,Lease=180,RoundTrip=350;

// Each physical player can drive at most one two-person action. Numbers
// belong to the source seat. A continuation keeps the original number.
struct Claim {
    U spawner{},ordinal{},guest{},host{},generation{},number{};
    Target Life()const{return {spawner,static_cast<std::uint16_t>(ordinal),guest,host};}
    bool Valid()const{return number&&generation&&generation<=UINT32_MAX&&ordinal<128&&bool(Life());}
    bool operator==(const Claim&)const=default;
};
struct Binding {
    U handle{},generation{},book{};
    bool operator==(const Binding&)const=default;
    explicit operator bool()const{return handle&&generation&&book;}
};
struct Seat {
    Claim claim{};
    Binding binding{};
    U until{};
    bool Live(U now)const{return claim.number&&now<until;}
    bool Same(const Seat& b)const{return claim==b.claim&&binding==b.binding;}
};
enum class Read {Unknown, Released, Paired};
struct Observation {Read state{};Target target{};Binding binding{};};
struct Source {
    Seat seat{};
    U next{};
    void Sample(Observation s,U now){
        if(!seat.Live(now)||s.state==Read::Released)seat={};
        if(s.state!=Read::Paired||!s.target||!s.binding)return;
        if(seat.claim.Life()!=s.target||seat.binding!=s.binding){
            const auto& t=s.target;
            seat={{t.spawner,t.occurrence,t.guestId,t.hostId,s.binding.generation,++next},s.binding};
        }
        seat.until=now+Lease;
    }
};
using Table=std::array<Seat,2>; // guest, host
struct Arbiter {
    Table winners{};
    std::array<U,2> retired{};
    void Update(const Table& candidates,U now){
        // Preserve a current verified pair even if both seats report a pair.
        // A losing allocation must exit before it can claim again.
        for(unsigned i:{1u,0u}){
            auto& a=winners[i];const auto& c=candidates[i];
            if(a.claim.number&&(!c.Live(now)||!a.Same(c))){
                retired[i]=(std::max)(retired[i],a.claim.number);a={};
            }
        }
        for(unsigned i:{1u,0u}){
            const auto& c=candidates[i];
            if(!c.Live(now)||c.claim.number<=retired[i])continue;
            if(winners[1-i].claim.Life()==c.claim.Life())retired[i]=c.claim.number;
            else winners[i]=c;
        }
    }
};
struct Verdict {
    U scope{};
    Table seats{};
    // Filter a single life. Never use a body address as a life identifier.
    const Seat* Find(U version,bool owner,Target t,U now,U generation=0,U handle=0,U book=0)const{
        const auto& s=seats[owner];
        return version&&version==scope&&s.Live(now)&&s.claim.Life()==t&&
            (!generation||s.binding.generation==generation)&&(!handle||s.binding.handle==handle)&&
            (!book||s.binding.book==book)?&s:nullptr;
    }
};
// Full state replaces a lost END. The echo bounds time in flight without
// comparing clocks from different PCs. Only the host can send a decision.
struct Packet {
    U magic{0x3144504e},hostBoot{},guestBoot{},run{},room{},host{},sequence{},sent{},echo{};
    std::array<Claim,2> claims{};
    std::array<U,2> remaining{};
    U rejected{};
};
static_assert(sizeof(Packet)==24*sizeof(U));
inline bool Marker(Bytes b){return b.size()==sizeof(Packet)+32&&!std::memcmp(b.data(),"NPD1",4);}
struct Peer {Table seats{};U rejected{};};
class Channel {
    std::mutex lock_;
    U epoch_{},nextSend_{},sequence_{},lastPeer_{},peerTick_{};
    Peer peer_{};
    Table sending_{};
    U rejected_{};
    std::atomic<U> active_{},guestRoot_{};
    std::array<std::atomic<Seat>,2> view_{};
    std::atomic<U> stamp_{};
    void Publish(const Table& table){
        ++stamp_;guestRoot_=table[0].claim.guest;view_[0].store(table[0]);view_[1].store(table[1]);++stamp_;
    }
public:
    void Connect(U scope,U now){
        if(active_.load()==scope)return;
        std::lock_guard guard(lock_);
        active_=0;epoch_=now;nextSend_=lastPeer_=peerTick_=rejected_=0;
        peer_={};sending_={};Publish({});active_=scope;
    }
    bool MayOwn(U guest)const{return guest&&guestRoot_.load(std::memory_order_relaxed)==guest;}
    bool Active(U scope)const{return scope&&active_==scope;}
    Verdict Current(U scope)const{
        if(!Active(scope))return {};
        for(unsigned i=0;i<3;++i){
            const auto before=stamp_.load();
            if(before&1)continue;
            Verdict v{scope,{view_[0].load(),view_[1].load()}};
            if(before==stamp_.load()&&Active(scope))return v;
        }
        return {};
    }
    Peer Pending(U scope){
        std::lock_guard guard(lock_);return Active(scope)?peer_:Peer{};
    }
    void Commit(U scope,const Table& visible,const Table& outgoing,U denied){
        std::lock_guard guard(lock_);if(!Active(scope))return;
        if(!outgoing[0].Same(sending_[0])||!outgoing[1].Same(sending_[1])||denied!=rejected_)nextSend_=0;
        sending_=outgoing;rejected_=denied;Publish(visible);
    }
    template<class Sign,class Tx> void Send(const nr_enemy::Link& link,U scope,U now,Sign sign,Tx tx){
        Packet p{};
        {
            std::lock_guard guard(lock_);
            if(!Active(scope)||!link.Fresh(now)||now<epoch_||now<nextSend_)return;
            p.hostBoot=link.hostBoot;p.guestBoot=link.joinBoot;p.run=link.run;p.room=link.encounter;
            p.host=link.host;p.sequence=++sequence_;p.sent=now;p.echo=peerTick_;p.rejected=rejected_;
            for(unsigned i=0;i<2;++i)if(sending_[i].Live(now)){
                p.claims[i]=sending_[i].claim;p.remaining[i]=(std::min)(Lease,sending_[i].until-now);
            }
            nextSend_=now+Renew;
        }
        std::array<std::uint8_t,sizeof(Packet)+32> bytes{};
        std::memcpy(bytes.data(),&p,sizeof(p));const auto mac=sign(Bytes(bytes).first(sizeof(p)));
        std::copy(mac.begin(),mac.end(),bytes.begin()+sizeof(p));tx(Bytes(bytes));
    }
    template<class Verify> bool Receive(Bytes b,const nr_enemy::Link& link,U scope,U now,Verify verify){
        if(!Marker(b)||!link.Fresh(now)||!verify(b.first(sizeof(Packet)),b.last(32)))return false;
        Packet p;std::memcpy(&p,b.data(),sizeof(p));
        if(p.hostBoot!=link.hostBoot||p.guestBoot!=link.joinBoot||p.run!=link.run||p.room!=link.encounter||
           p.host!=U(!link.host)||!p.sequence||!p.sent||p.echo>now||(link.host&&(p.claims[1].number||p.rejected)))return false;
        for(unsigned i=0;i<2;++i){
            if(!p.remaining[i]){if(p.claims[i]!=Claim{})return false;}
            else if(p.remaining[i]>Lease||!p.claims[i].Valid())return false;
        }
        if(p.claims[0].number&&(p.claims[0].number<=p.rejected||p.claims[0].Life()==p.claims[1].Life()))return false;
        std::lock_guard guard(lock_);
        if(!Active(scope))return false;
        if(p.sequence<=lastPeer_)return true;
        lastPeer_=p.sequence;peerTick_=p.sent;
        if(p.echo<epoch_||now-p.echo>=RoundTrip)return true;
        peer_={};peer_.rejected=p.rejected;
        for(unsigned i=0;i<2;++i)if(p.remaining[i])
            peer_.seats[i]={p.claims[i],{},(std::min)(now+p.remaining[i],p.echo+RoundTrip)};
        return true;
    }
};
inline Channel channel;

// Only the serialized script callback may sample the controllers or resolve a
// remote life. Publish the handle generation, never a pointer to a moving body.
struct Coordinator {
    U version{};
    Source local{};
    Arbiter host{};
    Seat bound{};
    U invalid{};
    template<class Resolve> void Tick(Channel& c,U scope,bool isHost,U now,Observation proof,Resolve resolve){
        if(!c.Active(scope))return;
        if(version!=scope){*this={};version=scope;}
        local.Sample(proof,now);
        const auto peer=c.Pending(scope);
        auto incoming=peer.seats[!isHost];
        if(incoming.Live(now)&&incoming.claim.number>invalid){
            const auto sample=resolve(incoming.claim.Life());
            if(sample.state==Read::Released||(sample.state==Read::Paired&&bound.claim.number==incoming.claim.number&&
               (bound.claim!=incoming.claim||bound.binding!=sample.binding))){
                invalid=incoming.claim.number;bound={};
            }else if(sample.state==Read::Paired&&sample.binding){
                incoming.binding=sample.binding;bound=incoming;
            }else if(bound.claim!=incoming.claim||!bound.Live(now))bound={};
            else bound.until=(std::min)(bound.until,incoming.until);
        }else bound={};
        if(isHost){
            host.Update({bound,local.seat},now);
            c.Commit(scope,host.winners,host.winners,host.retired[0]);
        }else{
            // An acknowledgement cannot restore a physical action that ended.
            const auto& accepted=peer.seats[0];
            Seat own=local.seat;
            if(!accepted.Live(now)||accepted.claim!=own.claim||own.claim.number<=peer.rejected||
               bound.claim.Life()==own.claim.Life())own={};
            else own.until=(std::min)(own.until,accepted.until);
            c.Commit(scope,{own,bound},{local.seat,{}},0);
        }
    }
};
inline Coordinator coordinator;
inline bool Directs(U scope,bool owner,Target t,U now,U generation=0,U handle=0,U book=0){
    return channel.Current(scope).Find(scope,owner,t,now,generation,handle,book)!=nullptr;
}
template<class Map> bool GuestRoot(const Map& m,U now){
    if constexpr(requires{m.handle;})
        return channel.MayOwn(m.id)&&m.generation&&m.handle&&Directs(m.scope,false,
            {m.spawner,m.occurrence,m.id,m.peerId},now,m.generation,m.handle);
    else return false;
}
}