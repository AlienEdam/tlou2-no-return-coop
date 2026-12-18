// Script-thread presentation only. Never issue dialogue from the network
// thread, or turn an intro, press, timeout or generic release into a save.
inline DialogHistory dialogue;
inline std::array<Cast,2> speechCast{};
inline LineResult PresentLine(const Script& api,const nr_enemy::Link& link,Id now,DialogHold& h,
                              const Attempt& id,unsigned stage,bool origin){
    const auto& c=speechCast[id.grab.victimHost];
    const bool victimLocal=id.grab.victimHost==link.host;
    if(!h.Eligible(id,stage)||!h.Retry(stage,now))return LineResult::Retired;
    const auto retire=[&]{h.used|=1u<<stage;return LineResult::Retired;};
    if(!h.Same(h.grab,c.Ids(),c.Gens()))return retire();
    if(!speech::dialogPinned)return LineResult::Retry;
    // The infected can already have despawned on a completed save.
    for(unsigned i=0;i<2;++i){
        const auto seat=victimLocal?1-i:i;
        const auto current=mem::Seat(seat);
        if(!current.slot)return LineResult::Retry;
        if(!SameActor(current,c.actor[i].handle))return retire();
        const auto body=mem::Player(seat);
        if(!body)return LineResult::Retry;
        if(body!=c.body[i])return retire();
        if(!c.actor[i].Matches(body))return LineResult::Retry;
    }
    if(!animation::OwnedEncounterPartner(mem::Seat(1),mem::Player(1),link.run))return LineResult::Retry;
    if(stage==5){
        const auto state=h.health.Check(coop_revive::channel.Inspect(now),victimLocal,0);
        if(state==LineResult::Retired)return retire();
        if(state==LineResult::Retry)return state;
    }
    if(!h.Consume(id,stage))return LineResult::Retired;
    if(origin)channel.Speak(runtimeScope,now,id,stage);
    speech::Key k{link.hostBoot,link.joinBoot,runtimeScope,link.run,link.encounter,id.grab.token,id.press};
    k.host=link.host;k.victimHost=id.grab.victimHost;k.stage=stage;
    const speech::Submission submission{k,h.Arguments(stage)};
    auto& gate=speech::gates[id.grab.victimHost];
    gate.Bind(++speech::gateSerial,runtimeScope,h.identity.token,h.ids[1],h.ids[0],now);
    if(stage==4)gate.Late();
    const bool stock=gate.Duplicate(submission.args[0],submission.args[1],submission.args[2],stage,now);
    bool returned=false;
    if(!stock){
        const auto prior=std::exchange(speech::submitted,&submission);
        alignas(16) Id out[2]{};
        const auto entry=api.base+retail::speech::Pins[retail::speech::Script].rva;
        returned=nr_enemy::GuardedNative(reinterpret_cast<bystander::clips::Native>(entry),out,
            submission.args.size(),submission.args.data(),api.context);
        speech::submitted=prior;
    }
    speech::Guard guard;
    if(guard.held)speech::Emit(k,"co-op dialogue",{{"speaker",submission.args[1]},{"listener",submission.args[2]},
        {"physical",stage==5?!victimLocal:victimLocal},{"origin",origin},{"generation",h.generations[stage==5?0:1]}},
        stock?"stock request already observed":returned?"request returned":"request fault");
    return LineResult::Consumed;
}
inline void VoiceFrame(const Script& api,const nr_enemy::Link& link,Id now){
    if(!live.grab&&!offered.load()&&!dialogue.count)return;
    if(!r97_melee::playerDodges.SupportsSpeech(runtimeScope)||!r97_melee::playerDodges.SupportsHostRescue(runtimeScope))return;
    const auto voices=channel.Heard(runtimeScope);
    const auto observe=[&](const Grab& g,const Cast& c,Id continuous){
        if(!g||!c.Bound(g.victimHost==link.host))return;
        auto* h=dialogue.Bind(g,c.Ids(),c.Gens(),continuous);
        if(!h)return;
        speechCast[g.victimHost]=c;
        if(!h->health.binding)h->health.Observe(coop_revive::channel.Inspect(now));
        auto& gate=speech::gates[g.victimHost];
        gate.Bind(++speech::gateSerial,runtimeScope,h->identity.token,h->ids[1],h->ids[0],now);
        const auto decision=link.host?channel.Published(runtimeScope,2):channel.Reply(runtimeScope);
        if(decision.id.grab==g&&(decision.step==Step::Started||decision.step==Step::Phase||decision.step==Step::Released))return;
        if(g.victimHost==link.host){
            float clock=-1;
            if((h->used&30)!=30)script_clock::native.Read(api.context,clock);
            if(const auto stage=h->Due(clock))PresentLine(api,link,now,*h,{h->identity,0},stage,true);
        }else for(unsigned stage=1;stage<=4;++stage){
            const auto& incoming=voices[VoiceSlot(g,stage)].message;
            if(incoming.id.grab==h->identity&&incoming.Fresh(now,500))
                PresentLine(api,link,now,*h,incoming.id,stage,false);
        }
    };
    if(live.grab){
        Id identity=live.speechHold;
        if(link.host&&!live.grab.victimHost){
            const auto witness=channel.Latest(runtimeScope,0);
            if(witness.speechHold&&witness.id.grab.target==live.grab.target&&
               witness.id.grab.variant==live.grab.variant&&witness.Fresh(now,OfferLife))identity=witness.speechHold;
        }
        observe(live.grab,live.cast,identity);
    }
    if(!link.host)if(const auto candidate=offered.load())observe(candidate->grab,candidate->cast,0);
    for(auto& h:dialogue.current){
        if(!h.grab||h.winner||h.Used(5))continue;
        const auto& incoming=voices[VoiceSlot(h.grab,5)].message;
        if(link.host||incoming.id.grab!=h.grab||!incoming.Fresh(now,500))continue;
        const auto result=channel.Reply(runtimeScope,incoming.id);
        if(result.hostDecision&&result.step==Step::Released&&result.sequence<incoming.sequence)
            PresentLine(api,link,now,h,incoming.id,5,false);
    }
}
