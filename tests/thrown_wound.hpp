#pragma once
#include "clicker_wound_playback.hpp"
#include "thrown_stun_owner.hpp"

namespace thrown_wound_tests {
using namespace standalone;
inline void GuestOwnership(){
    clicker_reaction::Playback::StunReceipt receipt;
    receipt.Observe(100,false);receipt.Observe(115,true);receipt.Observe(145,true);receipt.Observe(160,false);receipt.Observe(175,false);
    Check(receipt.firstActive==115&&receipt.lastActive==145&&receipt.firstClearAfterActive==160&&receipt.lastClear==175,
          "stock state readbacks distinguish an accepted deadline from a measured active interval");
    thrown_stun::GuestFrames frames;
    const thrown_stun::Life first{800,202,65,37},collision{800,302,129,42};
    frames.Observe(0,first,100);
    frames.Observe(1,collision,100);
    Check(frames.Holds(first,100)&&frames.Holds(collision,101),"both bound lives survive a hint collision and a worker crossing the script tick");
    Check(!frames.Holds({801,202,65,37},100)&&!frames.Holds({800,202,65,38},100)&&
          !frames.Holds({800,203,65,37},100)&&!frames.Holds({800,202,129,37},100),"other room, generation, body and entity stay free");
    frames.Observe(2,{800,403,71,39,211},100);
    Check(frames.Holds({800,404,71,39,211},101)&&!frames.Holds({800,404,71,39,212},101)&&
          !frames.Holds({800,404,71,40,211},101)&&!frames.Holds({800,404,71,39,211},102),
          "the verified handle carries the same stun through a move without extending it");
    frames.Observe(1,collision,101);
    Check(frames.Holds(first,100)&&frames.Holds(collision,100),"a next-frame refresh cannot hide either life from an in-flight worker");
    Check(!frames.Holds(first,99)&&!frames.Holds(first,102),"stale and future observations cannot hold a job");
    frames.Observe(0,{800,205,65,38},101);
    Check(!frames.Holds(first,101)&&frames.Holds({800,205,65,38},101)&&!frames.Holds({800,205,65,38},100),"a rebound roster slot releases its old actor immediately");
    std::cout<<"PASS r492 signed thrown stun owns ordinary root and pose on the bound guest life\n";
}
inline void Run(){
    GuestOwnership();
    namespace cr=clicker_reaction;
    const encounter_join::Digest secret{57};
    const hits::Scope throwRoom{901,902,1,1};
    namespace trace=thrown_impact_trace;
    trace::HandContact hand{throwRoom,{624091500672ULL,16452},{624091614720ULL,85445},
                            encounter_start::Sid("bottle"),944143140,5008278420455340480ULL};
    trace::physicalHand=hand;
    Check(!trace::HandFor(throwRoom,hand.projectile,hand.ownerId,hand.item,944143234).tick&&
          !trace::HandFor({901,902,1,2},hand.owner,hand.ownerId,hand.item,944143234).tick&&
          !trace::HandFor(throwRoom,hand.owner,hand.ownerId,encounter_start::Sid("brick"),944143234).tick&&
          !hand.Matches(throwRoom,hand.owner,hand.ownerId,hand.item,hand.tick+30001),"hand source, room, item and lifetime");
    const auto observed=trace::HandFor(throwRoom,hand.owner,hand.ownerId,hand.item,944143234);
    Check(observed.tick&&trace::ConsumeHand(observed,944143234)&&!trace::ConsumeHand(observed,944143235),
          "recorded physical-player impact consumes its scoped hand projectile once");
    unsigned cases{};
    for(const bool hostOrigin:{false,true})for(const auto family:{"infected-runner","infected-stalker","infected-clicker","infected-shambler","infected-bloater","human"}){
        const hits::Scope room{901,902,17,++cases};
        const hits::Target target{encounter_start::Sid(family),0,400+cases,600+cases};
        auto sender=std::make_unique<hits::Channel>(hostOrigin?hits::Origin::Host:hits::Origin::Guest);
        auto receiver=std::make_unique<hits::Channel>(hostOrigin?hits::Origin::Host:hits::Origin::Guest);
        sender->Pair(secret);receiver->Pair(secret);
        sender->Link(room,hostOrigin,100,true,true,false,false,true,false);
        Check(!sender->QueueThrownImpact(room,target,31,101),"older peer retains local-only impact");
        sender->Link(room,hostOrigin,100,true,true,false,false,true,true);
        receiver->Link(room,!hostOrigin,100,true,true,false,false,true,true);
        const auto serial=sender->QueueThrownImpact(room,target,31,101);
        Check(serial!=0,"zero-damage contact has its own serial");
        const cr::Key key{room,target,serial,hostOrigin};
        // The stock selector committed this descriptor inside the local throw callback.
        auto owner=std::make_unique<cr::Ledger>();
        const auto clip=encounter_start::Sid("fixture-stock-stagger");
        cr::Sample sample{14,15,16,clip,101,2,1,true};
        owner->Wound(key,hostOrigin,13,31,14,sample,UINT32_MAX,101,false,false,true);
        owner->Evaluate(room,110,900,[&](const cr::Row&,bool&,unsigned& stun,cr::NativeWindow& window){
            stun=2;window={0x200,800};return std::optional<float>{.1f};
        });
        // Use the paired channel's real directional signing key for the evaluated witness.
        const std::string_view label=hostOrigin?"Standalone-r41-host-enemy-hit":"Standalone-r23-guest-enemy-hit";
        const auto digest=encounter_join::Hmac(secret,{reinterpret_cast<const std::uint8_t*>(label.data()),label.size()});
        unsigned witnesses{},settlements{},requests{};
        cr::Packet wire{};
        owner->Pending(room,120,[&](const cr::Key& k,const cr::Witness& w){
            wire=cr::Encode(digest,k,w,true,120);++witnesses;return true;
        },hostOrigin);
        Check(witnesses==1&&wire[3]=='4',"generic thrown wound encodes the selected stock descriptor");
        auto corrupt=wire;corrupt[80]^=1;
        cr::Key decoded{};cr::Witness witness{};
        Check(!cr::Decode(digest,corrupt,decoded,witness,true)&&!cr::Decode(digest,wire,decoded,witness,false),
              "capability and signature protect the thrown witness");
        Check(receiver->Receive(wire,125),"receive evaluation before settlement");
        std::vector<std::uint8_t> contact;
        sender->Flush(120,[&](hits::Bytes bytes){contact.assign(bytes.begin(),bytes.end());});
        Check(hits::IsThrownImpact(contact)&&receiver->Receive(contact,125)&&receiver->Receive(contact,126),
              "both copies of the same signed contact reach the receiving stream");
        receiver->Drain(130,[&](const hits::Event& e,hits::Progress&){
            Check(e.target==target&&e.cause==hits::Cause::ThrownImpact&&e.impactGeneration==31&&
                  !e.amount&&e.health==hits::HealthChange{}&&!hits::HealthWrite(e.cause),"settle only the living NPC identity");
            cr::ledger.Wound(key,!hostOrigin,23,41,24,{},UINT32_MAX,130,false,false,true);
            ++settlements;return hits::Result::Applied;
        });
        cr::ledger.Present(room,140,[&](const cr::Row& row){
            const auto entity=hostOrigin?target.guestId:target.hostId;
            r238_tests::Game visual{entity,clip};
            auto lease=cr::PresentLayer(row,entity,140,5,visual,[]{return true;},
                []{return cr::ControlRead{cr::Control::Free};},
                [&]{return cr::ledger.CanStart(key,clip,41);},[]{return 900u;});
            Check(lease.state==cr::Presentation::Witness&&visual.starts==1&&
                  std::abs(visual.startPhase-.106f)<.00001f,"partner starts the exact owner clip aged through retry and transit");
            lease=row.playback;
            Check(row.SignedImpact()&&row.peer.symbol==clip&&row.local.generation==41,"owner and copy generations bind independently");
            auto mismatch=row;++mismatch.impactGeneration;
            Check(!cr::RemainingStun(mismatch,140,5).Valid()&&!cr::RemainingStun(row,940,5).Valid(),"wrong generation or expired lease cannot stun");
            cr::ApplyNativeStun(row,lease,140,5,[]{return cr::ControlRead{cr::Control::PhysicalPair};},
                [&](auto){Check(false,"occupied pair may not be interrupted");});
            cr::ApplyNativeStun(row,lease,140,5,[]{return cr::ControlRead{cr::Control::Free};},[&](cr::NativeWindow window){
                Check(window.flags==0x200&&window.milliseconds==770,"subtract retry, queue and transit time");
                Check(cr::ledger.ReserveNative(row)&&!cr::ledger.ReserveNative(row),"one native request per settled contact");
                lease.nativeRequested=true;++requests;
            });
            return lease;
        });
        Check(settlements==1&&requests==1,"one owner contact yields one partner stun and no health event");
        receiver->Flush(141,[&](hits::Bytes ack){Check(sender->Receive(ack,142),"signed contact acknowledgment");});
        Check(sender->acknowledged==1,"contact retires on the thrower's seat");
    }
    std::cout<<"PASS r447 owner-signed thrown wounds, both seats, NPC families, remaining native stun and zero damage\n";
}
}
