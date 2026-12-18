#include "rescue_dialog.hpp"
#include "script_clock.hpp"

namespace standalone::grapple_rescue {
inline void VoiceFrame(void* vm,Id now,bool held){
    if(held||!vm||!r15_context::OwnsIdleFrame()||native_join::practiceProfile||!speech::ready||!speech::enabled)return;
    const auto scope=enemies::scopeVersion.load();
    const auto offer=speech::cues<Message>.Read(scope,now,OfferLife);
    if(!offer.sequence||scope!=runtimeScope||!r97_melee::playerDodges.SupportsSpeech(scope))return;
    const auto link=enemies::CurrentLink();
    if(!r97_melee::SameRoute(link,scope,now))return;
    static DialogHistory history;
    static Id serviced{};
    const auto frame=ordinary_transition::Frame();
    if(frame&&frame==serviced&&history.scope==scope)return;
    serviced=frame;
    float clock=-1.f;
    script_clock::native.Read(vm,clock);
    if(!history.Bind(scope,offer,now,clock))return;
    const auto stage=history.Due(clock,now);
    const auto& g=offer.id.grab;
    const bool physical=link.host==g.victimHost;
    // Reuse the cast already resolved by rescue. Never ask the controller
    // for a role, force an action, publish a stage or change a press.
    if(history.used==30)return;
    const auto copy=link.host||physical?nullptr:offered.load();
    const auto& bound=copy?copy->grab:live.grab;
    const auto& c=copy?copy->cast:live.cast;
    if(!bound||bound.target!=g.target||bound.victimHost!=g.victimHost||
       ((link.host||!physical)&&bound!=g)||(copy&&copy->scope!=scope)||
       !c.Bound(physical)||!animation::OwnedEncounterPartner(mem::Seat(1),mem::Player(1),link.run)||
       !history.Players(c.Ids(),c.Gens()))return;
    speech::Key k{link.hostBoot,link.joinBoot,scope,link.run,link.encounter,g.token};
    k.host=link.host;k.victimHost=g.victimHost;k.stage=stage;k.episode=offer.hostHold->hold.episode;
    {
        speech::Guard guard;
        if(!guard.held)return;
        const unsigned stock=speech::stock.Take(scope,g.token,bound.token,history.ids[1],history.since,now,
            history.Elapsed(clock));
        history.used|=stock;
        if(stage&&(stock&(1u<<stage)))speech::Emit(k,"co-op dialogue",{{"speaker",history.ids[1]}},"stock request already observed");
    }
    if(!history.Consume(stage))return;
    const speech::Submission submission{k,history.Arguments(stage)};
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
