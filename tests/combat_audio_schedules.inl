// SPDX-License-Identifier: GPL-3.0-only
// Two identical efforts, actual wire admission and presentation. The oracle
// keeps only arrivals, unconsumed native starts and expected queue outcomes.
// The callback records the actual serial but never supplies the expectation.
int PairSchedules(const Event& e,Id now){
    auto sender=session.link;sender.host=!sender.host;
    std::array<std::array<std::uint8_t,wire::Bytes>,2> packets{};
    for(unsigned i=0;i<2;++i){
        const auto data=wire::Encode({e,sender,1973+i,0});
        std::copy(data.begin(),data.end(),packets[i].begin());
    }
    auto deliver=[&](unsigned i,Id at){return Receive(packets[i],at,[](Span,Span){return true;});};
    trackPair=true;
    // Place both arrivals in any two slots. Fill the other four slots with
    // every word over the nine inputs, then allow a final successful frame.
    for(unsigned first=0;first<6;++first)for(unsigned second=first+1;second<6;++second)
    for(unsigned reverse:{0u,1u})for(unsigned code=0;code<6561;++code){
        ClearBodyEvents();window={};requests={};plays={};
        std::array<Id,2> arrival{};
        std::array<unsigned,3> callsExpected{},inserted{};
        bool complete[2]{};
        Id starts[4]{};
        unsigned total{},next{},unstarted{},word=code;
        for(unsigned step=0;step<=6;++step){
            const Id at=now+47*step;
            presentationNow=at;
            if(step==first||step==second){
                const auto i=reverse^unsigned(step==second);
                arrival[i]=at;
                if(!deliver(i,at))return 40;
                continue;
            }
            action=step==6?Input::Accept:static_cast<Input>(word%9);word/=9;
            if(action==Input::Duplicate){
                for(unsigned i=0;i<2;++i)if(arrival[i]&&!deliver(i,at))return 41;
                continue;
            }
            if(action==Input::Start){
                if(unstarted)--unstarted;
                else starts[total++]=at;
                VoiceStarted(component.at,e.cue,at);
                continue;
            }
            depth=action==Input::Full?96:12;
            remote.Put(0xc,std::uint8_t(action==Input::Gone));
            for(unsigned i:{reverse,1u-reverse}){
                if(!arrival[i]||complete[i]||action==Input::Gone)continue;
                while(next<total&&starts[next]+160<arrival[i])++next;
                if(next<total){++next;complete[i]=true;continue;}
                if(action==Input::Full)continue;
                ++callsExpected[i];
                if(action==Input::Reject||(action==Input::RejectFirst&&!i))continue;
                if(action!=Input::StartedFalse)++unstarted;
                ++inserted[i];complete[i]=true;
            }
            Present(&target,at,&EnemyTest);
            remote.Put(0xc,std::uint8_t(0));
            if(requests!=callsExpected||plays!=inserted){
                std::cerr<<"pair "<<first<<" "<<second<<" "<<reverse<<" "<<code<<" step "<<step<<"\n";
                return 42;
            }
        }
        if(incoming[0].version||incoming[1].version||incoming[2].version)return 43;
    }
    trackPair=false;presentationNow=0;
    // Include a third send, a missing getter, the inclusive boundary and a
    // later swing. Both serials request exactly the same line on one speaker.
    for(unsigned gap:{1u,114u,159u,160u,161u,200u}){
        ClearBodyEvents();window={};voiceCalls=insertions=0;depth=12;
        VoiceStarted(component.at,e.cue,now);
        const auto received=now+gap;
        if(!In(e,received,received,1973)||!In(e,received+1,received+1,1974))return 44;
        actorTable.Put(0x648,Ptr(0));
        Present(&target,received+47,&EnemyTest);
        actorTable.Put(0x648,Ptr(&GetterTest));
        Present(&target,received+188,&EnemyTest);
        if(voiceCalls!=1u+unsigned(gap>160)||voiceCalls!=insertions)return 45;
    }
    return 0;
}

// When a third event reuses the first slot, its position in the inbox
// must not let it claim a start that belongs to the waiting second event.
int ReusedSlot(const Event& e,Id now){
    for(unsigned later:{70u,100u,170u})for(bool gone:{false,true}){
        ClearBodyEvents();window={};requests={};plays={};trackPair=true;
        depth=12;action=Input::RejectFirst;
        if(!In(e,now,now,1974)||!In(e,now,now,1973))return 52;
        presentationNow=now+47;
        Present(&target,presentationNow,&EnemyTest);
        if(requests[0]!=1||requests[1]!=1||plays[0]||plays[1]!=1)return 53;
        VoiceStarted(component.at,e.cue,now+63);
        VoiceStarted(component.at,e.cue,now+69);
        if(!In(e,now+later,now+later,1975))return 54;
        if(gone){
            actorTable.Put(0x648,Ptr(0));
            Present(&target,now+later+47,&EnemyTest);
            actorTable.Put(0x648,Ptr(&GetterTest));
        }
        action=Input::Accept;
        presentationNow=now+later+(gone?141:47);
        Present(&target,presentationNow,&EnemyTest);
        if(requests[0]!=1||plays[0]||requests[2]!=1||plays[2]!=1||incoming[0].version||incoming[1].version){
            std::cerr<<"slot reuse at "<<later<<" missing "<<gone<<" calls "<<requests[0]<<" "<<requests[1]<<" "<<requests[2]<<"\n";
            return 55;
        }
    }
    trackPair=false;presentationNow=0;
    return 0;
}


// Count distinct physical shots from the input labels at every prefix,
// independently of the receiver's pairing, with and without a shared ID.
int ShotSchedules(Id now){
    namespace fire=player_fire_twelve_weeks;
    expectedCue=0x0eb01351acc125e3ULL;
    process.Put(0x668,std::int64_t(99));
    fire::Scope baseScope;
    if(!Discharge(baseScope,expectedCue))return 46;
    auto& rx=shot::channel;
    unsigned cases{};
    for(bool host:{false,true})for(bool tagged:{false,true})for(bool trail:{false,true})
    for(unsigned mask=1;mask<16;++mask){
        std::array<unsigned,4> order{};unsigned n{};
        for(unsigned i=0;i<4;++i)if(mask&(1u<<i))order[n++]=i;
        do{
            ++cases;worldCalls=0;heardGuns={};
            auto ctx=baseScope.holder.context;
            ctx.link.at=now;ctx.link.hostBoot=1000+cases;ctx.link.host=host;ctx.peerIncarnation=1;
            rx.SetContext(ctx,now,tagged);rx.SetBodies({mine.who,remote.who},now);ctx=rx.Current(now);
            auto sender=ctx;sender.link.host=!host;std::swap(sender.localLook,sender.remoteLook);
            auto receive=[&](const shot::Event& event,Id serial,unsigned age){
                const auto data=shot::Encode({sender,serial,age,event});
                std::array<std::uint8_t,shot::WireSize> packet{};
                std::copy_n(data.begin(),shot::Payload,packet.begin());
                auto verify=[](shot::Span,shot::Span){return true;};
                return rx.Receive(packet,presentationNow,verify)&&!rx.Receive(packet,presentationNow,verify);
            };
            presentationNow=now+182;
            const unsigned stride=trail?3:2;
            if(trail){
                shot::Event ray;ray.kind=shot::Kind::Trail;ray.cue=0x2ed43226bbbb92caULL;
                ray.direction={0,0,-2};ray.distance=2;ray.particles=1;
                if(!receive(ray,2,150)||!receive(ray,5,100))return 47;
            }
            bool issued[2]{};
            for(unsigned j=0;j<n;++j){
                const auto i=order[j],index=i/2;
                const bool sound=i%2!=0;
                shot::Event event;event.kind=sound?shot::Kind::Sound:shot::Kind::Fire;
                event.cue=sound?expectedCue:baseScope.holder.weapon;
                event.objectId=tagged?101+index:0;event.nativeDischarge=sound;
                event.start={3,4,5};event.origin=sound?2:1;
                presentationNow=now+182+47*j;
                if(!receive(event,1+stride*index+(sound?stride-1:0),182+47*j-70*index-(sound?32u:0u)))return 48;
                issued[index]=true;
                rx.Present(presentationNow,[&](const shot::Event& ev,shot::BodyPair,shot::SoundAttempt& attempt){
                    if(ev.kind==shot::Kind::Sound)return PresentPlayerShot(ev,remote.at,attempt);
                    if(ev.kind==shot::Kind::Fire){
                        auto scope=baseScope;scope.holder.context=ctx;scope.event=ev;
                        scope.BindPacket(attempt,presentationNow);
                        PresentFireSound(scope);
                        if(!scope.sound)std::abort();
                    }
                    return shot::Presentation::Played;
                });
                if(worldCalls!=unsigned(issued[0])+unsigned(issued[1]))return 49;
            }
        }while(std::next_permutation(order.begin(),order.begin()+n));
    }
    presentationNow=0;
    if(cases!=512)return 50;
    const SoundToken token{process.who.entry,process.who.generation};
    const auto& g=baseScope.holder;
    for(bool network:{false,true})for(Id gap:{160ull,161ull,600ull,800ull,801ull}){
        for(unsigned mode=0;mode<6;++mode){
            heardGuns={};
            const ShotId first=mode<2?ShotId{17}:ShotId{0,31,now};
            ShotId second=first;
            if(mode==1)second.discharge=18;
            if(mode==2)second.published+=gap;
            if(mode==3)second.fireSerial=33;
            if(mode==4)second={};
            if(mode==5)second.discharge=17;
            NoteShot(g.context,g.who,expectedCue,now,network,token,SoundState::Ready,expectedCue,first);
            SoundToken found{};Id cue{};
            auto take=[&](Body body){return MatchShot(g.context,body,expectedCue,now+gap,network,found,cue,second);};
            const bool expect=(mode==0&&gap<=800)||(mode==2&&gap<=160);
            if(take(mine.who)!=SoundState::Failed||(take(g.who)==SoundState::Ready)!=expect||
               take(g.who)!=SoundState::Failed)return 51;
        }
    }
    std::puts("PASS r749 512 two-shot delivery schedules and 60 owner, serial, tag and timing boundaries");
    return 0;
}
