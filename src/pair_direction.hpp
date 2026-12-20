#pragma once
#include "stage_priority.hpp"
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
inline constexpr U Capability=0xfa;
inline std::atomic<U> peerScope{};
constexpr U Renew=30,Lease=180;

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
    void Update(Table candidates,U now,U scope=0){
        // Preserve a current verified pair even if both seats report a pair.
        // A losing allocation must exit before it can claim again.
        for(unsigned i:{1u,0u}){
            auto& a=winners[i];auto& c=candidates[i];
            // A delayed sample can belong to a fight that already lost. Only a known loss retires it.
            bool lost{};
            const auto proof=c.until>Lease?c.until-Lease:0;
            if(c.Live(now)&&!stage_priority::decisions.AllowsDirection(scope,c.claim.Life(),i!=0,proof,&lost)){
                if(lost)retired[i]=(std::max)(retired[i],c.claim.number);
                c={};
            }
            if(!a.Live(now)||!c.Live(now)||!a.Same(c))a={};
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
            (!book||s.binding.book==book)&&stage_priority::decisions.AllowsDirection(scope,t,owner,now)?&s:nullptr;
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
struct Peer {Table seats{};U rejected{},echo{},sequence{};};
class Channel {
    std::mutex lock_;
    U epoch_{},nextSend_{},sequence_{},lastPeer_{},peerTick_{},rejected_{};
    Peer peer_{};
    struct Grant {Target life{};U until{},sent{};};
    std::array<Grant,2> offered_{};
    Table sending_{};
    std::atomic<U> active_{},guestRoot_{};
    std::atomic<Verdict> view_{};
    void Publish(const Table& table){guestRoot_=table[0].claim.guest;view_.store({active_.load(),table});}
public:
    void Connect(U scope,U now){
        if(active_.load()==scope)return;
        std::lock_guard guard(lock_);
        active_=0;epoch_=now;nextSend_=lastPeer_=peerTick_=rejected_=0;
        peer_={};sending_={};offered_={};Publish({});active_=scope;
    }
    bool MayOwn(U guest)const{return guest&&guestRoot_.load(std::memory_order_relaxed)==guest;}
    bool Active(U scope)const{return scope&&active_==scope;}
    Verdict Current(U scope)const{return Active(scope)?view_.load():Verdict{};}
    Peer Pending(U scope){std::lock_guard guard(lock_);return Active(scope)?peer_:Peer{};}
    void Commit(U scope,Table visible,Table outgoing,U denied,U seen=0,U hostNow=0){
        std::lock_guard guard(lock_);if(!Active(scope)||seen!=peer_.sequence)return;
        // Keep an outstanding grant exclusive until expiry or an echo of its withdrawal.
        if(hostNow)for(unsigned i:{0u,1u}){
            const auto& old=offered_[i];
            if(hostNow>=old.until||peer_.echo>old.sent)continue;
            if(old.life==visible[1-i].claim.Life())visible[1-i]=outgoing[1-i]={};
            if(old.life!=outgoing[i].claim.Life())outgoing[i]={};
        }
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
                if(link.host&&!stage_priority::decisions.AllowsDirection(scope,sending_[i].claim.Life(),i!=0,now))continue;
                if(link.host){
                    auto& g=offered_[i];const auto targetLife=sending_[i].claim.Life();
                    g={targetLife,(std::max)(g.life==targetLife?g.until:0,sending_[i].until),now};
                }
                p.claims[i]=sending_[i].claim;p.remaining[i]=(std::min)(Lease,sending_[i].until-now);
            }
            nextSend_=now+Renew;
        }
        std::array<std::uint8_t,sizeof(Packet)+32> bytes{};
        std::memcpy(bytes.data(),&p,sizeof(p));const auto mac=sign(Bytes(bytes).first(sizeof(p)));
        std::copy(mac.begin(),mac.end(),bytes.begin()+sizeof(p));tx(Bytes(bytes));
    }
    template<class Verify> bool Receive(Bytes b,const nr_enemy::Link& link,U scope,U now,Verify verify){
        const bool verified=Marker(b)&&link.Fresh(now)&&verify(b.first(sizeof(Packet)),b.last(32));
        std::lock_guard guard(lock_);if(!Active(scope))return false;
        const auto refuse=[&]{peer_={};sending_={};Publish({});return false;};
        if(!verified)return refuse();
        Packet p;std::memcpy(&p,b.data(),sizeof(p));
        if(p.hostBoot!=link.hostBoot||p.guestBoot!=link.joinBoot||p.run!=link.run||p.room!=link.encounter||
           p.host!=U(!link.host)||!p.sequence||!p.sent||p.echo>now||(link.host&&(p.claims[1].number||p.rejected)))return refuse();
        for(unsigned i=0;i<2;++i){
            if(!p.remaining[i]){if(p.claims[i]!=Claim{})return refuse();}
            else if(p.remaining[i]>Lease||!p.claims[i].Valid())return refuse();
        }
        if(p.claims[0].number&&(p.claims[0].number<=p.rejected||p.claims[0].Life()==p.claims[1].Life()))return refuse();
        if(p.sequence<=lastPeer_)return true;
        lastPeer_=p.sequence;peerTick_=p.sent;
        if(!p.echo||p.echo<epoch_||now-p.echo>=Lease){peer_={};if(link.host)sending_={};Publish({});return true;}
        peer_={{},p.rejected,p.echo,p.sequence};
        auto visible=view_.load().seats;
        for(unsigned i=0;i<2;++i)if(!link.host||!i){
            // The local echo predates transmission. Charge the whole interval, including transit.
            auto& s=peer_.seats[i];
            if(p.remaining[i])s={p.claims[i],{},p.echo+p.remaining[i]};
            if(!s.Live(now)||s.claim!=visible[i].claim)visible[i]={};
            if(link.host&&(!s.Live(now)||s.claim!=sending_[i].claim))sending_[i]={};
        }
        Publish(visible);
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
            host.Update({bound,peer.echo&&now<peer.echo+Lease?local.seat:Seat{}},now,scope);
            c.Commit(scope,host.winners,host.winners,host.retired[0],peer.sequence,now);
        }else{
            // An acknowledgement cannot restore a physical action that ended.
            const auto& accepted=peer.seats[0];
            Seat own=local.seat;
            if(!accepted.Live(now)||accepted.claim!=own.claim||own.claim.number<=peer.rejected||
               bound.claim.Life()==own.claim.Life())own={};
            else own.until=(std::min)(own.until,accepted.until);
            c.Commit(scope,{own,bound},{local.seat,{}},0,peer.sequence);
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
