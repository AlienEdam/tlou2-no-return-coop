// Use the physical input fixture, both signed channels and the script's owner/helper order.
// Supply a placed grant and an idle cast. The native resolver requires a running VM.
template<class Tick> void PlacedRelease(Id scope,const g::Cast& cast,Tick tick){
    namespace b=standalone::bystander;
    namespace melee=standalone::r97_melee;
    namespace input=standalone::tw_player_inputs;
    const auto snapshot=input::detail::latest;
    const auto room=g::runtimeScope,serial=g::nextPress;
    const bool assist=standalone::playback_options::rescueApproachAssist.exchange(true);
    g::runtimeScope=scope;
    const auto now=GetTickCount64();
    nr_enemy::Link host{41,82,2,5,now,true,true,true},guest=host;guest.host=false;
    nr_enemy::Signer signer{ej::Digest{}};
    const auto sign=[&](g::Bytes bytes){return signer.Mac(bytes);};
    const auto verify=[&](g::Bytes bytes,g::Bytes tag){
        const auto mac=sign(bytes);return std::equal(mac.begin(),mac.end(),tag.begin(),tag.end());
    };
    const auto packet=[&](Packet bytes){
        const auto tag=sign(bytes);bytes.insert(bytes.end(),tag.begin(),tag.end());return bytes;
    };
    melee::Messages peer{melee::Stream::PlayerDodges};
    auto& local=melee::playerDodges;
    auto toGuest=[&](g::Bytes bytes){return peer.Receive(bytes,guest,scope,now,verify);};
    auto toHost=[&](g::Bytes bytes){return local.Receive(bytes,host,scope,now,verify);};
    local.Send<melee::PlayerCatalogue::IncludeEscapeRoots>(host,scope,now,sign,toGuest,true);
    peer.Send<melee::PlayerCatalogue::IncludeEscapeRoots>(guest,scope,now,sign,toHost,true);
    Check(local.RescueClock(scope)&&!peer.RescueClock(scope)&&!local.RescueClock(scope+1),"guest advertises its rescue clock only in this room");
    Check(local.SupportsHostRescue(scope)&&local.SupportsGuestHold(scope)&&local.SupportsRescueApproach(scope),
          "placed release fixture negotiated host, witness and approach");
    const g::Grab grab{{81,cast.actor[2].id,73,1},g::HoldGenerations(84378,84378),g::Variant::Open,false};
    const g::HostHold hold{1080,cast.actor[2].handle.generation};
    b::Frame end{};end.released=true;end.sequence=1210;
    auto& stage=end.move;stage.target=grab.target;stage.action=hold.episode;stage.stage=1203;
    stage.move=stage.enemyMove=5996787383996192422ull;
    stage.ticket.allocation=1200;stage.ticket.generation={84378,84378};
    b::Channel pairs;
    Check(pairs.Receive(packet(b::Encode(guest,end,false,0,true)),host,scope,now,verify,true),"signed guest release");
    const auto received=pairs.Pop(scope);Check(received&&received->frame.released,"receive paired end before decision");
    const auto release=[&]{g::GuestGrabEnd(scope,received->frame);};
    Id sequence=g::channel.Latest(scope,0).sequence;
    const auto offer=[&](bool positive){
        g::Message m{};m.id.grab=grab;m.sequence=++sequence;m.step=Step::Offer;
        m.decision=g::ClipDecision{positive?g::AllFamilies:0u};
        Check(g::channel.Receive(packet(g::Encode(guest,m,0)),host,scope,positive?now-78:now,verify,true,true),
              "independent guest offer or withdrawal");
    };
    const auto frame=[&]{
        g::OwnerFrame({},host,now,[](const g::Script&,const nr_enemy::Link&,const g::Message& request){
            return g::SamePlacedInput(request)&&g::grantCast.Bound(false)&&g::grantSprint==request.hostHold->sprint;
        });
        g::HelperFrame({},host,now);
    };
    const auto admit=[&](bool sprint,Id episode){
        g::ResetInput(scope);g::inputEnabled=true;
        for(unsigned lane=0;lane<4;++lane)g::channel.Clear(scope,lane);
        input::detail::latest={cast.body[0],g::mem::Seat(0),native_join::shared.frames.load(),GetTickCount64()};
        input::detail::latest.flags[3]=sprint;
        tick(false);
        g::Candidate c{scope,GetTickCount64(),grab,cast,g::Reach::Contact};
        c.assist=c.sprintRefit=true;c.hostHold=g::HostHold{episode,hold.generation};
        c.samplePress=[](const g::Cast&,g::Pose&){return true;};
        c.displayedPair=[](const g::Cast&,g::Pose&,g::Pose& enemy){enemy.position[2]=1;return true;};
        g::offered.store(std::make_shared<const g::Candidate>(c));
        insertOnPoll=!sprint;tick(true);
        const auto r=g::channel.Published(scope,1);
        Check(r.hostHold&&r.hostHold->assist==g::Assist::Admitted&&r.hostHold->sprint==sprint,"signed input admitted");
        auto placed=*r.hostHold;placed.assist=g::Assist::Placed;
        g::grant={r.id,placed.hold,now+1500,now+1400,0,1204};g::grantSprint=sprint;g::grantCast=cast;
        g::live.grab=grab;g::channel.Publish(scope,now,r.id,Step::Request,{},false,g::Family::Knife,r.decision,{},placed);
        g::channel.Publish(scope,now,r.id,Step::Approach,{},false,g::Family::Knife,{},{},{},true);
        return r.id;
    };
    b::Unpublish();g::hostHelperOwner={};g::live={};g::started={};g::stockWait={};g::lifetime={};
    const auto ended=static_cast<unsigned>(g::Refusal::Ended);
    for(bool sprint:{false,true})for(unsigned order=0;order<3;++order)for(bool held:{false,true}){
        const auto before=insertions,refusals=static_cast<unsigned>(g::hostRefusals[ended].load());
        offer(true);
        const auto id=admit(sprint,hold.episode);
        if(!held)tick(false);
        if(order!=1)release();
        if(order!=0)offer(false);
        frame();
        const auto reply=g::channel.Published(scope,2);
        Check(reply.id==id&&reply.step==Step::Ordinary&&reply.decision&&reply.decision->refusal==g::Refusal::Ended&&
              !g::grant.id.press&&!g::started.grab&&g::choice.state==Step::Released&&!g::choice.deferred&&
              !g::offered.load()&&!g::channel.Published(scope,1).sequence,"immediate ended reply consumed without start");
        insertOnPoll=true;
        if(held){tick(true);tick(false);}
        Check(insertions==before,"held old press cannot escape");
        tick(true);Check(stockSawCombo,"new physical combo reaches stock");tick(false);
        Check(insertions==before+1,"one new no-offer melee before the next packet");
        if(order==0)offer(false);
        release();release();
        g::channel.Publish(scope,now,id,Step::Cancel,{},false,g::Family::Knife,g::ClipDecision{0,g::Refusal::Expired},{},{},true);
        frame();frame();
        Check(g::channel.Published(scope,2).sequence==reply.sequence&&g::hostRefusals[ended]==refusals+1&&
              !g::started.grab&&insertions==before+1,"duplicate end and late cancel cannot repeat the outcome");
        offer(true);
        const auto next=admit(sprint,hold.episode+1);
        release();frame();
        Check(g::grant.id==next&&g::grant.waitingSequence&&g::choice.deferred,"same enemy regrab survives old end");
        tick(false);insertOnPoll=true;tick(true);tick(false);
        Check(insertions==before+1&&g::choice.current==next&&g::choice.deferred,"a real gap absorbs the joined tap");
        auto fresh=end;fresh.move.action=hold.episode+1;
        for(unsigned change=0;change<8;++change){
            auto other=fresh;
            switch(change){
                case 0:++other.move.target.host;break;
                case 1:++other.move.target.guest;break;
                case 2:++other.move.target.occurrence;break;
                case 3:++other.move.ticket.generation[0];break;
                case 4:++other.move.ticket.generation[1];break;
                case 5:other.sequence=g::grant.witnessWire;break;
                case 6:other.released=false;break;
                default:other.move.victim=1;break;
            }
            g::GuestGrabEnd(scope,other);
        }
        g::GuestGrabEnd(scope+1,fresh);
        ++g::grantCast.actor[2].handle.generation;g::GuestGrabEnd(scope,fresh);g::grantCast=cast;
        Check(!g::grant.guestEnded,"other scope, actors, life, wire and ticket generations ignored");
        g::GuestGrabEnd(scope,fresh);release();frame();
        Check(g::hostRefusals[ended]==refusals+2&&g::choice.state==Step::Released&&!g::started.grab&&
              insertions==before+1,"matching end closes the gap even with another old release");
    }
    for(unsigned lane=0;lane<4;++lane)g::channel.Clear(scope,lane);
    g::hostHelperOwner={};g::stockWait={};g::grantCast={};g::grantSprint=false;
    g::runtimeScope=room;g::nextPress=serial;input::detail::latest=snapshot;
    standalone::playback_options::rescueApproachAssist=assist;
    std::puts("PASS r632 signed end and withdrawal in all three orders, 12 sprint/standing and held cases, one refusal and one new melee");
    std::puts("PASS r632 duplicate end, delayed cancel, same-enemy regrab, exact life and genuine gap joined tap");
}
