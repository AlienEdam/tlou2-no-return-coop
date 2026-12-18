#include "rescue_dialog.hpp"
#include "script_clock.hpp"

namespace standalone::grapple_rescue {
inline void VoiceFrame(void* vm,Id now,bool held){
    if(held||!vm||!r15_context::OwnsIdleFrame()||native_join::practiceProfile||!speech::ready||!speech::enabled)return;
    const auto scope=enemies::scopeVersion.load();
    if(!scope||scope!=runtimeScope)return;
    const auto link=enemies::CurrentLink();
    if(!r97_melee::SameRoute(link,scope,now))return;
    static PhysicalDialog local;
    static PartnerDialog partner;
    static Id serviced{};
    const auto frame=ordinary_transition::Frame();
    if(frame&&frame==serviced&&local.lines.scope==scope)return;
    serviced=frame;
    const bool physical=live.grab&&live.localVictim&&live.grab.victimHost==link.host&&!live.guestWitness;
    const bool struggling=physical&&StillGrabbed(live);
    if(!struggling)local.End();
    std::array<Id,2> stops{};
    Message offer{};
    auto& stream=speech::cues<Message>;
    if(!stream.Read(scope,stops,physical?nullptr:&offer,now,OfferLife))return;
    float clock=-1.f;
    if(struggling||offer.sequence)script_clock::native.Read(vm,clock);
    // OwnerFrame may have accepted this save before its first signed send.
    const auto accepted=[&](bool seat,const Grab& grab){
        if(!link.host)return false;
        const auto& decision=seat?owner:hostHelperOwner;
        return (started.grab&&started.grab.victimHost==seat)||
            (decision.result==Step::Started&&decision.last.grab.victimHost==seat)||
            (decision.result==Step::Released&&decision.last.grab==grab);
    };
    const bool speaking=local.Observe(scope,struggling?live.action.name:0,live.action.generation,
        live.episode,lifetime.grab.token,stops[link.host],accepted(link.host,live.grab),clock);
    if((!speaking&&!offer.sequence)||!r97_melee::playerDodges.SupportsSpeech(scope))return;
    const auto copy=link.host||physical?nullptr:offered.load();
    const auto& g=physical?live.grab:offer.id.grab;
    const auto& c=copy?copy->cast:live.cast;
    if(physical){
        if(!speaking)return;
    }else{
        if(!offer.sequence||g.victimHost==link.host)return;
        if(link.host){
            if(live.localVictim||live.grab!=g)return;
        }else if(!copy||copy->scope!=scope||copy->grab!=g||copy->hostHold!=offer.hostHold->hold)return;
        if(!partner.Bind(scope,offer,now,clock,accepted(g.victimHost,g),stops[g.victimHost]))return;
    }
    auto& history=physical?local.lines:partner.lines;
    const auto stage=history.Due(clock,now);
    if(!stage||!c.Bound(physical)||!animation::OwnedEncounterPartner(mem::Seat(1),mem::Player(1),link.run)||
       !history.Players(c.Ids(),c.Gens())||!history.Consume(stage))return;
    speech::Key k{link.hostBoot,link.joinBoot,scope,link.run,link.encounter,g.token};
    k.host=link.host;k.victimHost=g.victimHost;k.stage=stage;k.episode=physical?live.episode:offer.hostHold->hold.episode;
    const speech::Submission submission{k,history.Arguments(stage)};
    {
        speech::Guard guard;
        if(!guard.held||speech::context.scope!=scope)return;
        if(!speech::recentLines.Note(submission.args[1],submission.args[0],GetTickCount64(),true)){
            speech::Emit(k,"co-op dialogue",{{"speaker",history.ids[1]}},"recent rescue line");return;
        }
    }
    // A network stop may have arrived during binding or the trace check.
    std::array<Id,2> latest{};
    if(!stream.Read(scope,latest)||latest[g.victimHost]!=stops[g.victimHost])return;
    const auto prior=std::exchange(speech::submitted,&submission);
    alignas(16) Id out[2]{};
    const auto entry=mem::game+retail::speech::Pins[retail::speech::Script].rva;
    const bool returned=nr_enemy::GuardedNative(reinterpret_cast<bystander::clips::Native>(entry),out,
        submission.args.size(),submission.args.data(),vm);
    speech::submitted=prior;
    speech::Guard guard;
    if(guard.held)speech::Emit(k,"co-op dialogue",{{"speaker",submission.args[1]},{"listener",0},
        {"physical",physical},{"generation",history.generations[1]}},returned?"request returned":"request fault");
}
}
