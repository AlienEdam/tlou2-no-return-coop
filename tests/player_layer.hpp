#pragma once
#include "clicker_performer.hpp"

namespace r237_tests {
using namespace standalone;
using namespace standalone::bystander;
inline void Negotiation(bool bothUpdated){
    using namespace r97_melee;
    Messages host{Stream::PlayerDodges},guest{Stream::PlayerDodges};
    auto toGuest=[&](Bytes b){return guest.Receive(b,r232_tests::Link(false),8,102,r232_tests::Verify);};
    auto toHost=[&](Bytes b){return host.Receive(b,r232_tests::Link(true),8,104,r232_tests::Verify);};
    host.Send<PlayerCatalogue::IncludePlayerLayer>(r232_tests::Link(true),8,101,r232_tests::Sign,toGuest,true);
    if(bothUpdated)guest.Send<PlayerCatalogue::IncludePlayerLayer>(r232_tests::Link(false),8,103,r232_tests::Sign,toHost,true);
    else guest.Send<PlayerCatalogue::IncludeGrabRoots>(r232_tests::Link(false),8,103,r232_tests::Sign,toHost,true);
    Check(host.SupportsGrabRoots(8)&&guest.SupportsGrabRoots(8)&&host.SupportsPlayerLayer(8)==bothUpdated&&
          guest.SupportsPlayerLayer(8)==bothUpdated&&!guest.SupportsPlayerLayer(9),"old peers keep the original format and room changes revoke the new role clock");
}
inline void Run(){
    Negotiation(false);Negotiation(true);
    constexpr Id shove=12193618163607143349ull,grabber=693949208467659740ull;
    constexpr Id stab=14140677971889023829ull,stabbed=15237286554238442876ull;
    for(bool host:{false,true})for(const auto wire:{361u,726u,770u}){
        auto f=r232_tests::Example();
        const bool knife=wire==770;
        f.move.action=knife?739:wire==361?1:403;
        f.sequence=f.move.stage=wire;
        f.move.ticket.playerWire=knife?114:wire==361?62:109;
        f.move.clips=knife?std::array<Id,2>{stab,stabbed}:std::array<Id,2>{shove,grabber};
        f.move.victim=knife?1:0;
        if(knife)f.grabbedPlayer.reset();
        // Recorded victim phases for the two shoves. For the stab, r235
        // recorded the victim only. Exercise the new actor sample separately.
        f.playerLayer={knife?.08f:wire==361?.474070311f:.435645998f,knife?2.6f:1.8f};
        Channel sender(host),receiver(host);
        sender.Publish(8,100,f,true);
        std::vector<std::uint8_t> packet;
        sender.SendFrames(r232_tests::Link(host),8,101,r232_tests::Sign,[&](Bytes b){packet.assign(b.begin(),b.end());},true,true,true);
        const auto accept=[&](Channel& c,Bytes b,bool enabled){return c.Receive(b,r232_tests::Link(!host),8,102,r232_tests::Verify,true,true,enabled);};
        Check(packet.size()==GrabPayloadBytes+8+TagBytes&&packet[3]==(host?'6':'5'),"new role clock goes to the other observer");
        auto corrupt=packet;corrupt[GrabPayloadBytes]^=1;
        Channel opposite(!host);
        Check(!accept(receiver,packet,false)&&!accept(opposite,packet,true)&&!accept(receiver,corrupt,true),"negotiation, authority and signature cover the layer");
        Check(accept(receiver,packet,true),"signed measured layer accepted");
        auto invalid=f;invalid.playerLayer.phase=1.25f;
        auto invalidPacket=packet;
        const auto bits=std::bit_cast<uint32_t>(invalid.playerLayer.phase);
        std::memcpy(invalidPacket.data()+GrabPayloadBytes,&bits,4);
        const auto body=Bytes(invalidPacket).first(GrabPayloadBytes+8);
        const auto tag=r232_tests::Sign(body);
        std::copy(tag.begin(),tag.end(),invalidPacket.begin()+body.size());
        Check(!accept(receiver,invalidPacket,true),"even a signed out-of-range phase is rejected");
        const auto received=receiver.Pop(8);
        Check(received&&received->frame.playerLayer.phase==f.playerLayer.phase&&received->frame.playerLayer.seconds==f.playerLayer.seconds&&
              received->frame.grabbedPlayer==f.grabbedPlayer,"both directions preserve the physical player's sample and original grab positions");
        Check(accept(receiver,packet,true)&&!receiver.Pop(8),"a repeated packet never restarts the knife clock");
        const auto role=knife?clicker_pose::Role::Finisher:clicker_pose::Role::GrabbedPlayer;
        const clicker_pose::Demand demand{role,f.move.clips[0],0,f.playerLayer.phase,f.playerLayer.seconds,8,f.move.action,wire,true};
        Check(!r235_tests::Draw(demand,f.move.clips[1],f.move.clips[0],0.f,demand.phase),"the ordinary list supplies no contributing player clip");
        constexpr uint16_t frameCount=121;
        const uintptr_t resolved=reinterpret_cast<uintptr_t>(&f);
        auto words=clicker_pose::RoleProgram(27,{resolved,frameCount},demand.phase);
        Check(words[0]==MakeCmd(OP_HEADER,2)&&words[1]==1&&words[2]==MakeCmd(OP_CLIP,6)&&words[3]==27&&
              (Id(words[4])|(Id(words[5])<<32))==resolved&&words[6]==0&&words[8]==MakeCmd(OP_TERM,2)&&words[9]==0,
              "single-role list has the signed player clip and publishes slot zero");
        const auto resolve=[&](unsigned rig,Id id){return rig==27&&id==demand.clip?
            clicker_pose::ResolvedClip{resolved,frameCount}:clicker_pose::ResolvedClip{};};
        auto current=demand;bool missing=false;unsigned commits=0;
        const auto draw=[&](unsigned rig){return clicker_pose::DrawRole(demand,rig,resolve,
            [&](const auto& request){return clicker_pose::SameStage(request,current);},
            [&](const auto& emitted,clicker_pose::ClipFrame){words=emitted;++commits;return uintptr_t{19};},missing);};
        Check(draw(26)==0&&missing&&!commits,"missing role asset cannot write an empty pose");
        missing=false;++current.stage;
        Check(draw(27)==0&&!missing&&!commits,"a new stage during resolution cancels the old role before commit");
        current=demand;Check(draw(27)==19&&commits==1,"real role writer publishes without an ordinary animation bank");
        PoseEffectWeights weights;weights.ClipAt(2,demand.clip,false,false);
        TrackedAnim tracks[kMaxTrackedAnims]{};
        const auto count=weights.Collect(words.data(),8,0,tracks);
        Check(count==1&&tracks[0].anim==resolved&&tracks[0].blend==1.f&&tracks[0].phase==f.playerLayer.phase*(frameCount-1)&&
              clicker_pose::Contributes(demand,std::span<const TrackedAnim>{tracks,1},[](uintptr_t){return frameCount;}),
              "the physical player's role is the published body pose");
        auto other=demand;++other.stage;
        Check(!clicker_pose::SameStage(demand,other),"a stage change during asset resolution rejects the pending draw");
        if(knife){
            constexpr Id accepted=141342671,death=141343187,end=141344875;
            Check(clicker_pose::PhaseAt(f.playerLayer,accepted,death)>demand.phase&&clicker_pose::PhaseAt(f.playerLayer,accepted,end)>.91f&&
                  clicker_pose::PhaseAt(f.playerLayer,accepted,end+800)<0,"victim death does not rewind the knife and clip duration bounds its recovery");
            using Move=clicker_pose::CopyMove;
            Check(clicker_pose::FinisherActive(false,false,true,Move::Ordinary,true,true,true)&&
                  !clicker_pose::FinisherActive(true,false,true,Move::Ordinary,true,true,true)&&
                  !clicker_pose::FinisherActive(false,true,true,Move::Ordinary,true,true,true)&&
                  !clicker_pose::FinisherActive(false,false,true,Move::Other,true,true,true)&&
                  !clicker_pose::FinisherActive(false,false,true,Move::Ordinary,true,false,true)&&
                  !clicker_pose::FinisherActive(false,false,true,Move::Ordinary,false,true,true)&&
                  !clicker_pose::FinisherActive(false,false,true,Move::Ordinary,true,true,false),
                  "only the same living performer can finish across local close, and signed END immediately revokes it");
        }
    }
    std::array<TrackedAnim,2> recovery{{{99,17,.5f,1.f},{stab,24,.8f,0.f}}};
    const auto ready=[&]{return clicker_pose::UsableRecovery(std::span<const TrackedAnim>{recovery},[](Id clip){return clip==99;});};
    Check(!ready(),"face alone cannot publish an ordinary handoff");
    recovery[1].blend=1.f;Check(ready(),"a contributing ordinary body can take back the copy");
    recovery[1].anim=0;Check(!ready(),"an unresolved ordinary body cannot draw a bind pose at knife release");
    std::cout<<"PASS r237 both filmed clicker shoves, signed player role and post-death knife recovery on both observers\n";
}
}
