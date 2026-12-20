// Runs on the encounter VM after the native stage queue. The other player is
// already animated by the player stream. Never acquire either body's controls.
inline entry::Safety GrabSafety(const clips::Script& game,const nr_enemy::Link& link,Id now,
                                const pd::GrabPlayback& g,bool starting){
    using S=entry::Safety;
    const auto& p=g.actors;const auto& e=g.pending;const auto& m=e.move;
    const auto v=pd::PlayerIdentityBinding(p,1,link,e.scope,now);
    if(!v.key||v.key.spawner!=m.spawner||v.key.occurrence!=m.ordinal||
       v.key.id!=(link.host?m.hostId:m.guestId)||v.peerId!=(link.host?m.guestId:m.hostId)||
       !pd::SignedPerformerTarget(p.defenderBody,e.scope))return S::Replaced;
    if(!v.alive||!v.peerAlive||v.killed||v.peerKilled||v.guestDeathReported)return S::Dead;
    Id storage{};float hp{};
    if(!guest_combat::ReadHealth(mem::game,p.attacker,p.attackerBody,0,storage,hp)||!(hp>0)||
       !guest_combat::ReadHealth(mem::game,p.defender,p.defenderBody,0,storage,hp)||!(hp>0))return S::Dead;
    if(!melee::playerDodges.CurrentPlayerStage(e.scope,m.serial)||!melee::playerDodges.SupportsChainPlacement(e.scope)||
       (rescuePresenting&&rescuePresenting(e.scope,SignedTarget(m)))||Enemy(p.defenderBody)||Copy(p.attackerBody)||
       (e.shown.action&&localConflict.load()==e.shown.action))return S::Conflict;
    const auto w=engaged::state.Find(e.scope,link.host,p.defender.id,now);
    if((w.target&&(w.ownerHost==link.host||w.hold||w.terminal))||
       engaged::WasRefused(e.scope,m.serial,{m.spawner,m.ordinal,m.guestId,m.hostId}))return S::Conflict;
    const auto local=mem::Player(0);const auto physical=guest_combat::Identify(local);
    const auto enemy=pd::StageController(p.defender,p.defenderBody);
    const auto player=pd::StageController(p.attacker,p.attackerBody);
    const auto own=pd::StageController(physical,local);
    if(!enemy||!player||!own||!physical.id)return S::Unknown;
    if(enemy->instance)return pd::PairRoles(*enemy,p)?S::Attached:S::Busy;
    const auto participants=[&](Id body){return tw_player_paired::detail::Observe(mem::game,body,true);};
    const auto pair=participants(p.attackerBody),self=participants(local);
    if(pair.state==tw_player_paired::State::Unverified||self.state==tw_player_paired::State::Unverified||
       pair.action.live!=player->instance||self.action.live!=own->instance)return S::Unknown;
    for(const auto& row:pair.rows)if(row.process.live&&row.process.live!=p.attackerBody)
        return row.process.live==p.defenderBody?S::Attached:S::Conflict;
    for(const auto& row:self.rows)if(row.process.live==p.defenderBody||row.process.live==p.attackerBody)return S::Fighting;
    if(own->instance){
        std::array<mem::Handle,4> slots{};
        if(!mem::Read(own->instance+0x1108,slots))return S::Unknown;
        for(auto h:slots)if(vr::SameHandle(h,p.defender.handle)||vr::SameHandle(h,p.attacker.handle))return S::Fighting;
        if(own==player||(own->lineage.Valid()&&own->lineage==player->lineage))return S::Fighting;
    }
    if(player->instance&&(*player!=g.returned||pd::NativeStageRoles(*player,p,physical.handle)!=pd::Occupancy::Ready))
        return S::Conflict;
    const auto q=pd::ReadFight(game.context,p);
    if(pd::ReentryFight(q)!=pd::Occupancy::Ready||q.enemy.move)return S::Fighting;
    if(starting){
        bool read{};
        if(game.CurrentPhase(p.defender.id,e.selected.clips[1],&read))return S::ActiveClip;
        if(!read)return S::Unknown;
    }
    if(own!=pd::StageController(physical,local)||player!=pd::StageController(p.attacker,p.attackerBody)||
       enemy!=pd::StageController(p.defender,p.defenderBody)||mem::Player(0)!=local||
       pair!=participants(p.attackerBody)||self!=participants(local)||
       !p.defender.Matches(p.defenderBody)||!p.attacker.Matches(mem::Player(1))||
       e.scope!=enemies::scopeVersion.load())return S::Unknown;
    return S::Free;
}
inline void EndGrabLayer(const clips::Script& game,pd::GrabPlayback& g,const char* why){
    auto& e=g.pending;const auto& p=g.actors;
    grab_record::Event note{"yield",why};note.wire=e.move.serial;note.source=e.lastFrame;
    const auto now=GetTickCount64(),clip=e.shown.clips[1];
    if(e.End())g.cleanupUntil=now+grab_replay::AcquireMs;
    // A native controller may have attached. Stop only our original sampler.
    const auto bound=[&]{return e.scope==enemies::scopeVersion.load()&&p.defender.Matches(p.defenderBody)&&
        p.defenderBody!=mem::Player(0)&&p.defenderBody!=mem::Player(1);};
    if(g.cleanupUntil&&now<=g.cleanupUntil&&bound()){
        const auto result=grab_replay::StopRole(e.layer,now,[&](bool& complete){
            auto cursor=paired_down::native::Sample(p.defenderBody,clip,&complete);
            // A moving or unreadable clock must not delay END. Recheck the
            // unique binding twice using the script phase for this stop only.
            if(!complete)if(auto phase=game.CurrentPhase(p.defender.id,clip))
                return paired_down::native::Sample(p.defenderBody,clip,&complete,phase);
            return cursor;
        },[&]{return bound()&&game.Fade(p.defender.id,clip,0.f);});
        note.value=static_cast<unsigned>(result);
        if(result!=grab_replay::Cleanup::Retry)g.cleanupUntil=0;
    }else g.cleanupUntil=0;
    grab_record::journal.Note(g.watch,note);
}
inline void ServiceGrabLayer(const clips::Script& game,const nr_enemy::Link& link,Id scope,Id now){
    auto& g=pd::grabPlayback;auto& e=g.pending;
    if(e.closed)return EndGrabLayer(game,g,"retry owned layer");
    const auto retire=[&](const char* why){EndGrabLayer(game,g,why);};
    if(e.scope!=scope||!melee::SameRoute(link,scope,now)||!melee::playerDodges.CurrentPlayerStage(scope,e.move.serial))
        return retire("stage ended or changed");
    if(g.nativeConfirmed)return retire("native decision");
    if(!e.playing&&(now<e.began||now-e.began>500))return retire("entry expired");
    const auto transit=static_cast<Id>(tw_state::frames.oneWayMs.load());
    const auto sample=current; // script calls can reenter the VM
    const auto* row=sample?&*sample:nullptr;
    if(row)e.Bind(*row,link.host,now,transit);
    using S=entry::Safety;
    const auto safe=GrabSafety(game,link,now,g,!e.playing);
    if(safe!=S::Free){
        if(safe==S::Unknown&&!e.playing)return;
        return retire(entry::Reason(safe));
    }
    if(!e.firstMiss){
        // The older host-to-guest human path can accept the constructor alone.
        // Its native result is left intact. Observe the vacant victim here.
        pd::GrabReadback(e.move,scope,false,"victim controller empty",now);
        return;
    }
    if(!e.playing&&!e.Ready(now))return;
    if(!row||!e.Match(*row,link.host,now,transit)){
        if(e.playing){
            if(now>e.until)return retire("measurement expired");
        }else if(!e.requested||now-e.requested>=50){
            melee::playerDodges.RequestGrabFrame(scope,e.move.serial);e.requested=now;
        }
        return;
    }
    if(e.playing){
        if(!e.PhaseAt(*row,link.host,now,transit))return retire("measurement expired");
        e.Renew(*row,transit);return;
    }
    const auto& s=row->frame.move;
    const auto seconds=game.Seconds(g.actors.defender.id,s.clips[1]);
    if(!Duration(seconds)||std::abs(seconds-s.seconds[1])>.0334f)return;
    const auto check=[&]{
        const auto at=GetTickCount64();
        if(!e.Ready(at)||!e.Match(*row,link.host,at,transit))return S::Conflict;
        return GrabSafety(game,link,at,g,true);
    };
    const auto live=[&]{return !g.nativeConfirmed&&localConflict.load()!=s.action&&
        FromOwner(!link.host).CurrentGrab(scope,row->frame.sequence)&&melee::playerDodges.CurrentPlayerStage(scope,s.ticket.playerWire);};
    const auto played=e.Start(*row,link.host,GetTickCount64(),transit,check,
        [&](Id clip,const Pose& ref,float phase,auto last){
            const auto& p=g.actors;
            return grab_replay::StartRole(e.layer,[&](bool& complete){
                return paired_down::native::Sample(p.defenderBody,clip,&complete);
            },[&](bool& submitted){
                return game.PlayLayer(p.defender.id,clip,&ref,phase,.05f,last,[&]{
                    const auto at=GetTickCount64();
                    submitted=e.Ready(at)&&e.Match(*row,link.host,at,transit)&&live();
                    return submitted;
                });
            },[&]{return p.defender.Matches(p.defenderBody)&&game.Fade(p.defender.id,clip,0.f);})&&!e.layer.borrowed;
        });
    if(played&&!live())retire("changed during dispatch");
    if(e.attempted){
        grab_record::Event note{"victim layer",played?"started":"refused"};
        note.role=1;note.phase=e.phase;note.source=row->frame.sequence;note.wire=e.move.serial;note.clip=played;
        grab_record::journal.Note(g.watch,note);
    }
}
