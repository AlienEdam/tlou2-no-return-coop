#pragma once
#include <memory>
#include "assault_waves.hpp"
#include "wave_test.hpp"
#include "lib/run-join/encounter-join/enemy_core.hpp"
#include <atomic>
#include <bit>
#include <cstring>
#include <vector>

namespace standalone::assault_director {
using Id = std::uint64_t;
using Scope = wave_spawns::Scope;
using Body = wave_spawns::LocalBody;
using encounter_start::Sid;
inline std::atomic<bool> managerReady{};
constexpr unsigned Limit = wave_spawns::Capacity;
constexpr Id ScopeCommand=Sid("nr-assault-transition-scope");
static_assert(Limit == 128);

enum class Site : unsigned { First, Next, Poll, Died, RecoverySuccess, EventSuccess, InRecovery, InSuccess };
constexpr std::array Commands{
    Sid("nr-assault-first-request"), Sid("nr-assault-next-request"), Sid("nr-assault-active-poll"),
    Sid("nr-assault-npc-died"), Sid("nr-assault-recovery-success"), Sid("nr-assault-event-success"),
    Sid("nr-assault-entered-recovery"), Sid("nr-assault-entered-success")
};
constexpr std::array Names{"first-request","next-request","active-poll","npc-died","recovery-success",
                           "event-success","entered-recovery","entered-success"};
enum class Phase : unsigned { None, Requested, Active, Recovery, Complete };
enum class Answer : unsigned { Wait, Allow, Consumed };
struct Release {
    assault_waves::Room room{};
    Id generation{},revision{};
    unsigned ordinal{};
    assault_waves::Boxes boxes{};
};
struct Members {
    std::array<Id,2> words{};
    bool operator==(const Members&) const = default;
    void Set(unsigned slot,bool on=true){
        if(!slot || slot>Limit)return;
        const Id bit=Id{1}<<((slot-1)%64);
        auto& word=words[(slot-1)/64];
        if(on)word|=bit;else word&=~bit;
    }
    bool Has(unsigned slot)const{return slot && slot<=Limit && (words[(slot-1)/64]&(Id{1}<<((slot-1)%64)));}
    bool Contains(Members other)const{return (other.words[0]&~words[0])==0 && (other.words[1]&~words[1])==0;}
    unsigned Last()const{return words[1]?128u-std::countl_zero(words[1]):64u-std::countl_zero(words[0]);}
    unsigned Count()const{return std::popcount(words[0])+std::popcount(words[1]);}
};
struct Wave {
    Scope scope{}; Id map{},serial{}; unsigned ordinal{}; Phase phase{};
    Members members{},outstanding{}; bool sealed{};
    wave_test::Counts test{};
    bool operator==(const Wave&)const=default;
};
constexpr unsigned PayloadSize=84;
using Payload=std::array<std::uint8_t,PayloadSize>;
inline bool Marker(std::span<const std::uint8_t> b){return b.size()>=4 && (!std::memcmp(b.data(),"NAW1",4)||!std::memcmp(b.data(),"NAW2",4)||!std::memcmp(b.data(),"NAW3",4));}
inline Payload Encode(const Wave& w){
    Payload packet{};unsigned at{};
    auto put=[&](Id v,unsigned bytes){for(unsigned i=0;i<bytes;++i)packet[at++]=static_cast<std::uint8_t>(v>>(8*i));};
    put(0x3157414e,4);put(w.ordinal,2);put(static_cast<unsigned>(w.phase),1);put(w.sealed,1);
    put(w.scope.host,8);put(w.scope.guest,8);put(w.scope.run,4);put(w.scope.encounter,4);put(w.map,8);put(w.serial,8);
    for(auto word:w.members.words)put(word,8);
    for(auto word:w.outstanding.words)put(word,8);
    // Four reserved bytes are covered by the pair's MAC.
    return packet;
}
inline bool Decode(std::span<const std::uint8_t> bytes,Wave& out){
    if(bytes.size()!=PayloadSize || !Marker(bytes) || bytes[3]!='1')return false;
    unsigned at=4;
    auto get=[&](unsigned count){Id v{};for(unsigned i=0;i<count;++i)v|=Id{bytes[at++]}<<(8*i);return v;};
    Wave w{};w.ordinal=static_cast<unsigned>(get(2));w.phase=static_cast<Phase>(get(1));auto sealed=get(1);
    w.scope.host=get(8);w.scope.guest=get(8);w.scope.run=static_cast<unsigned>(get(4));w.scope.encounter=static_cast<unsigned>(get(4));
    w.map=get(8);w.serial=get(8);for(auto& word:w.members.words)word=get(8);for(auto& word:w.outstanding.words)word=get(8);
    if(get(4)||!w.scope||!w.map||!w.serial||!w.ordinal||w.ordinal>Limit||sealed>1||
       w.phase<Phase::Requested||w.phase>Phase::Complete||!w.members.Contains(w.outstanding)||
       (w.phase==Phase::Requested&&sealed)||(w.phase==Phase::Active&&!sealed)||
       (w.phase>=Phase::Recovery&&w.outstanding.Last()))return false;
    w.sealed=sealed!=0;out=w;return true;
}

struct Settlement {Body body{};unsigned ordinal{};Id serial{},map{};Scope scope{};bool ordered{};unsigned attempts{};Id lastOrder{};};
struct OrderResult {const char* reason;bool submitted{},done{};};
inline const char* WaitForDeath(unsigned attempts,Id last,Id readAt){
    if(attempts&&(readAt<last||readAt-last<encounter_join::EnemyDieRetryMs))return "awaiting native death";
    return attempts>=encounter_join::MaxDieAttempts?"native death unconfirmed after retry limit":nullptr;
}
template<class Current,class LivePair,class Ready,class Submit,class Reserve=std::nullptr_t>
OrderResult OrderOrphan(const Settlement& item,Id now,bool alive,bool dead,Current current,LivePair livePair,Ready ready,Submit submit,Reserve reserve=nullptr){
    if(!current())return {"identity unavailable"};
    if(dead)return {"native death confirmed",false,true};
    if(!alive)return {"native life unresolved"};
    if(livePair())return {"live host pair"};
    if(auto reason=WaitForDeath(item.attempts,item.lastOrder,now))return {reason};
    if(!ready())return {"native pairing or faction held"};
    if(!current()||livePair())return {"identity or host pair changed"};
    if constexpr(!std::is_same_v<Reserve,std::nullptr_t>)if(auto reason=reserve())return {reason};
    const bool sent=submit();
    return {sent?"kill order submitted":"kill order refused",sent};
}
class Director {
    struct Local {Body body{};unsigned ordinal{};Id retry{};bool ordered{},done{};unsigned attempts{};Id lastOrder{};};
    struct Row {Scope scope{}; Id map{},serial{},first{},last{},actor{};unsigned ordinal{},attempts{};const char* site{};const char* result{};Members outstanding{};};
    mutable std::mutex lock_;
    Scope scope_{};bool host_{},negotiated_{};Id map_{},seq_{},rows_{},tries_{},generation_{1};
    unsigned request_{},left_{},success_{},sendCursor_{},settleCursor_{};
    // Owned by the current (scope_, generation_, map_, request_) under lock_.
    // A newer HUD call can supersede a release between Gate and native dispatch.
    int positive_{};
    bool ended_{},wrongOrdinal_{};
    Id displayRevision_{};
    std::optional<assault_waves::Boxes> pending_;
    void ClearCount(){
        ++displayRevision_;positive_=0;pending_.reset();
    }
    void NewCount(){
        ClearCount();ended_=wrongOrdinal_=false;
    }
    std::array<Wave,Limit> waves_{};
    std::array<std::optional<unsigned>,Limit> openingTotals_{};
    std::array<unsigned,Limit> pendingScaled_{};
    Members scaledWaves_{},acknowledged_{},reply_{};
    bool reliable_{};
    // A duplicate snapshot schedules the same reply again. Never acknowledge
    // an ordinal before its map, membership and monotone serial are accepted.
    std::optional<Wave> NextReply(Scope scope){
        std::lock_guard g(lock_);
        if(!reliable_||host_||!scope||scope!=scope_||!reply_.Last())return {};
        for(unsigned j=0;j<Limit;++j){
            const auto i=(sendCursor_+j)%Limit;
            if(!reply_.Has(i+1))continue;
            reply_.Set(i+1,false);sendCursor_=(i+1)%Limit;
            return waves_[i];
        }
        return {};
    }
    std::array<Id,Limit> ids_{},sent_{};
    std::array<Local,Limit> locals_{};
    struct Request {Id id{},handle{},last{};unsigned generation{},attempts{};};
    std::array<Request,Limit+encounter_join::MaxEnemies> humanRequests_{};
    std::array<Row,256> journal_{};
    void Note(const char* site,const char* result,unsigned ordinal,const Wave& w,Id now,Id actor=0){
        ++tries_;
        // Consecutive polls on a parked VM frame share a row and retain their exact count.
        if(rows_){auto& last=journal_[(rows_-1)%journal_.size()];
            if(last.scope==scope_&&last.map==map_&&last.ordinal==ordinal&&last.serial==w.serial&&
               last.site==site&&last.result==result&&last.actor==actor){last.last=now;++last.attempts;return;}}
        journal_[rows_++%journal_.size()]={scope_,map_,w.serial,now,now,actor,ordinal,1,site,result,w.outstanding};
    }
    void Changed(Wave& w){w.serial=++seq_;sent_[w.ordinal-1]=0;acknowledged_.Set(w.ordinal,false);}
    bool Room(Scope scope,Id map){
        if(!scope||scope!=scope_||!map||(map_&&map_!=map))return false;
        map_=map;return true;
    }
    void SealIfReady(Wave& w,Id now,bool opening){
        const auto total=openingTotals_[w.ordinal-1];
        if(w.sealed||!total||pendingScaled_[w.ordinal-1]||(!scaledWaves_.Has(w.ordinal)&&w.members.Count()<*total))return;
        w.phase=Phase::Active;w.sealed=true;Changed(w);
        Note("host",opening?"opening":"late seal after opening",w.ordinal,w,now);
    }
    void Close(Wave& w,Phase phase,Id now){
        if(w.phase>=phase)return;
        const bool late=!w.sealed;
        w.map=map_;w.sealed=true;w.phase=phase;w.outstanding={};Changed(w);
        if(late)Note("host","late seal at close",w.ordinal,w,now);
        Note("host",phase==Phase::Recovery?"entered-recovery":"entered-success",w.ordinal,w,now);
    }
public:
    void Link(Scope scope,bool host,bool reliable=false,bool connected=true){
        std::lock_guard g(lock_);
        reliable_=reliable;
        if(!connected&&(pending_||positive_||left_))ClearCount();
        if(scope==scope_&&host==host_){if(reliable_)negotiated_=true;return;}
        NewCount();
        ++generation_;scope_=scope;host_=host;map_=seq_=0;request_=left_=success_=sendCursor_=settleCursor_=0;
        waves_={};openingTotals_={};pendingScaled_={};scaledWaves_={};ids_={};sent_={};locals_={};humanRequests_={};negotiated_=reliable_;
        acknowledged_={};reply_={};
    }
    void Negotiate(Scope scope){std::lock_guard g(lock_);if(scope&&scope==scope_)negotiated_=true;}
    bool GuestEnabled(Scope scope)const{std::lock_guard g(lock_);return scope&&scope==scope_&&!host_&&negotiated_;}
    unsigned Ordinal(Scope scope)const{std::lock_guard g(lock_);return scope&&scope==scope_?request_:0;}
    std::optional<Wave> Current(Scope scope)const{
        std::lock_guard g(lock_);if(!scope||scope!=scope_||!request_)return {};
        return waves_[request_-1];
    }
    Id Token(Scope scope)const{std::lock_guard g(lock_);return scope&&scope==scope_?generation_:0;}
    void EndCount(){
        std::lock_guard g(lock_);ClearCount();ended_=true;
    }
    // Zero means forward the original arguments, including stock zeros.
    int Display(assault_waves::Room room,Id token,assault_waves::Event event,
                const assault_waves::Boxes* boxes,bool fresh){
        using Kind=assault_waves::Kind;
        std::lock_guard g(lock_);
        if(host_||room.host||!room.scope||room.scope!=scope_||!room.map||room.map!=map_||
           token!=generation_||!request_||!negotiated_)return 0;
        if(event.kind==Kind::End){ClearCount();ended_=true;return 0;}
        if(!fresh){ClearCount();return 0;}
        if(event.kind==Kind::Start){ClearCount();return 0;}
        if(event.kind==Kind::Ordinal){
            wrongOrdinal_=event.value!=static_cast<int>(request_);
            if(wrongOrdinal_)ClearCount();
            return 0;
        }
        if(event.kind!=Kind::Opening&&event.kind!=Kind::Population)return 0;
        const auto& w=waves_[request_-1];
        if(ended_||wrongOrdinal_||left_>=request_||!w.serial||w.ordinal!=request_||
           !w.sealed||w.phase!=Phase::Active){ClearCount();return 0;}
        if(event.kind==Kind::Opening||event.value>0){
            ClearCount();positive_=event.value;return 0;
        }
        // Once held, an active-but-empty snapshot is still not permission to exit.
        if(event.value==0&&boxes&&positive_>0&&(pending_||w.outstanding.Last())){
            pending_=*boxes;return positive_;
        }
        ClearCount();return 0;
    }
    bool Claim(const Release& item,assault_waves::Room current){
        std::lock_guard g(lock_);
        if(!item.ordinal||item.ordinal!=request_||left_!=request_||item.room!=current||
           current.scope!=scope_||current.map!=map_||current.host||host_||!negotiated_||
           item.generation!=generation_||item.revision!=displayRevision_||ended_||
           waves_[request_-1].phase<Phase::Recovery)return false;
        ++displayRevision_;
        return true;
    }
    unsigned BeginScaled(Scope scope){
        std::lock_guard g(lock_);
        if(!host_||!scope||scope!=scope_||!request_||waves_[request_-1].sealed)return 0;
        ++pendingScaled_[request_-1];scaledWaves_.Set(request_);return request_;
    }
    void EndScaled(Scope scope,unsigned ordinal,Id now){
        std::lock_guard g(lock_);
        if(!host_||scope!=scope_||!ordinal||ordinal!=request_||!pendingScaled_[ordinal-1])return;
        --pendingScaled_[ordinal-1];SealIfReady(waves_[ordinal-1],now,false);
    }
    Answer Gate(Scope scope,Id map,Site site,unsigned ordinal,unsigned receivedSlots,Id now,Id token=0,bool scalingLive=false,
                Release* release=nullptr){
        std::lock_guard g(lock_);
        if(release)*release={};
        if(token&&token!=generation_){Note(Names[static_cast<unsigned>(site)],"scope retired",ordinal,{},now);return Answer::Consumed;}
        if(host_&&scope&&scope==scope_&&!map&&ordinal&&ordinal<=Limit&&(site==Site::First||site==Site::Next)){
            auto& early=waves_[ordinal-1];
            if(!early.serial){early.scope=scope;early.ordinal=ordinal;early.phase=Phase::Requested;request_=ordinal;Changed(early);
                Note("host","requested",ordinal,early,now);}
            return Answer::Allow;
        }
        if(!Room(scope,map)||!ordinal||ordinal>Limit){
            if(!negotiated_||host_){
                if(!host_&&scope&&scope==scope_&&!map&&ordinal&&ordinal<=Limit&&(site==Site::First||site==Site::Next))
                    request_=std::max(request_,ordinal);
                return Answer::Allow;
            }
            const Wave unknown{};
            const auto& observed=scope==scope_&&(!map||map==map_)&&ordinal&&ordinal<=Limit?waves_[ordinal-1]:unknown;
            Note(Names[static_cast<unsigned>(site)],"scope unavailable",ordinal,observed,now);
            return Answer::Wait;
        }
        auto& w=waves_[ordinal-1];
        const bool start=site==Site::First||site==Site::Next;
        const bool leave=site==Site::Poll||site==Site::Died;
        if(host_){
            if(start&&!w.serial){w.scope=scope;w.map=map;w.ordinal=ordinal;w.phase=Phase::Requested;
                request_=ordinal;Changed(w);Note("host","requested",ordinal,w,now);}
            if(leave&&scalingLive&&scaledWaves_.Has(ordinal)&&(pendingScaled_[ordinal-1]||w.outstanding.Count()))return Answer::Wait;
            if(w.serial&&site==Site::InRecovery)Close(w,Phase::Recovery,now);
            if(w.serial&&site==Site::InSuccess)Close(w,Phase::Complete,now);
            return Answer::Allow;
        }
        if(site==Site::InRecovery||site==Site::InSuccess)return Answer::Allow;
        if(!negotiated_){
            // Track stock progress while offers are in flight and on older peers.
            if(start)request_=std::max(request_,ordinal);
            if(leave)left_=std::max(left_,ordinal);
            if(!start&&!leave)success_=ordinal;
            return Answer::Allow;
        }
        Answer a=Answer::Wait;
        if(start){
            if(request_>=ordinal)a=Answer::Consumed;
            else if(ordinal==request_+1 && (ordinal==1||left_==ordinal-1) &&
                    (w.phase>=Phase::Recovery ||
                     (w.sealed && w.phase==Phase::Active && receivedSlots>=w.members.Last()))){
                NewCount();request_=ordinal;a=Answer::Allow;
            }
        }else if(leave){
            if(left_>=ordinal)a=Answer::Consumed;
            else if(request_==ordinal&&w.phase>=Phase::Recovery){
                left_=ordinal;a=Answer::Allow;
                if(release&&pending_&&token==generation_)
                    *release={{scope_,map_,false},generation_,displayRevision_,ordinal,*pending_};
                pending_.reset();positive_=0;
            }
        }else{
            if(success_)a=Answer::Consumed;
            else if(request_==ordinal&&w.phase==Phase::Complete){success_=ordinal;a=Answer::Allow;}
        }
        Note(Names[static_cast<unsigned>(site)],a==Answer::Allow?"allowed":a==Answer::Wait?"held":"duplicate",ordinal,w,now);
        return a;
    }
    void Birth(Scope scope,unsigned slot,Id hostId,Id now=0){
        std::lock_guard g(lock_);if(!host_||scope!=scope_||!request_||!slot||slot>Limit||!hostId)return;
        auto& w=waves_[request_-1];if(ids_[slot-1])return;
        ids_[slot-1]=hostId;
        // The birth ledger still publishes this actor. Keep the signed director set immutable.
        if(w.sealed){Note("host","post-seal birth on ordinary path",w.ordinal,w,now,hostId);return;}
        w.members.Set(slot);w.outstanding.Set(slot);Changed(w);
        SealIfReady(w,now,false);
    }
    void Hud(Scope scope,Id map,assault_waves::Event event,Id now){
        std::lock_guard g(lock_);if(!host_||!Room(scope,map)||!request_)return;
        auto& w=waves_[request_-1];if(w.phase>=Phase::Recovery)return;
        if(!w.map){w.map=map;Changed(w);}
        const bool opening=event.kind==assault_waves::Kind::Opening;
        if(opening&&event.total>=0)openingTotals_[request_-1]=static_cast<unsigned>(event.total);
        SealIfReady(w,now,opening);
        if(event.kind==assault_waves::Kind::Population && event.npcDiedVictim){
            for(unsigned i=0;i<Limit;++i)if(ids_[i]==event.npcDiedVictim&&w.outstanding.Has(i+1)){
                w.outstanding.Set(i+1,false);Changed(w);break;}
        }
    }
    template<class Verify> bool ReceivePacket(std::span<const std::uint8_t> bytes,Scope scope,bool guest,bool capable,Verify verify,Wave* accepted=nullptr,bool legacyGrowth=false,bool testCapable=false){
        if(!guest||!capable||!scope||!Marker(bytes)||bytes[3]=='3')return false;
        const bool typed=bytes[3]=='2';
        if((typed&&!testCapable)||bytes.size()!=PayloadSize+32+(typed?wave_test::Counts{}.size():0))return false;
        const auto data=bytes.first(bytes.size()-32);
        if(!verify(data,bytes.last(32)))return false;
        Payload body{};std::copy_n(data.begin(),body.size(),body.begin());body[3]='1';
        Wave w{};
        if(!Decode(body,w)||w.scope!=scope)return false;
        if(typed){
            std::copy_n(data.begin()+body.size(),w.test.size(),w.test.begin());
            if(!wave_test::Valid(w.test)||w.ordinal!=1)return false;
        }
        Negotiate(scope);if(!Receive(w,scope,legacyGrowth))return false;
        if(accepted)*accepted=w;
        return true;
    }
    bool Receive(const Wave& incoming,Scope scope,bool legacyGrowth=false){
        std::lock_guard g(lock_);if(host_||!negotiated_||incoming.scope!=scope||scope!=scope_||!map_||incoming.map!=map_||
                                  !incoming.ordinal||incoming.ordinal>Limit)return false;
        auto& w=waves_[incoming.ordinal-1];
        if(incoming.serial<w.serial)return true;
        if(incoming.serial==w.serial&&incoming!=w)return false;
        if(w.serial&&(incoming.test!=w.test||incoming.phase<w.phase||!incoming.members.Contains(w.members)||
           (w.sealed&&(!incoming.sealed||(!legacyGrowth&&incoming.members!=w.members)))||
           ((incoming.outstanding.words[0]&w.members.words[0]&~w.outstanding.words[0])||
            (incoming.outstanding.words[1]&w.members.words[1]&~w.outstanding.words[1]))))return false;
        w=incoming;
        if(reliable_)reply_.Set(w.ordinal);
        return true;
    }
    // A reply has a distinct signed direction. The exact snapshot must still
    // be current. A delayed receipt cannot slow retries for a later decision.
    template<class Verify> bool ReceiveAck(std::span<const std::uint8_t> bytes,Scope scope,Verify verify){
        if(bytes.size()!=PayloadSize+32||!Marker(bytes)||bytes[3]!='3'||
           !verify(bytes.first(PayloadSize),bytes.last(32)))return false;
        Payload data{};std::copy_n(bytes.begin(),data.size(),data.begin());data[3]='1';
        Wave ack{};
        if(!Decode(data,ack)||ack.scope!=scope)return false;
        std::lock_guard g(lock_);
        if(!reliable_||!host_||scope!=scope_||map_!=ack.map)return false;
        const auto& current=waves_[ack.ordinal-1];
        if(ack.serial<current.serial)return true;
        if(ack!=current)return false;
        acknowledged_.Set(ack.ordinal);
        return true;
    }
    std::optional<Wave> Send(Scope scope,Id now){
        std::lock_guard g(lock_);if(!negotiated_||!host_||scope!=scope_||!request_)return {};
        for(unsigned j=0;j<request_;++j){
            const unsigned i=(sendCursor_+j)%request_;
            const auto interval=reliable_?(acknowledged_.Has(i+1)?2000u:125u):250u;
            if(waves_[i].map&&waves_[i].serial&&(!sent_[i]||(now>=sent_[i]&&now-sent_[i]>=interval))){
                sent_[i]=now;sendCursor_=(i+1)%request_;return waves_[i];}
        }
        return {};
    }
    template<class Sign,class Transmit> bool SendPacket(Scope scope,Id now,Sign sign,Transmit transmit,bool testCapable=false){
        auto w=Send(scope,now);
        const bool reply=!w;
        if(reply)w=NextReply(scope);
        if(!w)return false;
        auto data=Encode(*w);
        if(reply)data[3]='3';
        const auto setting=!reply&&testCapable&&w->ordinal==1?wave_test::ForScope(scope):wave_test::Counts{};
        if(setting!=wave_test::Counts{}){
            std::array<std::uint8_t,PayloadSize+5+32> packet{};
            std::copy(data.begin(),data.end(),packet.begin());packet[3]='2';
            std::copy(setting.begin(),setting.end(),packet.begin()+PayloadSize);
            const auto mac=sign(std::span<const std::uint8_t>(packet).first(PayloadSize+5));
            std::copy(mac.begin(),mac.end(),packet.begin()+PayloadSize+5);return transmit(std::span<const std::uint8_t>(packet));
        }
        const auto mac=sign(data);
        std::array<std::uint8_t,PayloadSize+32> packet{};
        std::copy(data.begin(),data.end(),packet.begin());std::copy(mac.begin(),mac.end(),packet.begin()+data.size());
        return transmit(std::span<const std::uint8_t>(packet));
    }
    std::optional<Members> GuestMembers(Scope scope)const{
        std::lock_guard g(lock_);
        if(host_||!negotiated_||scope!=scope_||!request_||!waves_[request_-1].sealed)return {};
        return waves_[request_-1].members;
    }
    void LocalMember(Scope scope,Body body,unsigned ordinal=0){
        std::lock_guard g(lock_);if(host_||!scope||scope!=scope_||!request_||!body.actor)return;
        if(!ordinal)ordinal=request_;
        if(ordinal>request_)return;
        for(auto& m:locals_){
            if(m.ordinal==ordinal&&m.body.actor==body.actor&&(!m.body.id||m.body.id==body.id)){
                if(body.id&&body.handle&&body.generation&&(!m.body.handle||m.body.handle==body.handle)&&
                   (!m.body.generation||m.body.generation==body.generation))m.body=body;
                return;
            }
            if(!m.body.actor){m={body,ordinal};return;}
        }
    }
    // The roster can run before wave registration. A moved actor keeps its handle.
    // Reserve before entering stock, even on a fault. Only a later live read can retry.
    const char* ReserveHumanDeath(Scope scope,Body body,Id readAt,Id now){
        std::lock_guard g(lock_);
        if(host_||!scope||scope!=scope_||!body||!body.handle||!body.generation||!readAt||now<readAt)
            return "identity unavailable";
        for(auto& r:humanRequests_){
            if(!r.id)r={body.id,body.handle,0,body.generation};
            if(r.id!=body.id||r.handle!=body.handle||r.generation!=body.generation)continue;
            if(auto reason=WaitForDeath(r.attempts,r.last,readAt))return reason;
            ++r.attempts;r.last=now;return nullptr;
        }
        return "death request table full";
    }
    std::optional<Settlement> Due(Scope scope,Id now){
        std::lock_guard g(lock_);if(host_||!negotiated_||scope!=scope_)return {};
        for(unsigned j=0;j<Limit;++j){
            const auto i=(settleCursor_+j)%Limit;auto& m=locals_[i];
            if(!m.body||m.done||now<m.retry)continue;
            const auto& w=waves_[m.ordinal-1];if(w.phase<Phase::Recovery)continue;
            m.retry=now+250;settleCursor_=(i+1)%Limit;
            return Settlement{m.body,m.ordinal,w.serial,map_,scope_,m.ordered,m.attempts,m.lastOrder};
        }
        return {};
    }
    void Settled(const Settlement& s,const char* result,bool ordered,bool done,Id now){
        std::lock_guard g(lock_);if(s.scope!=scope_||s.map!=map_||!s.ordinal||s.ordinal>Limit)return;
        for(auto& m:locals_)if(m.body==s.body&&m.ordinal==s.ordinal&&!m.done){
            if(ordered){m.ordered=true;++m.attempts;m.lastOrder=now;}
            m.done=done;Note("settlement",result,s.ordinal,waves_[s.ordinal-1],now,s.body.id);break;}
    }
    std::string Json()const{
        struct Snapshot {
            decltype(journal_) journal;
            decltype(rows_) rows;
            decltype(negotiated_) negotiated;
            decltype(tries_) tries;
        };
        auto snapshot=std::make_unique<Snapshot>();
        {
            std::lock_guard g(lock_);
            snapshot->journal=journal_;
            snapshot->rows=rows_;
            snapshot->negotiated=negotiated_;
            snapshot->tries=tries_;
        }
        std::ostringstream out;
        out<<"{\"negotiated\":"<<(snapshot->negotiated?"true":"false")<<",\"decisions\":"<<snapshot->tries<<",\"totalRows\":"<<snapshot->rows<<",\"history\":[";
        const auto first=snapshot->rows>snapshot->journal.size()?snapshot->rows-snapshot->journal.size():0;
        for(auto i=first;i<snapshot->rows;++i){const auto& r=snapshot->journal[i%snapshot->journal.size()];
            if(i!=first)out<<',';
            out<<"{\"run\":"<<r.scope.run<<",\"encounter\":"<<r.scope.encounter<<",\"map\":"<<r.map<<",\"ordinal\":"<<r.ordinal
               <<",\"hostSerial\":"<<r.serial<<",\"site\":\""<<r.site<<"\",\"decision\":\""<<r.result<<"\",\"actor\":"<<r.actor
               <<",\"firstTick\":"<<r.first<<",\"lastTick\":"<<r.last<<",\"attempts\":"<<r.attempts<<",\"outstandingSlots\":[";
            bool comma=false;for(unsigned n=1;n<=Limit;++n)if(r.outstanding.Has(n)){if(comma)out<<',';out<<n;comma=true;}
            out<<"]}";}
        out<<"]}";return out.str();
    }
};
inline Director director;
}
