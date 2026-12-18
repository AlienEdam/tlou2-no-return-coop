// Script-thread presentation only. Never issue dialogue from the network
// thread, or turn an intro, press, timeout or generic release into a save.
inline DialogHistory dialogue;
inline std::array<Cast,2> speechCast{};
inline Id presentedSequence{};
inline void PresentLine(const Script& api,const nr_enemy::Link& link,Id now,DialogHold& h,
                        const Attempt& id,unsigned stage,bool origin){
    const auto& c=speechCast[id.grab.victimHost];
    const bool victimLocal=id.grab.victimHost==link.host;
    if(!speech::dialogPinned||!h.Same(id.grab,c.Ids(),c.Gens()))return;
    // The infected can already have despawned on a completed save.
    for(unsigned i=0;i<2;++i){
        const auto seat=victimLocal?1-i:i;
        if(!SameActor(mem::Seat(seat),c.actor[i].handle)||!c.actor[i].Matches(c.body[i]))return;
    }
    if(!animation::OwnedEncounterPartner(mem::Seat(1),mem::Player(1),link.run)||!h.Consume(id,stage))return;
    if(origin)channel.Speak(runtimeScope,now,id,stage);
    speech::Key k{link.hostBoot,link.joinBoot,runtimeScope,link.run,link.encounter,id.grab.token,id.press};
    k.host=link.host;k.victimHost=id.grab.victimHost;k.stage=stage;
    const speech::Submission submission{k,h.Arguments(stage)};
    const bool stock=speech::StockConsumed(k);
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
}
inline void VoiceFrame(const Script& api,const nr_enemy::Link& link,Id now){
    if(!live.grab&&!offered.load()&&!dialogue.count)return;
    if(!r97_melee::playerDodges.SupportsSpeech(runtimeScope)||!r97_melee::playerDodges.SupportsHostRescue(runtimeScope))return;
    const auto voice=channel.Heard(runtimeScope);
    const auto& incoming=voice.message;
    const bool fresh=incoming.sequence>presentedSequence&&incoming.Fresh(now,500);
    const auto observe=[&](const Grab& g,const Cast& c){
        if(!g||!c.Bound(g.victimHost==link.host))return;
        auto* h=dialogue.Bind(g,c.Ids(),c.Gens());
        if(!h)return;
        speechCast[g.victimHost]=c;
        const auto decision=link.host?channel.Published(runtimeScope,2):channel.Reply(runtimeScope);
        if(decision.id.grab==g&&(decision.step==Step::Started||decision.step==Step::Phase||decision.step==Step::Released))return;
        if(g.victimHost==link.host){
            float clock=-1;
            if(h->last<4)script_clock::native.Read(api.context,clock);
            if(const auto stage=h->Due(clock))PresentLine(api,link,now,*h,{g,0},stage,true);
        }else if(fresh&&voice.stage<5&&incoming.id.grab==g){
            PresentLine(api,link,now,*h,incoming.id,voice.stage,false);
            presentedSequence=incoming.sequence;
        }
    };
    if(live.grab)observe(live.grab,live.cast);
    if(!link.host)if(const auto candidate=offered.load())observe(candidate->grab,candidate->cast);
    if(fresh&&voice.stage==5&&!link.host){
        auto& h=dialogue.current[incoming.id.grab.victimHost];
        const auto result=channel.Reply(runtimeScope,incoming.id);
        if(result.hostDecision&&result.step==Step::Released&&result.sequence<incoming.sequence){
            PresentLine(api,link,now,h,incoming.id,5,false);
            presentedSequence=incoming.sequence;
        }
    }
}
