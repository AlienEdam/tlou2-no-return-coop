// Included by the physical queue fixture. Use the local Twelve Weeks snapshot,
// the real button and queue hooks, and signed packets on the guest channel.
template<class Tick> void SprintPress(Id scope,const g::Cast& cast,g::Grab grab,Id queue,Tick tick){
    namespace input=standalone::tw_player_inputs;
    const auto snapshot=input::detail::latest;
    const auto serial=g::nextPress,room=g::runtimeScope,retired=g::retiredPresentation;
    const auto previousExit=g::exitSample;
    g::runtimeScope=scope;
    const auto begin=[&](bool sprint){
        g::ResetInput(scope);g::channel.Clear(scope,1);g::nextPress=18;
        input::detail::latest={cast.body[0],g::mem::Seat(0),native_join::shared.frames.load(),GetTickCount64()};
        input::detail::latest.flags[3]=sprint;
        g::inputEnabled=true;insertOnPoll=true;tick(false);
    };
    const auto offer=[&](g::Grab target,bool assist=true,Id age=0){
        g::Candidate c{scope,GetTickCount64()-age,target,cast,g::Reach::Contact};
        c.hostHold=g::HostHold{target.token,55};c.assist=assist;c.decision=g::ClipDecision{1};
        c.samplePress=[](const g::Cast&,g::Pose& p){p.position[0]=.25f;return true;};
        c.displayedPair=[](const g::Cast&,g::Pose& p,g::Pose& e){
            p.position[0]=.25f;e.position[2]=1.f;return true;
        };
        g::offered.store(std::make_shared<const g::Candidate>(c));
    };
    nr_enemy::Link host{41,82,2,5,1000,true,true,true},guest=host;guest.host=false;
    nr_enemy::Signer signer{ej::Digest{}};
    const auto sign=[&](g::Bytes b){return signer.Mac(b);};
    const auto wire=[&](g::Message m,bool localHost){
        auto bytes=g::Encode(localHost?host:guest,m,0);
        const auto tag=sign(bytes);bytes.insert(bytes.end(),tag.begin(),tag.end());return bytes;
    };
    const auto verify=[&](g::Bytes b,g::Bytes tag){
        const auto mac=sign(b);return std::equal(mac.begin(),mac.end(),tag.begin(),tag.end());
    };
    for(bool localHost:{false,true})for(bool assist:{false,true}){
        auto target=grab;target.victimHost=!localHost;
        Packet standing;
        for(bool sprint:{false,true}){
            begin(sprint);offer(target,assist);
            const auto before=insertions;
            // The sprint branch gets no ordinary enqueue callback.
            insertOnPoll=!sprint;tick(true);
            auto m=g::channel.Published(scope,1);
            Check(stockSawCombo==!sprint&&m.id==g::Attempt{target,19}&&m.step==Step::Request&&m.hostHold&&
                  m.hostHold->tick==g::mappedAt&&m.received==g::mappedAt&&m.sequence&&
                  g::choice.deferred&&g::choice.rescueOnly&&insertions==before,"one physical signed request");
            insertOnPoll=true;tick(true);
            Check(g::channel.Published(scope,1).sequence==m.sequence&&insertions==before,"held button cannot duplicate melee");
            // Two independent polls have different channel serials and clocks.
            m.sequence=1;m.hostHold->tick=1000;
            if(!sprint)standing=wire(m,localHost);
            else Check(standing==wire(m,localHost),"same signed request bytes at equal time and sequence");
        }
    }
    std::puts("PASS r604 sprint and standing signed rescue packets match on both seats with and without approach");
    direction={1,.5f,0,-1};strength={.3f,.4f,2,8};
    for(unsigned test=0;test<3;++test){
        begin(true);
        if(test)offer(grab,true,test==1?g::OfferLife+1:0);
        if(test==2){
            auto c=*g::offered.load();
            c.displayedPair=[](const g::Cast&,g::Pose&,g::Pose& e){e.position[2]=4;return true;};
            g::offered.store(std::make_shared<const g::Candidate>(c));
        }
        const auto before=insertions;tick(true);
        Check(stockSawCombo&&insertions==before+1&&delivered.queue==queue&&delivered.direction==direction&&delivered.strength==strength&&
              delivered.time==3.25f&&delivered.merge==2&&delivered.flag==1&&!g::choice.deferred&&
              !g::channel.Published(scope,1).sequence,"ordinary sprint command unchanged without an accepted pose");
    }
    begin(true);offer(grab);input::detail::latest.handle.generation++;
    insertOnPoll=false;tick(true);
    Check(!g::choice.deferred,"stale sprint identity cannot bypass the queue");
    insertOnPoll=true;tick(true);Check(g::choice.deferred,"ordinary queue still handles a standing press");
    std::puts("PASS r604 missing, expired and distant offers preserve sprint melee and stale sprint identity keeps the queue");
    const g::Attempt first{grab,19};
    auto other=grab;++other.token;
    const g::Attempt second{other,21};
    const auto receive=[&](g::Channel& ch,const g::Message& m,Id now){
        guest.at=now;
        Check(ch.Receive(wire(m,true),guest,scope,now,verify,true,true,nullptr,false,true,true),"authenticated host packet");
    };
    Id sequence=10000;
    for(bool sprint:{false,true})for(bool releaseFirst:{false,true})for(bool split:{false,true}){
        begin(sprint);offer(grab);tick(true);tick(false);
        const auto frame=[&](Id now){guest.at=now;g::HelperFrame({},guest,now);};
        g::Message start{first,Step::Started,{},++sequence};start.hostDecision=true;
        receive(g::channel,start,1000);frame(1000);
        Check(g::choice.state==Step::Started,"first rescue owns the queue");
        g::showing.id=first;g::showing.seen=1000;g::showing.cast=cast;
        const auto before=insertions;
        g::nextPress=20;offer(other);tick(true);tick(false);
        Check(g::choice.current==first&&!g::channel.Published(scope,1).sequence&&insertions==before,
              "a different grab cannot replace a started rescue");
        g::Message release{first,Step::Released,{},++sequence},grant{second,Step::Approach,{},++sequence};
        release.hostDecision=grant.hostDecision=true;
        receive(g::channel,releaseFirst?release:grant,1150);
        if(split)frame(1150);
        receive(g::channel,releaseFirst?grant:release,1170);frame(1170);
        Check(!g::showing.id.press&&g::choice.state==Step::Released&&g::choice.current==first&&
              !g::channel.Published(scope,1).sequence,"release 19 wins over an unsolicited grant 21");
        offer(other);tick(true);
        Check(g::channel.Published(scope,1).id==g::Attempt{other,22},"fresh tap after release can rescue");
    }
    for(bool sprint:{false,true})for(unsigned schedule=0;schedule<3;++schedule){
        begin(sprint);
        auto& offers=g::channel;
        const auto renew=[&](Id at,unsigned mask){
            g::Message m{{grab,0},Step::Offer,{},++sequence};
            m.decision=g::ClipDecision{mask};m.hostDecision=true;
            m.hostHold=g::RescuePress{{grab.token,55},0,{},g::Assist::Admitted};
            receive(offers,m,1000+at);
        };
        const auto frame=[&](Id at){
            const auto m=offers.Latest(scope,0);
            Check(m.Fresh(1000+at,g::OfferLife),"live offer on sampled frame");
            offer(m.id.grab,true,1000+at-m.received);
        };
        renew(0,1);frame(0);tick(true);tick(false);
        auto m=g::channel.Published(scope,1);
        Check(m.id==first&&m.hostHold,"first request before placement");
        auto placed=*m.hostHold;placed.assist=g::Assist::Placed;placed.tick=1010;placed.grabber.position[2]=1;
        g::channel.Publish(scope,1010,first,Step::Request,{},false,g::Family::Knife,m.decision,{},placed,true);
        const auto contact=g::channel.Published(scope,1);
        frame(165);
        if(schedule!=2)renew(170,1);
        if(schedule==1)frame(175);
        renew(190,1);frame(200);
        const auto before=insertions;tick(true);
        const auto after=g::channel.Published(scope,1);
        Check(after.id==first&&after.sequence==contact.sequence&&after.hostHold&&after.hostHold->assist==g::Assist::Placed&&
              g::choice.current==first&&insertions==before,"tap 20 joins pending contact 19 on every renewal schedule");
        Id at=205;
        for(unsigned mask:{0u,2u,1u}){
            begin(sprint);frame(at-5);renew(at,mask);tick(true);
            Check(g::channel.Published(scope,1).id==first,"standing cached offer semantics on a newer clip mask");
            renew(at+5,1);at+=10;
        }
    }
    g::nextPress=serial;g::runtimeScope=room;g::retiredPresentation=retired;g::exitSample=previousExit;
    input::detail::latest=snapshot;g::channel.Clear(scope,1);
    std::puts("PASS r604 standing and sprint match across B5 renewals, B6 release orders and S4 clip renewals");
}
