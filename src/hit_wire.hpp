#pragma once
#include "terminal_finisher.hpp"
#include "nhp_wire.hpp"
#include "hit_receipts.hpp"
#include "clicker_reaction_wire.hpp"
#include "stage_priority.hpp"
#include "melee_trace.hpp"
#include "lib/run-join/encounter-join/join_net.hpp"
#include <variant>
#include <map>
#include <sstream>
#include <iomanip>
#include <vector>

// Each stream authenticates a single direction for one paired spawn. The receiving
// script thread settles the native outcome before sending an acknowledgment.
namespace standalone::hits {
using encounter_join::Digest;
using Bytes=std::span<const std::uint8_t>;
constexpr unsigned Payload=nhp_wire::HitBody;
using Datagram=std::array<std::uint8_t,Payload+32>;
using BulletDatagram=std::array<std::uint8_t,Payload+32+32>;
using MeleeDatagram=std::array<std::uint8_t,Payload+40+32>;
using WorldBulletDatagram=std::array<std::uint8_t,Payload+48+32>;
using MeasuredImpactDatagram=std::array<std::uint8_t,Payload+56+32>;
using HealthDatagram=std::array<std::uint8_t,Payload+8+32>;
using HostWoundDatagram=std::array<std::uint8_t,Payload+20+32>;
inline bool IsProjectile(Bytes w){
    return nhp_wire::Classify(w)==nhp_wire::Kind::HostProjectile||
        (w.size()>=4&&w[0]=='N'&&w[1]=='G'&&w[2]=='P'&&w[3]=='1');
}
inline bool IsBlow(Bytes w){return w.size()>=4&&w[0]=='N'&&(w[1]=='H'||w[1]=='G')&&w[2]=='L'&&(w[3]=='1'||(w[1]=='G'&&w[3]=='2'));}
inline bool IsThrownImpact(Bytes w){return w.size()==Datagram{}.size()&&w[0]=='N'&&(w[1]=='G'||w[1]=='H')&&w[2]=='I'&&w[3]=='1';}
inline bool IsHostWound(Bytes w){if(IsThrownImpact(w)||IsProjectile(w))return w[1]=='H';if(IsBlow(w))return w[1]=='H';return w.size()>=4&&w[0]=='N'&&w[1]=='H'&&w[2]=='H'&&w[3]=='9';}
inline bool IsWire(Bytes w) {
    return IsProjectile(w)||IsThrownImpact(w)||IsBlow(w)||clicker_reaction::IsWire(w)||IsHostWound(w)||(w.size()>=4&&w[0]=='N'&&w[1]=='G'&&w[2]=='H'&&w[3]>='4'&&w[3]<='9');
}
template<class Packet=Datagram> inline Packet Encode(const Digest& key,Kind kind,const Event& e,unsigned age,bool hostImpact=false) {
    constexpr bool shot=std::is_same_v<Packet,BulletDatagram>;
    constexpr bool melee=std::is_same_v<Packet,MeleeDatagram>;
    constexpr bool measuredImpact=std::is_same_v<Packet,MeasuredImpactDatagram>;
    constexpr bool world=measuredImpact||std::is_same_v<Packet,WorldBulletDatagram>;
    constexpr bool wound=std::is_same_v<Packet,HostWoundDatagram>;
    constexpr bool health=wound||std::is_same_v<Packet,HealthDatagram>;
    constexpr std::uint8_t version=wound||measuredImpact?9:health?8:world?7:melee?6:shot?5:4;
    constexpr unsigned body=std::tuple_size_v<Packet>-32;
    Packet w{'N',wound?'H':'G','H',static_cast<std::uint8_t>('0'+version),static_cast<std::uint8_t>(kind),version,static_cast<std::uint8_t>(e.cause)};
    if(e.cause==Cause::ThrownImpact){w[1]=hostImpact?'H':'G';w[2]='I';w[3]='1';w[5]=1;}
    auto put=[&](unsigned offset,std::uint64_t v,unsigned bytes){for(unsigned i=0;i<bytes;++i)w[offset+i]=static_cast<std::uint8_t>(v>>(8*i));};
    put(8,e.scope.hostBoot,8);put(16,e.scope.guestBoot,8);put(24,e.scope.run,4);put(28,e.scope.encounter,4);
    put(32,e.serial,8);put(40,e.target.spawner,8);put(48,e.target.occurrence,2);
    put(52,std::bit_cast<std::uint32_t>(e.amount),4);put(56,age,4);
    put(60,e.target.guestId,8);put(68,e.target.hostId,8);put(76,e.cause==Cause::ThrownImpact?e.impactGeneration:e.move,8);
    if constexpr(health){
        put(84,std::bit_cast<std::uint32_t>(e.health.before),4);
        put(88,std::bit_cast<std::uint32_t>(e.health.after),4);
    }
    if constexpr(wound){put(92,e.hostContact.weapon,8);put(100,std::bit_cast<std::uint32_t>(e.hostContact.raw),4);}
    if constexpr(shot){
        put(84,e.bullet.weapon,8);
        for(unsigned i=0;i<3;++i){
            put(92+4*i,std::bit_cast<std::uint32_t>(e.bullet.localPoint[i]),4);
            put(104+4*i,std::bit_cast<std::uint32_t>(e.bullet.direction[i]),4);
        }
    }
    if constexpr(melee){
        put(84,e.melee.weapon,8);
        for(unsigned i=0;i<4;++i){
            put(92+4*i,std::bit_cast<std::uint32_t>(e.melee.worldPoint[i]),4);
            put(108+4*i,std::bit_cast<std::uint32_t>(e.melee.direction[i]),4);
        }
    }
    if constexpr(world){
        const auto& info=e.bullet.world.value();
        put(84,e.bullet.weapon,8);const auto ray=e.bullet.WorldRay();
        for(unsigned i=0;i<4;++i){
            put(92+4*i,std::bit_cast<std::uint32_t>(info.point[i]),4);
            put(108+4*i,std::bit_cast<std::uint32_t>(ray[i]),4);
        }
        put(124,info.kind,4);put(128,info.zone,4);
        if constexpr(measuredImpact){
            put(132,std::bit_cast<std::uint32_t>(e.health.before),4);
            put(136,std::bit_cast<std::uint32_t>(e.health.after),4);
        }
    }
    const auto mac=encounter_join::Hmac(key,Bytes(w).first(body));
    std::copy(mac.begin(),mac.end(),w.begin()+body);return w;
}
inline bool DecodeBase(const Digest& key,Bytes w,Kind& kind,Event& e,unsigned& age,bool terminalEnvelope=false) {
    if(!IsWire(w)||IsProjectile(w)||IsBlow(w)||clicker_reaction::IsWire(w))return false;
    const bool measuredImpact=w[1]=='G'&&w[3]=='9';
    const bool shot=w[3]=='5',melee=w[3]=='6',world=w[3]=='7'||measuredImpact;
    const bool impact=IsThrownImpact(w);
    const bool wound=!impact&&IsHostWound(w),health=wound||w[3]=='8';
    const auto size=measuredImpact?MeasuredImpactDatagram{}.size():wound?HostWoundDatagram{}.size():health?HealthDatagram{}.size():world?WorldBulletDatagram{}.size():melee?MeleeDatagram{}.size():shot?BulletDatagram{}.size():Datagram{}.size();
    if(w.size()!=size||w[4]<1||w[4]>3||w[5]!=w[3]-'0'||w[7]||w[50]||w[51])return false;
    if(impact?w[6]!=static_cast<unsigned>(Cause::ThrownImpact):health?!Measured(static_cast<Cause>(w[6])):melee?w[6]!=static_cast<unsigned>(Cause::WeaponMelee):(shot||world)?w[6]!=static_cast<unsigned>(Cause::Bullet):
       w[6]<1||w[6]>static_cast<unsigned>(Cause::HealthOnly))return false;
    const auto body=w.size()-32;
    const auto mac=encounter_join::Hmac(key,w.first(body));
    unsigned diff{};for(unsigned i=0;i<mac.size();++i)diff|=mac[i]^w[body+i];
    if(diff)return false;
    auto get=[&](unsigned offset,unsigned bytes){std::uint64_t v{};for(unsigned i=0;i<bytes;++i)v|=std::uint64_t(w[offset+i])<<(8*i);return v;};
    kind=static_cast<Kind>(w[4]);e={};
    e.scope={get(8,8),get(16,8),static_cast<unsigned>(get(24,4)),static_cast<unsigned>(get(28,4))};
    e.serial=get(32,8);e.cause=static_cast<Cause>(w[6]);e.move=get(76,8);
    if(impact){if(e.move>UINT32_MAX)return false;e.impactGeneration=static_cast<unsigned>(e.move);e.move=0;}
    e.target={get(40,8),static_cast<std::uint16_t>(get(48,2)),get(60,8),get(68,8)};
    e.amount=std::bit_cast<float>(static_cast<std::uint32_t>(get(52,4)));age=static_cast<unsigned>(get(56,4));
    if(health)e.health={std::bit_cast<float>(static_cast<std::uint32_t>(get(84,4))),std::bit_cast<float>(static_cast<std::uint32_t>(get(88,4)))};
    if(wound){e.hostContact={get(92,8),std::bit_cast<float>(static_cast<std::uint32_t>(get(100,4)))};if(!e.hostContact)return false;}
    if(shot){
        e.bullet.weapon=get(84,8);
        for(unsigned i=0;i<3;++i){
            e.bullet.localPoint[i]=std::bit_cast<float>(static_cast<std::uint32_t>(get(92+4*i,4)));
            e.bullet.direction[i]=std::bit_cast<float>(static_cast<std::uint32_t>(get(104+4*i,4)));
        }
    }
    if(melee){
        e.melee.weapon=get(84,8);
        for(unsigned i=0;i<4;++i){
            e.melee.worldPoint[i]=std::bit_cast<float>(static_cast<std::uint32_t>(get(92+4*i,4)));
            e.melee.direction[i]=std::bit_cast<float>(static_cast<std::uint32_t>(get(108+4*i,4)));
        }
    }
    if(world){
        auto& info=e.bullet.world.emplace();
        e.bullet.weapon=get(84,8);
        for(unsigned i=0;i<4;++i)info.point[i]=std::bit_cast<float>(static_cast<std::uint32_t>(get(92+4*i,4)));
        for(unsigned i=0;i<3;++i)e.bullet.direction[i]=std::bit_cast<float>(static_cast<std::uint32_t>(get(108+4*i,4)));
        info.directionW=std::bit_cast<float>(static_cast<std::uint32_t>(get(120,4)));
        info.kind=static_cast<std::uint32_t>(get(124,4));info.zone=static_cast<std::uint32_t>(get(128,4));
        if(measuredImpact){
            e.health={std::bit_cast<float>(static_cast<std::uint32_t>(get(132,4))),std::bit_cast<float>(static_cast<std::uint32_t>(get(136,4)))};
            if(!HasMeasuredImpact(e))return false;
        }
    }
    return Valid(e)&&age<(terminalEnvelope?2*LifeMs:ReceiptLife(e));
}
// An r316 peer can attach the native contact to the measured terminal packet.
inline constexpr unsigned BlowHeader=54;
inline std::vector<std::uint8_t> EncodeBlow(const Digest& key,Bytes inner,const Blow& hit,const FinisherStage& stage={}){
    const unsigned header=BlowHeader+(stage?33u:0u);
    std::vector<std::uint8_t> w(header+inner.size()+32);
    w[0]='N';w[1]=inner[1];w[2]='L';w[3]=stage?'2':'1';
    w[4]=static_cast<std::uint8_t>(hit.cause);w[5]=static_cast<std::uint8_t>(hit.detail);
    std::memcpy(&w[6],&hit.weapon,8);std::memcpy(&w[14],&hit.joint,8);
    std::memcpy(&w[22],hit.point.data(),16);std::memcpy(&w[38],hit.ray.data(),16);
    if(stage){
        auto* p=w.data()+BlowHeader;
        std::memcpy(p,&stage.episode,8);std::memcpy(p+8,&stage.wire,8);std::memcpy(p+16,&stage.move,8);
        std::memcpy(p+24,&stage.phase,4);std::memcpy(p+28,&stage.guestGeneration,4);p[32]=stage.playerRole;
    }
    std::copy(inner.begin(),inner.end(),w.begin()+header);
    const auto digest=encounter_join::Hmac(key,Bytes(w).first(w.size()-32));
    std::copy(digest.begin(),digest.end(),w.end()-32);return w;
}
// Keep the original numbered hit and its authenticated receipt identity.
inline constexpr unsigned ProjectileHeader=nhp_wire::ProjectileHeader;
static_assert(ProjectileHeader+Datagram{}.size()+32==nhp_wire::ProjectileBytes);
inline std::vector<std::uint8_t> EncodeProjectile(const Digest& key,Bytes inner,const ProjectileContact& contact){
    std::vector<std::uint8_t> wire(ProjectileHeader+inner.size()+32);
    wire[0]='N';wire[1]=inner[1];wire[2]='P';wire[3]='1';
    std::memcpy(&wire[4],&contact.item,8);std::memcpy(&wire[12],&contact.joint,8);
    std::memcpy(&wire[20],contact.point.data(),16);std::memcpy(&wire[36],contact.ray.data(),16);
    std::memcpy(&wire[52],&contact.kind,4);wire[56]=contact.points;wire[57]=contact.headshot;
    std::memcpy(&wire[58],&contact.pointDamage,4);
    std::copy(inner.begin(),inner.end(),wire.begin()+ProjectileHeader);
    const auto mac=encounter_join::Hmac(key,Bytes(wire).first(wire.size()-32));
    std::copy(mac.begin(),mac.end(),wire.end()-32);
    return wire;
}
inline bool Decode(const Digest& key,Bytes w,Kind& kind,Event& e,unsigned& age){
    if(IsProjectile(w)){
        if(w.size()<ProjectileHeader+Datagram{}.size()+32||w.size()>ProjectileHeader+MeasuredImpactDatagram{}.size()+32)return false;
        const auto inner=w.subspan(ProjectileHeader,w.size()-ProjectileHeader-32);
        if(inner[1]!=w[1]||(w[1]=='H'&&!IsThrownImpact(inner))||!DecodeBase(key,inner,kind,e,age)||
           (e.cause!=Cause::ThrownImpact&&(e.cause!=Cause::Bullet||!e.bullet.world||TerminalImpact(e))))return false;
        const auto mac=encounter_join::Hmac(key,w.first(w.size()-32));
        unsigned diff{};for(unsigned i=0;i<32;++i)diff|=mac[i]^w[w.size()-32+i];
        if(diff)return false;
        auto& c=e.bullet.contact;
        std::memcpy(&c.item,&w[4],8);std::memcpy(&c.joint,&w[12],8);
        std::memcpy(c.point.data(),&w[20],16);std::memcpy(c.ray.data(),&w[36],16);
        std::memcpy(&c.kind,&w[52],4);c.points=w[56];c.headshot=w[57];
        std::memcpy(&c.pointDamage,&w[58],4);
        return c.Valid()&&Valid(e);
    }
    if(!IsBlow(w))return DecodeBase(key,w,kind,e,age)&&e.cause!=Cause::MeasuredExplosive;
    const bool terminal=w[3]=='2';
    const unsigned header=BlowHeader+(terminal?33u:0u);
    if(w.size()<header+HealthDatagram{}.size()+32||w.size()>header+MeasuredImpactDatagram{}.size()+32)return false;
    const auto inner=w.subspan(header,w.size()-header-32);
    if(inner[1]!=w[1]||IsBlow(inner)||!DecodeBase(key,inner,kind,e,age,terminal)||!e.health.Valid()||e.health.after!=0)return false;
    const auto mac=encounter_join::Hmac(key,w.first(w.size()-32));
    unsigned diff{};for(unsigned i=0;i<32;++i)diff|=mac[i]^w[w.size()-32+i];
    if(diff)return false;
    Blow hit;hit.cause=static_cast<BlowCause>(w[4]);hit.detail=static_cast<BlowDetail>(w[5]);
    std::memcpy(&hit.weapon,&w[6],8);std::memcpy(&hit.joint,&w[14],8);
    std::memcpy(hit.point.data(),&w[22],16);std::memcpy(hit.ray.data(),&w[38],16);
    if((e.cause==Cause::MeasuredExplosive&&hit.cause!=BlowCause::Explosive)||!hit.Valid()||(e.hostContact&&e.hostContact.weapon!=hit.weapon)||(e.bullet.weapon&&e.bullet.weapon!=hit.weapon))return false;
    e.blow=hit;
    if(terminal){
        auto& s=e.finisher;const auto* p=w.data()+BlowHeader;
        std::memcpy(&s.episode,p,8);std::memcpy(&s.wire,p+8,8);std::memcpy(&s.move,p+16,8);
        std::memcpy(&s.phase,p+24,4);std::memcpy(&s.guestGeneration,p+28,4);s.playerRole=p[32];
        return s&&Valid(e);
    }
    return true;
}
enum class Origin {Guest,Host};
class Channel {
    struct Slot {Event event{};Time at{},sent{},due{};Kind kind{Kind::Request};bool busy{};Progress progress{};unsigned originAge{};
        BulletOrigin origin{};bool dispatched{},healthSeen{};HealthChange pendingBulletHealth{};unsigned trace{};Time meleeIndex{};};
    struct Receipt {Event event{};Kind kind{Kind::Refused};unsigned trace{};};
    ReceiptTrace* trace_{};
    ReceiptTrace::Row* Trace(const Slot& s)const{return s.trace?trace_->Get(s.trace):nullptr;}
    // Both channels retain the same join key even when verbose hit tracing is off.
    // The two seats have independent serial counters. Only the receiver can
    // report a native issue, readback or reaction decision.
    struct Contact {
        ReceiptTrace::Identity id{};
        Time index{},at{},issuedAt{},readAt{},finished{};
        unsigned book{},generation{};
        bool receiver{},protectedHit{};
        float before{-1},after{-1};
        Reaction reaction{};
        const char* result{"pending"};
        const char* refusal{};
    };
    using Contacts=std::array<Contact,128>;
    std::unique_ptr<Contacts> contacts_=std::make_unique<Contacts>();
    Time contactCount_{};
    void ContactState(const Slot& s,Time now,const char* result=nullptr){
        if(!s.meleeIndex)return;
        auto& row=(*contacts_)[s.meleeIndex%contacts_->size()];
        if(row.index!=s.meleeIndex||row.finished)return;
        const auto& p=s.progress;
        if(result){row.finished=now;row.result=result;}
        if(!row.receiver)return;
        row.book=p.victim.book;row.generation=p.victim.generation;
        row.protectedHit=p.pairedDebit;row.reaction=p.melee.reaction;
        if(p.issued&&!row.issuedAt)row.issuedAt=p.service.lastCheck;
        if(p.issued||p.pairedDebit)row.before=p.before;
        if(p.wound.observed)row.before=p.wound.before;
        if(p.receipt.hasAfterIssueHp){row.after=p.receipt.afterIssueHp;row.readAt=p.receipt.afterIssueAt;}
        else if(p.melee.readHealth){row.after=p.melee.after;row.readAt=p.service.lastCheck;}
        else if(p.wound.observed){row.after=p.wound.after;row.readAt=p.service.lastCheck;}
        row.refusal=p.firstRefusal?p.firstRefusal:p.receipt.attempt.fault;
    }
    void BeginTrace(Slot& s){
        const auto& e=s.event;
        if(s.kind==Kind::Request&&(IsMelee(e.cause)||e.cause==Cause::MeasuredMelee||
           e.cause==Cause::HealthOnly||e.cause==Cause::SwitchbladeFinishHealth)){
            s.meleeIndex=++contactCount_;
            auto& row=(*contacts_)[s.meleeIndex%contacts_->size()];
            row={{e.scope,e.target,e.serial},s.meleeIndex,s.at};row.receiver=receiver_;
            if(!receiver_&&e.health.Valid()){row.before=e.health.before;row.after=e.health.after;}
        }
        if(trace_)s.trace=trace_->Begin(s.event,generation_,s.at,receiver_);
        if(auto r=Trace(s))r->service=s.progress.service;
    }
    struct HealthReceipt {Event event{};Time at{};Kind kind{};bool host{};BulletApplication application{};MeleeApplication melee{};bool expired{};WoundReadback wound{};ReceiverService service{};bool issued{};const char* firstRefusal{};};
    std::array<HealthReceipt,16> healthHistory_{};
    std::array<HealthReceipt,16> bulletHistory_{};
    std::array<HealthReceipt,16> meleeHistory_{};
    std::array<HealthReceipt,16> measuredHistory_{};
    unsigned measuredCount_{};
    unsigned healthHistoryCount_{},bulletHistoryCount_{},meleeHistoryCount_{};
    // Keep the bounded retransmit and deduplication rings off native worker stacks.
    std::vector<Slot> slots_;
    std::vector<Receipt> receipts_;
    std::uint64_t highest_{},next_{},generation_{};
    mutable std::mutex mutex_;
    Digest key_{};
    Scope scope_{};
    Time linkedAt_{},lastReady_{},connection_{};
    const Origin origin_;
    bool receiver_{},paired_{},ready_{},hostReactions_{},lethalContacts_{},terminalFinishers_{},signedStun_{},thrownStun_{},stockProjectile_{},knee_{},leg_{};
    // Counts survive encounter resets. The complete target and the local seat disambiguate recycled serials.
    using RelayKey=std::array<Time,10>;
    std::map<RelayKey,std::map<std::string_view,Time>> relay_;
    unsigned relayLost_{};
    void NoteRelay(const Event& e,const char* step){
        if(origin_!=Origin::Guest)return;
        unsigned family{};
        if(e.cause==Cause::Bullet||e.cause==Cause::MeasuredBullet)family=1;
        else if(IsMelee(e.cause)||e.cause==Cause::MeasuredMelee||e.cause==Cause::SwitchbladeFinishHealth)family=2;
        else return;
        const RelayKey k{e.scope.hostBoot,e.scope.guestBoot,e.scope.run,e.scope.encounter,e.target.spawner,
            e.target.occurrence,e.target.hostId,e.target.guestId,family,receiver_};
        if(relay_.size()<4096||relay_.contains(k))++relay_[k][step];
        else ++relayLost_;
    }
    void AttachBlow(Event& e)const{
        if(!lethalContacts_||!captureBlow||!e.health.Valid()||e.health.after!=0)return;
        auto hit=captureBlow(origin_==Origin::Host?e.target.hostId:e.target.guestId);
        if(hit.Valid()&&(!e.hostContact||e.hostContact.weapon==hit.weapon)&&(!e.bullet.weapon||e.bullet.weapon==hit.weapon))e.blow=hit;
    }
    bool LocalHost()const{return origin_==Origin::Host?!receiver_:receiver_;}
    static void TraceImpact(const Event& e,bool incoming){
        namespace mt=melee_trace;
        const auto* log=mt::memory.load();if(!log||mt::Load(log->h.hostBoot)!=e.scope.hostBoot||
            mt::Load(log->h.guestBoot)!=e.scope.guestBoot||mt::Load(log->h.run)!=e.scope.run||
            mt::Load(log->h.encounter)!=e.scope.encounter||mt::SubjectById(mt::Load(log->h.role)==1?e.target.hostId:e.target.guestId)<0)return;
        if(e.cause==Cause::WeaponMelee){
            const auto& xyz=e.melee.worldPoint;const auto& dir=e.melee.direction;
            mt::Edge(mt::SourceWound,incoming?5:4,e.serial,0,{e.target.hostId,e.target.guestId,mt::Bits(xyz[0],xyz[1]),
                mt::Bits(xyz[2],dir[0]),mt::Bits(dir[1],dir[2])});
        }
        if(e.health.Valid()||e.hostContact){
            mt::Edge(mt::SourceWound,incoming?7:6,e.serial,0,{e.target.hostId,e.target.guestId,mt::Bits(e.health.before,e.health.after),
                e.hostContact.weapon,static_cast<unsigned>(e.cause)});
        }
    }
    void RecordHealthReceipt(const Event& e,Kind kind,Time now,const Progress& progress={},bool timedOut=false){
        if(kind==Kind::Request)TraceImpact(e,true);
        const bool hostOrigin=origin_==Origin::Host;
        const bool mayReact=!progress.pairedDebit&&(!progress.melee.reaction.checked||progress.melee.reaction.allowed);
        if(receiver_&&mayReact&&kind==Kind::Applied&&progress.victim)
            clicker_reaction::ledger.AppliedHit({e.scope,e.target,e.serial,hostOrigin},progress.victim);
        if(receiver_&&mayReact&&kind==Kind::Applied&&e.health.Valid()&&e.health.after>0&&
           (!hostOrigin||(hostReactions_&&progress.wound.observed&&!progress.wound.rosterOnly&&progress.wound.after==e.health.after))&&
           clicker_reaction::Eligible(e.target.spawner,clicker_reaction::Bullet(e.cause))){
            const bool bullet=clicker_reaction::Bullet(e.cause);
            clicker_reaction::ledger.Settled({e.scope,e.target,e.serial,hostOrigin},bullet,0,e.bullet.contact.item!=0,progress.victim);
        }
        if(receiver_&&kind==Kind::Applied&&e.cause==Cause::ThrownImpact)
            clicker_reaction::ledger.Settled({e.scope,e.target,e.serial,hostOrigin},false,e.impactGeneration,e.bullet.contact.item!=0);
        if(Measured(e.cause))measuredHistory_[measuredCount_++%measuredHistory_.size()]={e,now,kind,LocalHost(),{},{},timedOut,progress.wound,progress.service,progress.issued,progress.firstRefusal};
        if(e.cause==Cause::HealthOnly)healthHistory_[healthHistoryCount_++%healthHistory_.size()]={e,now,kind,LocalHost()};
        if(e.cause==Cause::Bullet)bulletHistory_[bulletHistoryCount_++%bulletHistory_.size()]={e,now,kind,LocalHost(),progress.bullet,{},timedOut};
        if(e.cause==Cause::WeaponMelee)meleeHistory_[meleeHistoryCount_++%meleeHistory_.size()]={e,now,kind,LocalHost(),{},progress.melee,timedOut};
    }
    void Reset(const char* reason,Time now=0) {
        for(const auto& s:slots_)ContactState(s,now,reason);
        if(trace_)for(auto& s:slots_)if(auto r=Trace(s);r&&!r->closed){r->end=reason;r->closed=now;}
        std::fill(slots_.begin(),slots_.end(),Slot{});std::fill(receipts_.begin(),receipts_.end(),Receipt{});highest_=next_=lastReady_=0;++generation_;}
    bool Fresh(Time now) const {return paired_&&ready_&&scope_&&now>=linkedAt_&&now-linkedAt_<=500;}
    clicker_reaction::WoundAgreement Wounds(Time now)const{
        const bool live=Fresh(now);
        return {live&&(origin_==Origin::Guest||hostReactions_),live&&signedStun_,thrownStun_,knee_,leg_};
    }
    Slot* Empty() {for(auto& s:slots_)if(!s.event.serial)return &s;return nullptr;}
    Slot* Find(std::uint64_t serial) {for(auto& s:slots_)if(s.event.serial==serial)return &s;return nullptr;}
    static Time Age(const Slot& slot,Time now){
        const auto limit=ReceiptLife(slot.event);
        return now<slot.at?limit:(std::min)(now-slot.at,limit)+slot.originAge;
    }
    void Mark(const Event& event,Kind kind,unsigned trace){
        highest_=(std::max)(highest_,event.serial);
        if(highest_-event.serial<receipts_.size())receipts_[event.serial%receipts_.size()]={event,kind,trace};
    }
    std::uint64_t Enqueue(Scope scope,Target target,Cause cause,float amount,Time now,std::uint64_t move=0,Time observed=0,BulletImpact bullet={},MeleeImpact melee={},BulletOrigin origin={},HealthChange health={},HostContact contact={},Blow authored={},FinisherStage stage={},unsigned impactGeneration=0){
        std::lock_guard lock(mutex_);
        Event e{scope,next_+1,target,amount,cause,move,bullet,melee,health,contact};
        e.impactGeneration=impactGeneration;
        if(!stockProjectile_||TerminalImpact(e)||(origin_==Origin::Host&&cause!=Cause::ThrownImpact))e.bullet.contact={};
        const bool thrown=cause==Cause::ThrownImpact;
        if(thrown&&!thrownStun_)return 0;
        // now is the native contact time. The network thread can refresh this same
        // connection before the contact returns. Preserve the contact's original age.
        if(cause==Cause::MeasuredExplosive&&(!lethalContacts_||!authored.Valid()||
           authored.cause!=BlowCause::Explosive||authored.weapon!=contact.weapon))return false;
        if(terminalFinishers_&&stage){e.finisher=stage;e.blow=authored;}
        const Time born=observed?observed:now;
        const Time latest=(std::max)(now,linkedAt_);
        if((!thrown&&(origin_==Origin::Host)!=bool(contact))||receiver_||!paired_||scope_!=scope||!lastReady_||
           latest<lastReady_||latest-lastReady_>=LifeMs||!now||born>now||latest-born>=LifeMs||!Valid(e))return false;
        if(auto s=Empty()){
            if(lethalContacts_&&authored.Valid()&&e.health.Valid()&&e.health.after==0&&e.hostContact.weapon==authored.weapon)e.blow=authored;
            else if(!e.finisher)AttachBlow(e);
            ++next_;*s={e,born};s->origin=origin;BeginTrace(*s);++queued;TraceImpact(e,false);return e.serial;}
        ++overflow;return false;
    }
public:
    static inline Blow (*captureBlow)(std::uint64_t){};
    explicit Channel(Origin origin=Origin::Guest,ReceiptTrace* trace=nullptr):trace_(trace),slots_(96),receipts_(encounter_join::GuestHitReceiptWindow),origin_(origin){}
    std::string MeleeJson()const{
        auto history=std::make_unique<Contacts>();Time total{};
        {std::lock_guard lock(mutex_);*history=*contacts_;total=contactCount_;}
        std::ostringstream out;out<<std::boolalpha<<"{\"total\":"<<total<<",\"rows\":[";
        const auto count=(std::min<Time>)(total,history->size());
        for(Time i=0;i<count;++i){
            const auto& r=(*history)[(total-count+i+1)%history->size()];
            out<<(i?",{":"{");r.id.Write(out);
            out<<",\"ownerHost\":"<<(origin_==Origin::Host)<<",\"receiver\":"<<r.receiver
               <<",\"book\":"<<r.book<<",\"generation\":"<<r.generation
               <<(r.receiver?",\"received\":" : ",\"queued\":")<<r.at
               <<",\"issuedAt\":"<<r.issuedAt<<",\"readAt\":"<<r.readAt<<",\"protected\":"<<r.protectedHit
               <<",\"beforeHp\":"<<(r.before>=0?std::to_string(r.before):"null")
               <<",\"afterHp\":"<<(r.after>=0?std::to_string(r.after):"null")
               <<",\"reaction\":"<<std::quoted(!r.reaction.checked?"unobserved":r.reaction.allowed?"allowed":"blocked")
               <<",\"finalAt\":"<<r.finished<<",\"result\":"<<std::quoted(r.result)
               <<",\"reason\":"<<std::quoted(r.refusal?r.refusal:"")<<'}';
        }
        out<<"]}";return out.str();
    }
    std::string ReceiptJson()const{return trace_?trace_->Json(mutex_):"null";}
    std::atomic<std::uint64_t> queued{},applied{},refused{},acknowledged{},expired{},overflow{},duplicates{},retried{};
    std::string ReceiptsJson(Cause cause)const{
        const bool bullets=cause==Cause::Bullet,melee=cause==Cause::WeaponMelee;
        decltype(measuredHistory_) history;
        unsigned used{};
        {
            std::lock_guard lock(mutex_);
            history=Measured(cause)?measuredHistory_:melee?meleeHistory_:bullets?bulletHistory_:healthHistory_;
            used=Measured(cause)?measuredCount_:melee?meleeHistoryCount_:bullets?bulletHistoryCount_:healthHistoryCount_;
        }
        std::string out="[";
        const auto size=static_cast<unsigned>(history.size());
        const auto count=(std::min)(used,size);
        for(unsigned i=0;i<count;++i){
            const auto& r=history[(used-count+i)%size];
            const auto& e=r.event;
            if(i)out+=',';
            out+="{\"host\":"+std::string(r.host?"true":"false")+",\"tick\":"+std::to_string(r.at)+
                ",\"hostBoot\":"+std::to_string(e.scope.hostBoot)+",\"guestBoot\":"+std::to_string(e.scope.guestBoot)+
                ",\"run\":"+std::to_string(e.scope.run)+",\"encounter\":"+std::to_string(e.scope.encounter)+",\"serial\":"+std::to_string(e.serial)+
                ",\"spawner\":"+std::to_string(e.target.spawner)+",\"occurrence\":"+std::to_string(e.target.occurrence)+
                ",\"hostId\":"+std::to_string(e.target.hostId)+",\"guestId\":"+std::to_string(e.target.guestId)+",\"amount\":"+std::to_string(e.amount)+
                ",\"result\":\""+(r.expired?"expired":r.kind==Kind::Applied?"applied":"refused")+"\"";
            if(r.melee.protectedGeneration)out+=",\"protectedGeneration\":"+std::to_string(r.melee.protectedGeneration)+
                ",\"protectedAttackerBoot\":"+std::to_string(e.scope.guestBoot);
            if(e.hostContact){
                const char* state="waiting";
                switch(r.wound.state){
                    case WoundState::Changed:state="changed";break;
                    case WoundState::AlreadyIncluded:state="already-included";break;
                    case WoundState::DeathObserved:state="death-observed";break;
                    case WoundState::DeathReported:state="awaiting-local-death";break;
                    default:break;
                }
                out+=",\"attack\":\""+std::string(e.cause==Cause::MeasuredExplosive?"explosive":e.cause==Cause::MeasuredBullet?"bullet":"melee")+"\",\"weaponId\":\""+std::to_string(e.hostContact.weapon)+"\""+
                     ",\"rawAmount\":"+(e.hostContact.raw>0?std::to_string(e.hostContact.raw):"null")+",\"hostBeforeHp\":"+std::to_string(e.health.before)+",\"hostAfterHp\":"+std::to_string(e.health.after);
                if(!r.host)out+=",\"guestOutcome\":\""+std::string(state)+"\",\"guestBeforeHp\":"+(r.wound.observed?std::to_string(r.wound.before):"null")+
                                ",\"guestAfterHp\":"+(r.wound.observed?std::to_string(r.wound.after):"null")+
                                ",\"guestRosterOnly\":"+(r.wound.rosterOnly?"true":"false");
            }else if(Measured(e.cause))out+=",\"attack\":\""+std::string(e.cause==Cause::MeasuredBullet?"bullet":"melee")+"\",\"guestBeforeHp\":"+std::to_string(e.health.before)+",\"guestAfterHp\":"+std::to_string(e.health.after);
            if(r.wound.retirementReason)out+=",\"retirementReason\":\""+std::string(r.wound.retirementReason)+"\"";
            if(Measured(e.cause)&&r.service.received){
                if(r.firstRefusal)out+=",\"firstRefusal\":\""+std::string(r.firstRefusal)+"\"";
                const auto& service=r.service;
                out+=",\"receiverService\":{\"receivedTick\":"+std::to_string(service.received)+
                     ",\"senderAgeMs\":"+std::to_string(service.senderAge)+",\"checks\":"+std::to_string(service.checks)+
                     ",\"firstCheckTick\":"+std::to_string(service.firstCheck)+",\"lastCheckTick\":"+std::to_string(service.lastCheck)+
                     ",\"waitedForSerial\":"+std::to_string(service.waitedForSerial)+",\"issueAttempted\":"+(r.issued?"true}":"false}");
            }
            if(e.cause==Cause::SwitchbladeFinishHealth)
                out+=",\"knifeFinisherHealth\":true";
            if(!e.hostContact&&Measured(e.cause)&&r.host&&r.wound.observed)
                out+=",\"hostBeforeHp\":"+std::to_string(r.wound.before)+",\"hostAfterHp\":"+std::to_string(r.wound.after);
            if(bullets){
                if(HasMeasuredImpact(e))out+=",\"guestBeforeHp\":"+std::to_string(e.health.before)+",\"guestAfterHp\":"+std::to_string(e.health.after)+",\"effectiveDamage\":"+std::to_string(DebitAmount(e));
                const auto vec=[](const auto& v){return "["+std::to_string(v[0])+","+std::to_string(v[1])+","+std::to_string(v[2])+"]";};
                const auto vec4=[](const auto& v){return "["+std::to_string(v[0])+","+std::to_string(v[1])+","+std::to_string(v[2])+","+std::to_string(v[3])+"]";};
                out+=",\"weapon\":"+std::to_string(e.bullet.weapon)+",\"direction\":"+vec(e.bullet.direction);
                if(e.bullet.world){
                    const auto& info=*e.bullet.world;
                    out+=",\"worldPoint\":"+vec4(info.point)+",\"worldRay\":"+vec4(e.bullet.WorldRay())+
                        ",\"attackType\":0,\"reactionKind\":"+std::to_string(info.kind)+",\"reactionZone\":"+std::to_string(info.zone);
                }else out+=",\"localPoint\":"+vec(e.bullet.localPoint);
                if(r.host){
                    const auto& a=r.application;
                    const auto flag=[](bool v){return v?"true":"false";};
                    out+=",\"dispatch\":{\"entered\":"+std::string(flag(a.entered))+",\"returned\":"+flag(a.returned)+
                        ",\"point\":"+vec(a.point)+",\"direction\":"+vec(a.direction)+",\"beforeHp\":"+std::to_string(a.before)+
                        ",\"afterHp\":"+(a.readHealth?std::to_string(a.after):"null")+",\"nativeKilled\":"+flag(a.killed)+
                        ",\"mirroredDeathShot\":"+(a.sawMirroredDeath?std::to_string(a.mirroredDeathShot):"null")+
                        ",\"healthAlreadySettled\":"+flag(a.healthAlreadySettled)+
                        ",\"responseAfterDeathOrder\":"+flag(a.reactionOnly)+",\"damageWindowClosed\":"+flag(a.damageWindowClosed)+",\"confirmationOnly\":"+flag(a.confirmationOnly)+",\"waitReason\":"+(a.waitReason?"\""+std::string(a.waitReason)+"\"":"null")+
                        ",\"stockEventObserved\":"+flag(a.stockEvent)+",\"anonymousAtEntry\":"+flag(a.anonymousAtEntry)+
                        ",\"withheld\":"+flag(a.withheld)+",\"stockWeapon\":"+(a.stockEvent?std::to_string(a.stockWeapon):"null")+
                        ",\"stockAmount\":"+(a.stockEvent?std::to_string(a.stockAmount):"null")+
                        ",\"stockPoint\":"+(a.stockEvent?vec(a.stockPoint):"null")+
                        ",\"stockDirection\":"+(a.stockEvent?vec(a.stockDirection):"null")+
                        ",\"stockSourceWasGuest\":"+(a.stockEvent?flag(a.guestSource):"null");
                    if(e.bullet.world){
                        const auto& call=a.nativeAttack;
                        out+=",\"debitEntered\":"+std::string(flag(call.debitEntered))+",\"debitReturned\":"+flag(call.debitReturned)+
                            ",\"responseEntered\":"+flag(call.responseEntered)+",\"responseReturned\":"+flag(call.responseReturned)+
                            ",\"reactionDebitsBlocked\":"+std::to_string(call.reactionDebitsBlocked)+
                            ",\"responsePoint\":"+(a.stockEvent?vec4(a.responsePoint):"null")+
                            ",\"responseRay\":"+(a.stockEvent?vec4(a.responseRay):"null")+
                            ",\"responseKind\":"+(a.stockEvent?std::to_string(a.responseKind):"null")+
                            ",\"responseZone\":"+(a.stockEvent?std::to_string(a.responseZone):"null");
                    }
                    out+="}";
                }
            }
            if(melee){
                const auto vec=[](const auto& v){return "["+std::to_string(v[0])+","+std::to_string(v[1])+","+std::to_string(v[2])+","+std::to_string(v[3])+"]";};
                out+=",\"attackType\":1,\"weapon\":"+std::to_string(e.melee.weapon)+",\"worldPoint\":"+vec(e.melee.worldPoint)+",\"direction\":"+vec(e.melee.direction);
                if(r.host){
                    const auto flag=[](bool b){return b?"true":"false";};
                    const auto& a=r.melee;
                    out+=",\"debitEntered\":"+std::string(flag(a.debitEntered))+",\"debitReturned\":"+flag(a.debitReturned)+
                        ",\"responseEntered\":"+flag(a.responseEntered)+",\"responseReturned\":"+flag(a.responseReturned)+
                        ",\"guestSource\":"+flag(a.guestSource)+",\"beforeHp\":"+((a.debitEntered||a.readHealth)?std::to_string(a.before):"null")+
                        ",\"afterHp\":"+(a.readHealth?std::to_string(a.after):"null")+",\"nativeKilled\":"+flag(a.killed)+
                        ",\"reactionDebitsBlocked\":"+std::to_string(a.reactionDebitsBlocked);
                }
            }
            out+="}";
        }
        return out+"]";
    }
    std::string RelayJson()const{
        decltype(relay_) rows;unsigned lost{};
        {const std::lock_guard lock(mutex_);rows=relay_;lost=relayLost_;}
        std::ostringstream out;out<<"{\"uncounted\":"<<lost<<",\"rows\":[";bool comma=false;
        for(const auto& [k,events]:rows){
            if(comma)out<<',';comma=true;out<<"{\"target\":[";
            for(unsigned i=0;i<8;++i){if(i)out<<',';out<<k[i];}
            out<<"],\"attack\":"<<std::quoted(k[8]==1?"shot":"melee")<<",\"host\":"<<k[9]<<",\"events\":{";
            bool next=false;
            for(const auto& [reason,count]:events){if(next)out<<',';next=true;out<<std::quoted(reason)<<':'<<count;}
            out<<"}}";
        }
        out<<"]}";return out.str();
    }
    std::string HealthReceiptsJson(bool bullets=false)const{return ReceiptsJson(bullets?Cause::Bullet:Cause::HealthOnly);}
    void Clear() {std::lock_guard lock(mutex_);Reset("cleared");SecureZeroMemory(key_.data(),key_.size());scope_={};paired_=false;linkedAt_=0;}
    void Pair(const Digest& key) {
        const std::string_view label=origin_==Origin::Host?"Standalone-r41-host-enemy-hit":"Standalone-r23-guest-enemy-hit";
        std::lock_guard lock(mutex_);Reset("paired");scope_={};linkedAt_=0;
        key_=encounter_join::Hmac(key,{reinterpret_cast<const std::uint8_t*>(label.data()),label.size()});paired_=true;
    }
    void Link(Scope scope,bool host,Time now,bool ready=true,bool hostReactions=false,bool lethalContacts=false,bool terminalFinishers=false,bool signedStun=false,bool thrownStun=false,bool stockProjectile=false,bool knee=false,bool leg=false,Time connection=0) {
        std::lock_guard lock(mutex_);
        connection_=connection;
        signedStun_=ready&&signedStun;thrownStun_=signedStun_&&thrownStun;
        knee_=signedStun_&&knee;leg_=knee_&&leg;
        stockProjectile_=ready&&stockProjectile;
        ready_=ready&&static_cast<bool>(scope);hostReactions_=ready_&&hostReactions;lethalContacts_=ready_&&lethalContacts;terminalFinishers_=lethalContacts_&&terminalFinishers&&origin_==Origin::Guest;
        const bool receive=origin_==Origin::Host?!host:host;
        if(scope){if(scope!=scope_||receive!=receiver_)Reset("scope changed",now);scope_=scope;receiver_=receive;}
        if(ready_&&paired_)lastReady_=now;
        linkedAt_=now;
    }
    std::uint64_t QueueThrownImpact(Scope scope,Target target,unsigned generation,Time now,ProjectileContact contact={}){
        BulletImpact projectile{};projectile.contact=contact;
        return Enqueue(scope,target,Cause::ThrownImpact,0,now,0,0,projectile,{},{},{},{},{},{},generation);
    }
    bool Queue(Scope scope,Target target,float amount,Time now,std::uint64_t move=0,bool stockMelee=false){
        const auto cause=move?Cause::Melee:(stockMelee?Cause::StockMelee:Cause::Contact);
        return Enqueue(scope,target,cause,amount,now,move)!=0;
    }
    bool QueueOpening(Scope scope,Target target,Time now,std::uint64_t move){
        return Enqueue(scope,target,Cause::Opening,12.f,now,move)!=0;
    }
    bool QueueFinisher(Scope scope,Target target,Time now,std::uint64_t move=0){return Enqueue(scope,target,Cause::Finisher,0.f,now,move)!=0;}
    bool QueueHealthOnly(Scope scope,Target target,float amount,Time observed,Time now){
        return Enqueue(scope,target,Cause::HealthOnly,amount,now,0,observed)!=0;
    }
    std::uint64_t QueueMeasured(Scope scope,Target target,Cause cause,HealthChange change,Time now,FinisherStage stage={},Blow physical={}){
        const float amount=cause==Cause::SwitchbladeFinishHealth?SwitchbladeFinishAmount:change.before-change.after;
        return Measured(cause)?Enqueue(scope,target,cause,amount,now,0,0,{},{},{},change,{},physical,stage):0;
    }
    std::uint64_t QueueMeasuredImpact(Scope scope,Target target,float raw,const BulletImpact& response,HealthChange change,Time now){
        if(!change.Valid()||!response.world||response.world->kind!=1)return 0;
        return Enqueue(scope,target,Cause::Bullet,raw,now,0,0,response,{},{},change);
    }
    std::uint64_t QueueHostWound(Scope scope,Target target,Cause cause,HealthChange change,HostContact contact,Time now,Blow authored={}){
        return Measured(cause)&&contact?Enqueue(scope,target,cause,change.before-change.after,now,0,0,{},{},{},change,contact,authored):0;
    }
    std::uint64_t QueueBullet(Scope scope,Target target,float amount,Time now,const BulletImpact& bullet,BulletOrigin origin={}){
        if(bullet.world&&(!origin||bullet.world->kind))return 0;
        return Enqueue(scope,target,Cause::Bullet,amount,now,0,0,bullet,{},origin);
    }
    // The authenticated hit number exists before local death can be observed.
    // Attach only the measured NPC response for this shooter, victim generation and contact.
    bool AttachBullet(Scope scope,Target target,BulletOrigin origin,float amount,const BulletImpact& observed,
                      Time now,std::uint64_t activeSerial){
        if(!origin||!observed||!observed.world||observed.world->kind!=1)return false;
        std::lock_guard lock(mutex_);
        if(receiver_||scope!=scope_||!Fresh(now))return false;
        Slot* match{};
        for(auto& s:slots_){
            const auto& e=s.event;
            if(s.origin!=origin||s.sent||e.target!=target||e.amount!=amount||e.bullet.weapon!=observed.weapon||
               !e.bullet.world||e.bullet.world->kind||Age(s,now)>=LifeMs||(activeSerial&&e.serial!=activeSerial))continue;
            if(!activeSerial&&(e.bullet.world->point!=observed.world->point||e.bullet.direction!=observed.direction||
                e.bullet.world->directionW!=observed.world->directionW))continue;
            if(match)return false;
            match=&s;
        }
        if(!match)return false;
        match->event.bullet=observed;
        if(!stockProjectile_||(match->pendingBulletHealth.Valid()&&match->pendingBulletHealth.after==0.f))match->event.bullet.contact={};
        if(match->pendingBulletHealth.Valid()){match->event.health=match->pendingBulletHealth;AttachBlow(match->event);}
        if(auto r=Trace(*match))r->Describe(match->event);
        return true;
    }
    void FinishBullet(Scope scope,std::uint64_t serial,BulletOrigin origin,bool healthSeen,HealthChange change={},bool unknownReaction=false,
                      const BulletImpact& observed={},float raw=0.f){
        std::lock_guard lock(mutex_);
        auto* s=Find(serial);
        if(receiver_||scope!=scope_||!s||!origin||s->origin!=origin)return;
        auto& e=s->event;
        if(!s->sent&&e.bullet.world&&change.Valid()){
            if(e.bullet.world->kind==1){
                // The NPC response attached to this shot before the damage callback returned.
                e.health=change;
            }else if(observed&&observed.world&&observed.world->kind==1&&observed.weapon==e.bullet.weapon&&
                     std::isfinite(raw)&&raw>0.f&&raw<=MaxAmount){
                e.bullet=observed;e.health=change;e.amount=raw;
            }else if(unknownReaction||std::fabs(change.after-(std::max)(0.f,change.before-e.amount))>.001f){
                e.bullet={};e.cause=Cause::MeasuredBullet;e.health=change;e.amount=change.before-change.after;
                s->origin={};
            }else{
                // A uniquely matching NPC response can still arrive before the first transmission.
                s->pendingBulletHealth=change;
            }
        }
        if(!stockProjectile_||TerminalImpact(e))e.bullet.contact={};
        AttachBlow(e);
        s->dispatched=true;s->healthSeen|=healthSeen;
        if(auto r=Trace(*s))r->Describe(e);
    }
    std::uint64_t QueueWeaponMelee(Scope scope,Target target,float amount,Time now,const MeleeImpact& melee){
        return Enqueue(scope,target,Cause::WeaponMelee,amount,now,0,0,{},melee);
    }
    bool Receive(Bytes wire,Time now) {
        if(!IsWire(wire)||(IsHostWound(wire)||clicker_reaction::HostWire(wire))!=(origin_==Origin::Host))return false;
        std::unique_lock lock(mutex_);
        if(clicker_reaction::IsWire(wire)){
            clicker_reaction::Key id{};clicker_reaction::Witness w{};
            if(receiver_&&paired_&&scope_&&clicker_reaction::Decode(key_,wire,id,w,Wounds(now))&&id.scope==scope_&&
               (w.StopsStun()||w.thrownImpact||clicker_reaction::Eligible(id.target.spawner,w.firearmWitness)))
                clicker_reaction::ledger.Peer(id,w,now,(w.Timed()||w.copyNumber)?stage_priority::measuredTransitMs.load():0.,connection_);
            return true;
        }
        Kind kind{};Event e{};unsigned age{};
        const auto reject=[&](const char* reason,bool decoded=true){
            if(trace_){
                const auto offset=IsProjectile(wire)?ProjectileHeader:IsBlow(wire)?BlowHeader+(wire[3]=='2'?33u:0u):0u;
                trace_->Reject(generation_,now,receiver_,reason,decoded?&e:nullptr,kind,
                               wire.size()>=offset?wire.subspan(offset):Bytes{});
            }
            return true;
        };
        if(!Fresh(now))return reject("link not fresh",false);
        if(IsProjectile(wire)&&!stockProjectile_)return reject("projectile support",false);
        if(!Decode(key_,wire,kind,e,age))return reject("decode failed",false);
        if(e.scope!=scope_)return reject("scope mismatch");
        if(e.cause==Cause::ThrownImpact&&!thrownStun_)return reject("throw support");
        if(e.finisher&&!terminalFinishers_)return reject("finisher support");
        if((kind==Kind::Request)!=receiver_)return reject("wrong direction");
        terminal_finisher::Life life{};
        if(receiver_&&(e.finisher||(origin_==Origin::Guest&&terminal_finisher::PossiblePairHit(e)))){
            const auto epoch=generation_;
            lock.unlock();life=terminal_finisher::Snapshot(e.scope,e.target);lock.lock();
            if(epoch!=generation_||!receiver_||e.scope!=scope_||(e.finisher&&!terminalFinishers_)||!Fresh(now))return reject("binding changed during snapshot");
        }
        auto slot=Find(e.serial);
        if(!receiver_){
            if(!slot)return reject("no pending request");
            if(slot->event!=e)return reject("receipt identity mismatch");
            if((slot->origin||origin_==Origin::Host)&&!slot->sent)return reject("receipt before send");
            if(auto r=Trace(*slot)){
                r->lastReceive=r->closed=now;r->end="acknowledged";
                r->outcome=kind==Kind::Applied?"applied":"refused";
            }
            ContactState(*slot,now,kind==Kind::Applied?"applied":"refused");
            RecordHealthReceipt(e,kind,now);if(kind==Kind::Refused)++refused;++acknowledged;*slot={};
            return true;
        }
        if(slot){if(e.finisher&&e==slot->event)terminal_finisher::journal.Record(life,terminal_finisher::Note::HitDuplicate,now,&e);
            if(auto r=Trace(*slot)){
                if(e==slot->event){++r->duplicates;r->lastReceive=now;}
                else reject("pending serial conflict");
            }
            ++duplicates;return true;}
        slot=Empty();if(!slot){++overflow;return reject("no receiver slot");}
        *slot={e,now};slot->originAge=age;
        slot->progress.finisherBook=life.book;slot->progress.finisherGeneration=life.generation;
        // Anchor every authenticated player action to its first local receipt; duplicate requests never refresh it.
        slot->progress.service.received=now;
        slot->progress.service.senderAge=age;
        if(e.serial<=highest_){
            const auto delta=highest_-e.serial;
            const auto& saved=receipts_[e.serial%receipts_.size()];
            if(delta>=receipts_.size()){slot->kind=Kind::Refused;++duplicates;}
            else if(saved.event.serial==e.serial){
                const bool match=saved.event==e;
                slot->kind=match?saved.kind:Kind::Refused;++duplicates;
                if(match)slot->trace=saved.trace;
            }
        }
        if(auto r=Trace(*slot)){
            ++r->duplicates;++r->repliesFromCache;r->lastReceive=now;
        }else{
            BeginTrace(*slot);
            if(auto entry=Trace(*slot);entry&&slot->kind!=Kind::Request){
                entry->outcome=slot->kind==Kind::Applied?"applied":"refused";entry->decision=now;
                entry->reason=highest_-e.serial>=receipts_.size()?"outside receipt window":
                    receipts_[e.serial%receipts_.size()].event==e?"cached decision":"cached serial conflict";
            }
        }
        if(slot->kind==Kind::Request)NoteRelay(e,"received");
        else if(e.finisher)terminal_finisher::journal.Record(life,terminal_finisher::Note::HitDuplicate,now,&e);
        return true;
    }
    template<class Apply> void Drain(Time now,Apply&& apply) {
        DrainCurrent([now]{return now;},apply);
    }
    template<class Clock,class Apply,class Observer=std::nullptr_t>
    void DrainCurrent(Clock&& uptime,Apply&& apply,Observer observed=nullptr) {
        for(unsigned i=0;i<8;++i){
            Event work{};Progress progress{};std::uint64_t generation{};unsigned traceIndex{};
            Time now{};
            {
                // Read the process clock after locking the same state that Link updates.
                // A script-frame timestamp may predate a refresh even on a healthy connection.
                std::lock_guard lock(mutex_);
                now=uptime();
                if(!receiver_||!Fresh(now))return;
                for(auto& s:slots_)if(s.event.serial&&!s.busy&&s.kind==Kind::Request&&now>=s.at&&Age(s,now)<ReceiptLife(s.event)&&now>=s.due){
                    // Distinct targets can progress independently. On one target,
                    // resolve an earlier write before observing the next debit.
                    if(!s.progress.issued){
                        const auto earlier=std::find_if(slots_.begin(),slots_.end(),[&](const Slot& old){
                            return old.kind==Kind::Request&&old.event.serial&&old.event.serial!=s.event.serial&&old.event.target==s.event.target&&
                                (old.busy||((old.progress.issued||old.event.serial<s.event.serial)&&Age(old,now)<LifeMs));
                        });
                        if(earlier!=slots_.end()){
                            if(s.progress.service.received)s.progress.service.waitedForSerial=earlier->event.serial;
                            if(auto r=Trace(s)){r->service=s.progress.service;++r->blocked;}
                            continue;
                        }
                    }
                    auto& service=s.progress.service;
                    if(service.received){
                        if(!service.checks)service.firstCheck=now;
                        service.lastCheck=now;
                        ++service.checks;
                    }
                    if(s.event.cause==Cause::SwitchbladeFinishHealth&&!s.progress.issued&&Age(s,now)>=LifeMs)
                        s.progress.knifeReadbackOnly=true;
                    if(TerminalImpact(s.event)&&!s.progress.issued&&Age(s,now)>=LifeMs){
                        s.progress.bullet.damageWindowClosed=true;
                        if(!s.progress.bullet.waitReason)s.progress.bullet.waitReason="native damage window elapsed";
                    }
                    traceIndex=s.trace;
                    if(auto r=Trace(s)){r->busy=true;r->service=service;}
                    s.busy=true;work=s.event;progress=s.progress;generation=generation_;break;
                }
            }
            if(!work.serial)return;
            progress.receipt.attempt={};
            const Result result=apply(work,progress);
            progress.RecordService(work);
            {
                std::lock_guard lock(mutex_);
                auto* s=Find(work.serial);
                if(generation!=generation_||!s||s->event!=work||!s->busy){
                    // Reset can reuse the serial and slot, never the historical trace index.
                    if(traceIndex)trace_->Get(traceIndex)->Discard(progress,result);
                    continue;
                }
                s->busy=false;s->progress=progress;
                const Time completed=(std::max)(now,static_cast<Time>(uptime()));
                ContactState(*s,completed,result==Result::Retry?nullptr:result==Result::Applied?"applied":"refused");
                if(auto r=Trace(*s))r->ResultAt(progress,result,completed);
                if(result==Result::Retry){s->due=completed+ObserveMs;++retried;continue;}
                s->kind=result==Result::Applied?Kind::Applied:Kind::Refused;Mark(work,s->kind,s->trace);
                RecordHealthReceipt(work,s->kind,completed,s->progress);
                NoteRelay(work,result==Result::Applied?"applied":progress.firstRefusal?progress.firstRefusal:
                    progress.bullet.waitReason?progress.bullet.waitReason:"stock settlement refused");
                if(result==Result::Applied)++applied;else ++refused;
            }
            if constexpr(!std::is_same_v<Observer,std::nullptr_t>)observed(work,progress,result);
        }
    }
    template<class Send> void Flush(Time now,Send&& send) {
        std::array<unsigned,24> records{};
        std::array<clicker_reaction::Packet,8> witness{};unsigned witnesses{};
        std::array<std::variant<Datagram,BulletDatagram,MeleeDatagram,WorldBulletDatagram,MeasuredImpactDatagram,HealthDatagram,HostWoundDatagram,std::vector<std::uint8_t>>,24> batch{};unsigned n{};
        {
            std::lock_guard lock(mutex_);
            if(!Fresh(now)){
                if(trace_&&trace_->enabled)for(auto& s:slots_)if(auto r=Trace(s))++r->unready;
                return;
            }
            if(!receiver_)clicker_reaction::ledger.Pending(scope_,now,[&](const auto& k,const auto& w){
                if(!Wounds(now).Allows(w))return false;
                if(witnesses==witness.size())return false;
                const auto packet=clicker_reaction::Encode(key_,k,w,signedStun_,now,knee_,leg_);
                if(!clicker_reaction::IsWire(packet))return false;
                witness[witnesses++]=packet;return true;
            },origin_==Origin::Host);
            for(auto& s:slots_){
                if(!s.event.serial||s.busy||now<s.at)continue;
                const auto age=Age(s,now);
                if(age>=ReceiptLife(s.event)){
                    ContactState(s,now,"expired");
                    if((Measured(s.event.cause)||s.event.cause==Cause::WeaponMelee||s.event.bullet.world)&&s.kind==Kind::Request)
                        RecordHealthReceipt(s.event,Kind::Refused,now,s.progress,true);
                    if(auto r=Trace(s);r&&!r->closed){
                        r->closed=now;
                        r->end=receiver_?(s.kind==Kind::Request?"service expired":"reply expired"):"request expired";
                    }
                    if(receiver_&&s.kind==Kind::Request){
                        Mark(s.event,Kind::Refused,s.trace);
                        NoteRelay(s.event,s.progress.firstRefusal?s.progress.firstRefusal:
                            s.progress.bullet.waitReason?s.progress.bullet.waitReason:"receipt expired");
                    }
                    s={};++expired;continue;
                }
                if(n==batch.size()){if(auto r=Trace(s))++r->batchFull;continue;}
                if((receiver_&&s.kind==Kind::Request)||(s.sent&&now-s.sent<RetryMs))continue;
                if(s.origin&&(!s.dispatched||(!s.event.bullet.world->kind&&(!s.healthSeen||age<RetryMs)))){
                    if(auto r=Trace(s))++r->blocked;
                    continue;
                }
                records[n]=s.trace;
                if(s.event.cause==Cause::ThrownImpact)batch[n++]=Encode(key_,s.kind,s.event,static_cast<unsigned>(age),origin_==Origin::Host);
                else if(s.event.hostContact)batch[n++]=Encode<HostWoundDatagram>(key_,s.kind,s.event,static_cast<unsigned>(age));
                else if(HasMeasuredImpact(s.event))batch[n++]=Encode<MeasuredImpactDatagram>(key_,s.kind,s.event,static_cast<unsigned>(age));
                else if(Measured(s.event.cause))batch[n++]=Encode<HealthDatagram>(key_,s.kind,s.event,static_cast<unsigned>(age));
                else if(s.event.bullet.world)batch[n++]=Encode<WorldBulletDatagram>(key_,s.kind,s.event,static_cast<unsigned>(age));
                else if(s.event.cause==Cause::Bullet)batch[n++]=Encode<BulletDatagram>(key_,s.kind,s.event,static_cast<unsigned>(age));
                else if(s.event.cause==Cause::WeaponMelee)batch[n++]=Encode<MeleeDatagram>(key_,s.kind,s.event,static_cast<unsigned>(age));
                else batch[n++]=Encode(key_,s.kind,s.event,static_cast<unsigned>(age));
                if(s.event.bullet.contact.item){
                    auto extended=std::visit([&](const auto& w){return EncodeProjectile(key_,Bytes(w),s.event.bullet.contact);},batch[n-1]);
                    batch[n-1]=std::move(extended);
                }else if(s.event.blow.weapon){
                    auto extended=std::visit([&](const auto& w){return EncodeBlow(key_,Bytes(w),s.event.blow,s.event.finisher);},batch[n-1]);
                    batch[n-1]=std::move(extended);
                }
                if(!receiver_&&!s.sent)NoteRelay(s.event,"sent");
                if(auto r=Trace(s)){
                    if(!r->sends++)r->firstSend=now;
                    r->lastSend=now;if(receiver_)r->replyKind=static_cast<unsigned>(s.kind);
                    if(receiver_&&!r->closed){r->end="reply batched";r->closed=now;}
                }
                s.sent=now;
                if(receiver_)s={}; // Duplicate requests can always regenerate their receipt.
            }
        }
        for(unsigned i=0;i<witnesses;++i)send(Bytes(witness[i]));
        for(unsigned i=0;i<n;++i)std::visit([&](const auto& packet){
            std::optional<bool> ok;
            if constexpr(std::is_same_v<decltype(send(Bytes(packet))),bool>)ok=send(Bytes(packet));
            else send(Bytes(packet));
            if(records[i])trace_->Sent(records[i],ok);
        },batch[i]);
    }
};
}
