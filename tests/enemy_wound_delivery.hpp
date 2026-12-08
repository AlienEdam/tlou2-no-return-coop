#pragma once
#include "../src/lib/run-join/encounter-join/join_net.hpp"
#include "../src/enemy_wound_wire.hpp"
#include "../src/enemy_wound_pins.hpp"
#include <cstdio>
#include <memory>
#include <stdexcept>

namespace r262_enemy_wound_delivery_tests {
namespace w=standalone::enemy_wounds;
namespace hit=standalone::hits;
namespace injury=standalone::enemy_wound_native;
namespace blood=standalone::enemy_wound_blood;
using Id=w::Id;
using Datagram=std::vector<std::uint8_t>;
using Flight=std::vector<Datagram>;
inline void Check(bool good,const char* reason){if(!good)throw std::runtime_error(reason);}
constexpr hit::Target A{1601,0,501,81},B{1601,1,502,82};
inline w::Room Room(bool host,Id now){
    return {{1001,1002,1,2,now,true,host,true},host?9ULL:19ULL,{103,203}};
}
inline injury::Fields Injury(Id selected=0x1234){
    injury::Fields f{};f.effect=selected;f.table=0x5678;f.joint=0xe5986422566daccfULL;
    f.weapon=0x70ba08b56a9b22ddULL;f.severity=2;f.changedRegions=1;return f;
}
inline blood::Fields Spray(){
    blood::Fields f{};f.kind=blood::Kind::Spray;f.group=blood::Sid("squib-blood");
    f.point={0,1.65f,0,1};f.rotation={0,0,0,1};return f;
}
inline auto Auth(w::Bytes p){encounter_join::Digest secret{};secret[2]=0x85;return encounter_join::Hmac(secret,p);}
inline bool Verify(w::Bytes p,w::Bytes tag){const auto mac=Auth(p);return std::ranges::equal(mac,tag);}
inline Flight Take(w::Channel& from,Id now){
    Flight packets;from.Send(now,Auth,[&](w::Bytes b){packets.emplace_back(b.begin(),b.end());return true;});return packets;
}
inline void Deliver(w::Channel& to,const Flight& packets,Id now){
    for(const auto& bytes:packets)Check(to.Receive(bytes,now,Verify),"partner authenticates each enemy effect");
}
inline void Pair(w::Channel& a,w::Channel& b,Id now,unsigned aMask=3,unsigned bMask=3){
    a.SetLocalFeatures(aMask);b.SetLocalFeatures(bMask);
    for(unsigned i=0;i<3;++i){
        Deliver(b,Take(a,now),now);Deliver(a,Take(b,now),now);
    }
}
inline Datagram Seal(const w::Header& h,const w::Outcome& f){
    w::Buffer buffer{};const auto bytes=w::Encode(buffer,h,f);Check(bytes!=0,"wire codec layout");
    const auto body=w::Bytes(buffer).first(bytes);const auto mac=Auth(body);Datagram out(body.begin(),body.end());out.insert(out.end(),mac.begin(),mac.end());return out;
}
inline void RunDirection(bool host){
    constexpr Id now=2000;
    auto tx=std::make_unique<w::Channel>(),rx=std::make_unique<w::Channel>();
    const auto self=Room(host,now),other=Room(!host,now);tx->Set(self,now);rx->Set(other,now);Pair(*tx,*rx,now);
    const auto scope=w::Scope(self.link);const w::Outcome head=Injury(),blood=Spray();
    Check(w::Valid(head)&&w::Valid(blood),"both native effect shapes eligible");
    Check(tx->Queue(scope,A,head,now,74)==1&&tx->Queue(scope,A,blood,now,74)==2,"each observed result gets own serial");
    const auto initial=Take(*tx,now);Check(initial.size()==2,"both wound and observed spray signed");
    for(const auto& bytes:initial)Check(!tx->Receive(bytes,now,Verify),"self injection refused on both roles");
    auto corrupted=initial.front();corrupted[w::Prefix]^=1;
    Check(!rx->Receive(corrupted,now,Verify),"changed selected effect cannot authenticate");
    auto missingByte=initial.front();missingByte.pop_back();Check(!rx->Receive(missingByte,now,Verify),"truncated effect rejected");
    w::Header h{};w::Outcome f{};
    Check(w::Decode(w::Bytes(initial[0]).first(initial[0].size()-w::MacSize),h,f)&&h.target==A&&f==head,"whole selected wound round-trips");
    auto outOfRoom=h;++outOfRoom.scope.encounter;Check(!rx->Receive(Seal(outOfRoom,f),now,Verify),"signed wrong encounter refused");
    auto swapped=h;std::swap(swapped.seats[0],swapped.seats[1]);Check(!rx->Receive(Seal(swapped,f),now,Verify),"prior or exchanged bodies refused");
    Deliver(*rx,initial,now+2);
    auto conflict=h;conflict.target=B;Check(!rx->Receive(Seal(conflict,f),now+3,Verify),"serial cannot move to another target");
    Check(!rx->Receive(Seal(h,Injury(0x9876)),now+3,Verify),"serial cannot replace previously accepted visual");
    const auto lost=Take(*rx,now+3);Check(lost.size()==2,"acceptance receipts created");
    Deliver(*rx,Take(*tx,now+110),now+111);
    unsigned injured{},sprayed{};
    auto render=[&](const w::Header& event,const w::Outcome& value,Id localEpoch,std::uint32_t& gen){
        Check(event.target==A&&localEpoch==other.generation,"exact original NPC occurrence in the receiver epoch");
        gen=74;if(value==head){++injured;return w::Decision::Presented;}
        Check(value==blood,"matching captured spray");++sprayed;return w::Decision::Presented;
    };
    rx->Drain(now+111,render);rx->Drain(now+112,render);
    Check(injured==1&&sprayed==1,"lost receipts and repeated native tick issue each effect once");
    Deliver(*tx,Take(*rx,now+112),now+113);Check(Take(*tx,now+260).empty(),"resend stops on acknowledgements");
    Check(rx->Json().find("\"localGeneration\":74")!=std::string::npos,"same body generation appears in receiver journal");
}
inline void Reorder(){
    constexpr Id now=1000;
    auto tx=std::make_unique<w::Channel>(),rx=std::make_unique<w::Channel>();
    const auto local=Room(true,now),peer=Room(false,now);tx->Set(local,now);rx->Set(peer,now);Pair(*tx,*rx,now);
    const auto scope=w::Scope(local.link);
    for(const auto& target:{A,A,B})Check(tx->Queue(scope,target,Injury(),now)!=0,"queue same and independent enemies");
    const auto pages=Take(*tx,now);Check(pages.size()==3,"three distinct visual invocations");
    Deliver(*rx,{pages[1],pages[2]},now+1);
    std::vector<Id> shown;
    auto show=[&](const w::Header& e,const auto&,Id,std::uint32_t&){shown.push_back(e.serial);return w::Decision::Presented;};
    rx->Drain(now+1,show);Check(shown==std::vector<Id>{3},"waiting for predecessor keeps unrelated victim responsive");
    Deliver(*rx,{pages[0]},now+9);rx->Drain(now+10,show);
    Check(shown==std::vector<Id>{3,1,2},"same victim and kind play capture order under UDP reordering");
    for(unsigned i=0;i<2;++i)Check(tx->Queue(scope,A,Injury(),now+20)!=0,"independent later contact");
    const auto next=Take(*tx,now+20);Check(next.size()==2,"late pair emitted");
    Deliver(*rx,{next[1]},now+21);rx->Drain(now+22,show);rx->Drain(now+425,show);
    Check(shown.back()==5,"missing predecessor cannot permanently block a wound");
    Deliver(*rx,{next[0]},now+426);rx->Drain(now+427,show);
    Check(shown==std::vector<Id>{3,1,2,5},"extremely late predecessor cannot rewind a newer wound on a corpse");
}
inline void PendingAndRetirement(){
    constexpr Id now=3000;
    auto tx=std::make_unique<w::Channel>(),rx=std::make_unique<w::Channel>();
    const auto local=Room(false,now),peer=Room(true,now);tx->Set(local,now);rx->Set(peer,now);Pair(*tx,*rx,now);
    const auto scope=w::Scope(local.link);Check(tx->Queue(scope,A,Injury(),now)!=0,"queue before death");
    Deliver(*rx,Take(*tx,now),now+1);
    bool loaded{};unsigned played{};
    auto perform=[&](const auto&,const auto&,Id,std::uint32_t&){
        if(!loaded)return w::Decision::Pending;++played;return w::Decision::Presented;
    };
    rx->Drain(now+2,perform);loaded=true;rx->Drain(now+11,perform);Check(!played,"unavailable costume has no native submission");
    rx->Drain(now+24,perform);rx->Drain(now+46,perform);Check(played==1,"one late presentation when resources become available");
    Check(tx->Queue(scope,B,Spray(),now+50)!=0,"second corpse effect");Deliver(*rx,Take(*tx,now+50),now+51);
    auto restarted=peer;++restarted.bodies[1];rx->Set(restarted,now+52);rx->Drain(now+53,perform);
    Check(played==1,"new incarnation cannot inherit an outstanding effect");
    w::Pins pins;
    const nr_enemy::Key k{1,2,9,A.spawner,A.hostId,A.occurrence};
    const std::array<w::Body,1> earlier{{{k,0x1000,7}}};pins.Observe(earlier,1,44);
    pins.Observe(earlier,0,44);
    Check(pins.Lookup(k,44).generation==7&&!pins.Lookup(k,45),"dying enemy retains original generation exclusively in its own encounter");
    auto recycled=earlier;recycled[0].generation=8;pins.Observe(recycled,1,44);
    Check(pins.Lookup(k,44).refused&&!pins.Lookup(k,44),"reused native actor cannot inherit a past wound");
    nr_enemy::View row{};row.key=k;row.sampled=now;row.following=row.paired=row.killed=true;row.peerId=A.guestId;
    Check(w::CheckRow(row,peer.link,A)==w::Decision::Presented,"authenticated death can arrive first");
    row.peerId=B.guestId;Check(w::CheckRow(row,peer.link,A)==w::Decision::Refused,"wrong paired enemy refused");
}
inline void OlderPeer(){
    constexpr Id now=4000;auto a=std::make_unique<w::Channel>(),b=std::make_unique<w::Channel>();
    auto host=Room(true,now),guest=Room(false,now);a->Set(host,now);b->Set(guest,now);
    a->SetLocalFeatures(3);
    const auto first=Take(*a,now);Check(first.size()==1&&!a->Epoch()&&!a->Supports(w::Feature::Injury,now),"r261 with no signed hello keeps stock fallback");
    Check(!a->Queue(w::Scope(host.link),A,Injury(),now),"no new visuals sent to a legacy peer");
    auto altered=first[0];altered[6]^=1;Check(!b->Receive(altered,now,Verify),"capability must authenticate");
    Pair(*a,*b,now+250,3,1);
    Check(a->Supports(w::Feature::Injury,now+250)&&!a->Supports(w::Feature::Blood,now+250)&&
        !b->Supports(w::Feature::Blood,now+250),"only mutually installed output may suppress the observer fallback");
    const Id original=b->Epoch();Check(original!=0,"accepted actor sources are remembered only for an active peer");
    host.link.at=now+5000;a->Set(host,now+5000);
    Check(!a->Supports(w::Feature::Injury,now+5000),"expired peer capability restores stock");
    ++guest.bodies[0];b->Set(guest,now+5000);Check(!b->Epoch()&&!b->Supports(w::Feature::Injury,now+5000),"new body cannot inherit negotiation or effect lineage");
    ++host.bodies[0];host.link.at=guest.link.at=now+5010;a->Set(host,now+5010);b->Set(guest,now+5010);Pair(*a,*b,now+5010);
    Check(b->Epoch()&&b->Epoch()!=original,"same run and enemy after player respawn receives a fresh visual lineage token");
}
inline void Gap(){
    constexpr Id initial=2000,gap=initial+5000;
    auto tx=std::make_unique<w::Channel>(),rx=std::make_unique<w::Channel>();
    auto sender=Room(true,initial),receiver=Room(false,initial);
    tx->Set(sender,initial);rx->Set(receiver,initial);Pair(*tx,*rx,initial);
    sender.link.at=receiver.link.at=gap;
    tx->Set(sender,gap);rx->Set(receiver,gap);
    const auto scope=w::Scope(sender.link);
    Check(!tx->Supports(w::Feature::Blood,gap)&&!tx->Queue(scope,A,Spray(),gap,74),"an unmeasured output cannot bridge a stale negotiation");
    const auto spray=tx->QueueEffect(scope,A,Spray(),gap,74,gap,true);
    const auto injury=tx->QueueEffect(scope,A,Injury(),gap,74,gap,true);
    Check(spray.serial&&injury.serial,"both witnessed stock outputs retained once");
    const auto waiting=Take(*tx,gap);
    for(const auto& packet:waiting){
        w::Header h{};w::Outcome fields{};
        Check(w::Decode(w::Bytes(packet).first(packet.size()-w::MacSize),h,fields)&&h.kind!=w::Kind::Offer,
              "no dormant offer goes on the wire before capability returns");
    }
    Deliver(*rx,waiting,gap);Deliver(*tx,Take(*rx,gap),gap);
    const auto sent=Take(*tx,gap+1);
    Deliver(*rx,sent,gap+1);Deliver(*rx,sent,gap+1);
    unsigned presented{};
    rx->Drain(gap+1,[&](const auto& h,const auto& fields,Id,std::uint32_t& generation){
        Check(h.target==A&&((h.serial==spray.serial&&w::Fingerprint(fields)==w::Fingerprint(Spray()))||
              (h.serial==injury.serial&&w::Fingerprint(fields)==w::Fingerprint(Injury()))),"stock output, serial and occurrence survive the gap");
        generation=81;++presented;return w::Decision::Presented;
    });
    Check(presented==2,"duplicate deliveries produce one presentation per original stock output");
    sender.link.at=gap+5001;tx->Set(sender,gap+5001);
    Check(tx->QueueEffect(scope,B,Spray(),gap+5001,86,gap+5001,true).serial,"second witnessed effect retained");
    ++sender.bodies[0];tx->Set(sender,gap+5002);
    Check(tx->Json().find(R"("expiredDuringGap":1)")!=std::string::npos,"seat change expires dormant output");
}
inline void Run(){
    RunDirection(true);RunDirection(false);Reorder();PendingAndRetirement();OlderPeer();
    Gap();std::puts("PASS r320 observed stock blood and injury survive a capability gap once on the same pair");
    std::puts("PASS r262 bilateral signed enemy wound delivery, ordered once-only visuals and generation-checked corpses");
}
}
