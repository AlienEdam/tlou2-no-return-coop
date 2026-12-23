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
inline constexpr U Capability=0xfd;
inline std::atomic<U> peerScope{};
constexpr U Renew=30,Lease=180;

// Each physical player can drive at most one two-person action. Numbers
// belong to the source seat. A continuation keeps the original number.
struct Claim {
    U spawner{},ordinal{},guest{},host{},generation{},number{},started{};
    Target Life()const{return {spawner,static_cast<std::uint16_t>(ordinal),guest,host};}
    bool Valid()const{return number&&started&&generation&&generation<=UINT32_MAX&&ordinal<128&&bool(Life());}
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
    U until{},start{},approval{};
    bool Allowed(U scope,bool host)const{
        return stage_priority::decisions.AllowsDirection(scope,claim.Life(),host,start);
    }
    bool Live(U now)const{return claim.number&&now<until;}
    bool Same(const Seat& b)const{return claim==b.claim&&binding==b.binding;}
};
enum class Read {Unknown, Released, Paired};
// Local evidence only. A pending proposal can identify a draw before
// approval arrives. It never grants ownership or goes into a packet.
struct ControllerAction {
    U instance{},generation{};
    bool operator==(const ControllerAction&)const=default;
};
struct Performers {
    U enemy{},player{},playerId{},playerGeneration{},move{};
    ControllerAction playerAction{},enemyAction{};
    bool SamePair(const Performers& other)const{
        return enemy==other.enemy&&player==other.player&&playerId==other.playerId&&
               playerGeneration==other.playerGeneration;
    }
    bool Controls(ControllerAction current)const{
        return current.instance&&current.generation&&(current==playerAction||current==enemyAction);
    }
};
struct Observation {Read state{};Target target{};Binding binding{};Performers actors{};};
struct Source {
    Seat seat{};
    U next{};
    Performers actors{};
    void Sample(Observation s,U now){
        // Expiry ends display, not the fight. Only a witnessed exit or a
        // different binding can give the next claim a new start.
        if(s.state==Read::Released){seat={};actors={};}
        if(s.state!=Read::Paired||!s.target||!s.binding)return;
        if(seat.claim.Life()!=s.target||seat.binding!=s.binding){
            const auto& t=s.target;
            seat={{t.spawner,t.occurrence,t.guestId,t.hostId,s.binding.generation,++next,now},s.binding,0,now};
        }
        seat.until=now+Lease;actors=s.actors;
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
            if(c.Live(now)&&!c.Allowed(scope,i!=0))c={};
            if(!a.Live(now)||!c.Live(now)||!a.Same(c))a={};
        }
        // Both starts are now on the host clock. A verified continuing
        // assignment is already committed, even if a competing packet is late.
        const auto first=candidates[0].start&&candidates[1].start&&candidates[0].start<candidates[1].start?0u:1u;
        for(unsigned i:{first,1-first}){
            const auto& c=candidates[i];
            if(!c.Live(now)||c.claim.number<=retired[i])continue;
            if(winners[1-i].claim.Life()==c.claim.Life())retired[i]=c.claim.number;
            else winners[i]=c;
        }
    }
};
struct GuestAction {
    Target target{};
    U number{},until{};
    Binding binding{};
    Performers actors{};
    template<class Map> bool Matches(const Map& m,U book,U now)const{
        return number&&now<until&&binding==Binding{m.handle,m.generation,book}&&actors.enemy==m.actor&&actors.player&&
            actors.playerId&&actors.playerGeneration&&actors.move&&target==Target{m.spawner,m.occurrence,m.id,m.peerId};
    }
};
struct Verdict {
    U scope{};
    Table seats{};
    GuestAction proposal{};
    // Filter a single life. Never use a body address as a life identifier.
    bool BlocksCopy(U version,bool localHost,Target t,U now,U generation,U handle,U book)const{
        // The signed copy would drive the opposite seat. A claim for a
        // different handle or occurrence cannot veto the current body.
        return generation&&handle&&book&&Find(version,localHost,t,now,generation,handle,book);
    }
    const Seat* Find(U version,bool owner,Target t,U now,U generation=0,U handle=0,U book=0)const{
        const auto& s=seats[owner];
        return version&&version==scope&&s.Live(now)&&s.claim.Life()==t&&
            (!generation||s.binding.generation==generation)&&(!handle||s.binding.handle==handle)&&
            (!book||s.binding.book==book)&&s.Allowed(scope,owner)?&s:nullptr;
    }
};
// One physical guest proposal, or the host's complete decision. Echo
// acknowledges withdrawal only. Each sender dates its own positive samples.
struct Packet {
    U magic{0x3244504e},hostBoot{},guestBoot{},run{},room{},host{},sequence{},sent{},echo{};
    std::array<Claim,2> claims{};
    std::array<U,2> remaining{};
    U rejected{};
};
static_assert(sizeof(Packet)==26*sizeof(U));
inline bool Marker(Bytes b){return b.size()==sizeof(Packet)+32&&!std::memcmp(b.data(),"NPD2",4);}
struct Peer {Table seats{};U rejected{},echo{},sequence{};};
class Channel {
    std::mutex lock_;
    U epoch_{},nextSend_{},sequence_{},lastPeer_{},peerTick_{},mappedTick_{},rejected_{};
    Peer peer_{};
    struct Grant {Target life{};U sent{};};
    std::array<Grant,2> offered_{};
    Table sending_{};
    std::atomic<U> active_{},guestRoot_{},reset_{};
    std::atomic<Verdict> view_{};
    Performers actors_{};
    void Publish(const Table& table){
        const auto& s=sending_[0];
        guestRoot_=table[0].claim.guest;
        view_.store({active_.load(),table,{s.claim.Life(),s.claim.number,s.until,s.binding,actors_}});
    }
public:
    void Connect(U scope,U now){
        if(active_.load()==scope)return;
        std::lock_guard guard(lock_);
        active_=0;epoch_=now;nextSend_=lastPeer_=peerTick_=mappedTick_=rejected_=0;++reset_;
        peer_={};sending_={};actors_={};offered_={};Publish({});active_=scope;
    }
    U Epoch()const{return reset_.load();}
    bool MayOwn(U guest)const{return guest&&guestRoot_.load(std::memory_order_relaxed)==guest;}
    bool Active(U scope)const{return scope&&active_==scope;}
    Verdict Current(U scope)const{return Active(scope)?view_.load():Verdict{};}
    Peer Pending(U scope){std::lock_guard guard(lock_);return Active(scope)?peer_:Peer{};}
    void Commit(U scope,Table visible,Table outgoing,U denied,U seen=0,U hostNow=0,Performers actors={}){
        std::lock_guard guard(lock_);if(!Active(scope)||seen!=peer_.sequence)return;
        // An asymmetric route can make the guest's estimate outlast ours.
        // Only an echo of a later snapshot proves the old grant was withdrawn.
        if(hostNow)for(unsigned i:{0u,1u}){
            const auto& old=offered_[i];
            if(!old.life||peer_.echo>old.sent)continue;
            if(old.life==visible[1-i].claim.Life())visible[1-i]=outgoing[1-i]={};
            if(old.life!=outgoing[i].claim.Life())outgoing[i]={};
        }
        if(!outgoing[0].Same(sending_[0])||!outgoing[1].Same(sending_[1])||denied!=rejected_)nextSend_=0;
        sending_=outgoing;actors_=actors;rejected_=denied;Publish(visible);
    }
    template<class Sign,class Tx> void Send(const nr_enemy::Link& link,U scope,U now,Sign sign,Tx tx){
        Packet p{};
        {
            std::lock_guard guard(lock_);
            if(!Active(scope)||!link.Fresh(now)||now<epoch_||now<nextSend_)return;
            p.hostBoot=link.hostBoot;p.guestBoot=link.joinBoot;p.run=link.run;p.room=link.encounter;
            p.host=link.host;p.sequence=++sequence_;p.sent=now;p.echo=peerTick_;p.rejected=rejected_;
            for(unsigned i=0;i<2;++i)if(sending_[i].Live(now)){
                const auto& s=sending_[i];
                if(link.host&&!s.Allowed(scope,i!=0))continue;
                // A guest has fresh physical proof of its own move. Its copy
                // needs a current host approval, not a second trip by that proof.
                const U until=link.host&&!i?s.approval:s.until;
                if(until<=now)continue;
                if(link.host)offered_[i]={s.claim.Life(),now};
                p.claims[i]=s.claim;p.remaining[i]=(std::min)(Lease,until-now);
            }
            // At 150 ms a 32 ms refresh already exceeds the remaining lease.
            nextSend_=now+(p.remaining[0]||p.remaining[1]?16:Renew);
        }
        std::array<std::uint8_t,sizeof(Packet)+32> bytes{};
        std::memcpy(bytes.data(),&p,sizeof(p));const auto mac=sign(Bytes(bytes).first(sizeof(p)));
        std::copy(mac.begin(),mac.end(),bytes.begin()+sizeof(p));tx(Bytes(bytes));
    }
    template<class Verify> bool Receive(Bytes b,const nr_enemy::Link& link,U scope,U now,Verify verify,double transit=stage_priority::measuredTransitMs.load()){
        const bool verified=Marker(b)&&link.Fresh(now)&&verify(b.first(sizeof(Packet)),b.last(32));
        std::lock_guard guard(lock_);if(!Active(scope))return false;
        const auto refuse=[&]{peer_={};sending_={};Publish({});++reset_;return false;};
        if(!verified)return refuse();
        Packet p;std::memcpy(&p,b.data(),sizeof(p));
        if(p.hostBoot!=link.hostBoot||p.guestBoot!=link.joinBoot||p.run!=link.run||p.room!=link.encounter||
           p.host!=U(!link.host)||!p.sequence||!p.sent||p.echo>now||(link.host&&(p.claims[1].number||p.rejected)))return refuse();
        for(unsigned i=0;i<2;++i){
            if(!p.remaining[i]){if(p.claims[i]!=Claim{})return refuse();}
            else if(p.remaining[i]>Lease||!p.claims[i].Valid()||
                    (i==p.host&&p.claims[i].started>p.sent))return refuse();
        }
        if(p.claims[0].number&&(p.claims[0].number<=p.rejected||p.claims[0].Life()==p.claims[1].Life()))return refuse();
        if(p.sequence<=lastPeer_)return true;
        if(p.sent<peerTick_)return refuse();
        lastPeer_=p.sequence;
        // Use the queued-attack clock. A late or reordered packet cannot
        // advance a known clock offset and buy a longer lease.
        const U previous=peerTick_;peerTick_=p.sent;
        if(!p.echo||p.echo<epoch_||!(transit>0&&transit<=250)||now<=U(transit+.5)){
            peer_={};sending_={};mappedTick_=0;Publish({});++reset_;return true;
        }
        const U estimate=now-U(transit+.5);
        mappedTick_=mappedTick_?(std::min)(estimate,mappedTick_+(p.sent-previous)):estimate;
        peer_={{},p.rejected,p.echo,p.sequence};
        auto visible=view_.load().seats;
        for(unsigned i=0;i<2;++i)if(!link.host||!i){
            auto& s=peer_.seats[i];
            if(p.remaining[i]){
                const auto& claim=p.claims[i];
                const auto age=i==p.host?p.sent-claim.started:0;
                s={claim,{},mappedTick_+p.remaining[i],mappedTick_>age?mappedTick_-age:0};
            }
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
                incoming.binding=sample.binding;
                if(isHost)incoming.approval=bound.Same(incoming)&&incoming.until<=bound.until?bound.approval:now+Lease;
                bound=incoming;
            }else if(bound.claim!=incoming.claim||!bound.Live(now))bound={};
            else bound.until=(std::min)(bound.until,incoming.until);
        }else bound={};
        if(isHost){
            host.Update({bound,peer.sequence?local.seat:Seat{}},now,scope);
            c.Commit(scope,host.winners,host.winners,host.retired[0],peer.sequence,now);
        }else{
            // An acknowledgement cannot restore a physical action that ended.
            const auto& accepted=peer.seats[0];
            Seat own=local.seat;
            if(!accepted.Live(now)||accepted.claim!=own.claim||own.claim.number<=peer.rejected||
               bound.claim.Life()==own.claim.Life())own={};
            else own.until=(std::min)(own.until,accepted.until);
            c.Commit(scope,{own,bound},{local.seat,{}},0,peer.sequence,0,local.actors);
        }
    }
};
inline Coordinator coordinator;
inline bool Directs(U scope,bool owner,Target t,U now,U generation=0,U handle=0,U book=0){
    return channel.Current(scope).Find(scope,owner,t,now,generation,handle,book)!=nullptr;
}
template<class Map> U GuestRoot(const Map& m,U now,GuestAction* proposal=nullptr){
    if constexpr(requires{m.handle;}){
        if(!channel.MayOwn(m.id)||!m.generation||!m.handle)return 0;
        const auto verdict=channel.Current(m.scope);
        if(const auto* seat=verdict.Find(m.scope,false,{m.spawner,m.occurrence,m.id,m.peerId},now,m.generation,m.handle)){
            if(proposal&&verdict.proposal.number==seat->claim.number)*proposal=verdict.proposal;
            return seat->claim.number;
        }
    }
    return 0;
}
}
