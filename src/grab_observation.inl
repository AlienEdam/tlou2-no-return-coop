// The entry END and the shield release are independent observations.
inline void ObserveGrabRecords(const clips::Script& game,Id scope,Id now){
    namespace gr=grab_record;
    struct Previous {
        Id record{},wire{},quietAt{};
        std::array<gr::Action,2> actions{};
        int ai{-1},clip{-1},shield{-1};
        bool held{};
    };
    static Previous previous[2]{};
    for(bool owner:{false,true}){
        const auto w=gr::journal.Current(owner);if(!w.record)continue;
        auto& old=previous[owner];
        if(old.record!=w.record)old={w.record};
        const auto player=guest_combat::Identify(w.bodies[0]),victim=guest_combat::Identify(w.bodies[1]);
        if(scope!=w.scope||w.bodies[0]!=mem::Player(owner?0:1)||
           player.id!=w.actors[0].id||player.handle.generation!=w.actors[0].generation||
           victim.id!=w.actors[1].id||victim.handle.generation!=w.actors[1].generation){
            gr::journal.Note(w,{"record closed","scope or actor changed",now},true);continue;
        }
        if(gr::armDraw&&now>=w.began&&now-w.began<=3000)gr::armDraw(w);
        gr::Event event{"controller sample",nullptr,now};
        const auto a=pd::StageController(player,w.bodies[0]),b=pd::StageController(victim,w.bodies[1]);
        if(a)event.actions[0]=gr::Read(a->instance);
        if(b)event.actions[1]=gr::Read(b->instance);
        event.ai=int(infected_melee_draw::OrdinaryRootController(w.bodies[1],victim.id,victim.handle.generation).reason);
        bool queried{};
        const auto phase=game.CurrentPhase(victim.id,w.clips[1],&queried);
        event.clip=queried?int(phase.has_value()):-1;
        event.phase=phase.value_or(-1.f);
        const auto h=shield_trace::Holder(w.bodies[0]);
        const int held=h.state==shield_trace::Unknown?-1:
            int(h.state==shield_trace::Yes&&h.id==victim.id&&h.victim.generation==victim.handle.generation);
        if(old.shield!=held){
            gr::Event link{"shield",held<0?"unknown":held?"linked":"unlinked",now};
            link.value=unsigned(h.outer)|(unsigned(h.inner)<<8);
            gr::journal.Note(w,link);
        }
        if(!a||!b)event.reason="controller unreadable";
        else if(old.actions[0].address&&!a->instance)event.reason="player controller cleared";
        else if(old.actions[1].address&&!b->instance)event.reason="victim controller cleared";
        else event.reason="controller, stage or clip changed";
        // Both seats already sampled the controllers and the two ordered
        // target lists. Never infer a move from a single address or a wire.
        const auto follows=[&](const gr::Action& v,Id address){
            return address&&v.address==address&&(v.read&7)==7&&v.actual==w.move&&v.generation==a->generation&&
                v.chain==w.selection&&v.targets[0]==w.actors[0]&&v.targets[1]==w.actors[1]&&
                !v.targets[2].generation&&!v.targets[3].generation;
        };
        if(a&&b&&*a==*b&&a->name==w.move&&a->lineage==w.selection&&
           follows(event.actions[0],a->instance)&&follows(event.actions[1],a->instance)&&
           follows(old.actions[0],old.actions[0].address)&&follows(old.actions[1],old.actions[0].address))
            wd::SharedAction::From(old.actions[0].address,*a,player,w.bodies[0],victim,w.bodies[1],
                                   w.clips[0],w.clips[1]).Publish();
        if(event.actions!=old.actions||old.wire!=w.wire||old.ai!=event.ai||old.clip!=event.clip){
            gr::journal.Note(w,event);
            old.actions=event.actions;old.wire=w.wire;old.ai=event.ai;old.clip=event.clip;
        }
        old.shield=held;old.held|=held==1;
        const bool quiet=a&&b&&a->name!=w.move&&b->name!=w.move&&!phase&&held!=1;
        if(!quiet)old.quietAt=0;
        else if(!old.quietAt)old.quietAt=now;
        if(old.held&&held==0)gr::journal.Note(w,{"record closed","observed shield release",now},true);
        else if(!old.held&&old.quietAt&&now-old.quietAt>2000)
            gr::journal.Note(w,{"record closed","controllers clear, no shield witnessed",now},true);
        else if(now>=w.began&&now-w.began>60000&&held<0)
            gr::journal.Note(w,{"record closed","shield release unknown",now},true);
    }
}
