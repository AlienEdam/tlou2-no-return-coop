// Included in grapple_rescue_tests. Substitute only the scene queries that
// require the game. The players, swing slots and drawing lease use owned memory.
inline void CheckLastPress(Id edge,Id pending,std::string_view source){
    std::ostringstream out;g::WritePressSamples(out);
    const auto data=out.str();const auto at=data.rfind("\"edge\":");
    Check(at!=std::string::npos&&data.find("\"edge\":"+std::to_string(edge)+",",at)==at&&
          data.find("\"pendingPress\":"+std::to_string(pending)+",",at)!=std::string::npos&&
          data.find("\"source\":\""+std::string(source)+"\"",at)!=std::string::npos,
          "press trace records the decision and any deferred stock command");
}
struct SprintScene {
    static inline g::Cast cast{};
    static inline g::Action swing{};
    static inline unsigned physicalReads{};
    static inline g::Live observed{};
    static g::Live Observe(void*,const nr_enemy::Link&,bool local,bool){
        return local?g::Live{}:observed;
    }
    static g::Cast Resolve(void*,const nr_enemy::Link&,const g::Target& target,bool local){
        return !local&&target.host==cast.actor[2].id?cast:g::Cast{};
    }
    static float Seconds(const g::Script&,Id actor,Id clip){return actor&&clip?2.f:0.f;}
    static const char* Helper(const g::Cast& c,bool* solo,Id* action){
        if(action)*action=swing.name;
        return g::HelperActionRefusal(c,swing,solo);
    }
};
template<class Tick> void SprintHandoff(f::State& scene,const g::Cast& cast,Id scope,Tick tick){
    namespace b=standalone::bystander;
    namespace bn=b::native;
    namespace melee=standalone::r97_melee;
    namespace anim=standalone::animation;
    const auto oldScope=g::runtimeScope,oldScript=bn::scriptScope;
    const auto oldPair=bn::guestPair;const auto oldCurrent=bn::current;
    const auto oldBound=anim::fixtureBoundPose;const auto oldLive=b::scopeLive;
    const auto oldLease=b::drawing.load();
    const auto oldTransit=standalone::tw_state::frames.oneWayMs.exchange(0);
    g::runtimeScope=bn::scriptScope=scope;
    b::scopeLive=[](Id room){return room==g::runtimeScope;};
    anim::fixtureBoundPose=[](void*,native_join::Body* out)->void*{
        ++SprintScene::physicalReads;*out=native_join::Body{{0,0,0,1,0,0,0,1}};return out;
    };
    SprintScene::cast=cast;
    std::array<std::array<std::uint8_t,0x90>,4> rigs{};
    const std::array<Id,4> bodies{cast.body[0],cast.body[1],cast.body[2],scene.other.address};
    const auto position=[&](unsigned role,float z){
        const auto rig=reinterpret_cast<Id>(rigs[role].data());
        f::Store(bodies[role]+0x1c0,rig);f::Store(rig+0x28,bodies[role]);
        auto matrix=standalone::player_math::IdentityMatrix;matrix[14]=z;
        f::Store(rig+0x40,matrix);
    };
    position(0,0);position(1,1);position(3,1);
    std::array<std::uint8_t,0x1160> swing{};
    const auto action=reinterpret_cast<Id>(swing.data());
    f::Store(action+0x1108,scene.host.Seat());
    f::Store(action+0x1108+sizeof(g::mem::Handle),scene.other.Target());

    nr_enemy::Link host{41,82,2,5,GetTickCount64(),true,true,true};
    auto guest=host;guest.host=false;
    nr_enemy::Signer signer{ej::Digest{}};
    auto sign=[&](g::Bytes bytes){return signer.Mac(bytes);};
    auto verify=[&](g::Bytes bytes,g::Bytes tag){
        const auto mac=sign(bytes);return std::equal(mac.begin(),mac.end(),tag.begin(),tag.end());
    };
    melee::Messages peer{melee::Stream::PlayerDodges};
    auto greet=[&](melee::Messages& sender,melee::Messages& receiver,const auto& from,const auto& to){
        auto send=[&](g::Bytes bytes){return receiver.Receive(bytes,to,scope,host.at,verify);};
        sender.Send<melee::PlayerCatalogue::IncludeEscapeRoots>(from,scope,host.at,sign,send,true);
    };
    greet(melee::playerDodges,peer,host,guest);greet(peer,melee::playerDodges,guest,host);
    Check(melee::playerDodges.SupportsGuestHold(scope)&&melee::playerDodges.SupportsRescueApproach(scope),
          "signed rescue capabilities negotiated");
    g::Channel victim;
    const auto offer=[&](g::Grab grab,Id now,unsigned families){
        host.at=guest.at=now;
        victim.Clear(scope,0);
        victim.Publish(scope,now,{grab,0},Step::Offer,{},false,g::Family::Knife,g::ClipDecision{families});
        victim.SendFrames(guest,scope,now,sign,[&](g::Bytes bytes){
            Check(g::channel.Receive(bytes,host,scope,now,verify,true,true,nullptr,false,true,true),
                  "guest hold message accepted");
        });
        const auto received=g::channel.Latest(scope,0);
        Check(received.id.grab==grab&&received.decision&&received.decision->families==families,
              "guest offer or withdrawal reached host");
    };
    const auto frame=[&](Id now){
        host.at=guest.at=g::fixtureInputTime=now;
        g::OwnerFrame<SprintScene>({},host,now);
        g::HelperFrame<SprintScene>({},host,now);
    };
    enum class Case {LocalEscape,MissingLink,Delayed,Replace,Gap,Withdraw};
    for(auto test:{Case::LocalEscape,Case::MissingLink,Case::Delayed,Case::Replace,Case::Gap,Case::Withdraw}){
        g::ResetInput(scope);g::inputEnabled=true;tick(false);
        for(unsigned lane=0;lane<4;++lane)g::channel.Clear(scope,lane);
        b::Unpublish();g::grant={};g::approachMove={};g::live={};g::localContact={};
        SprintScene::observed={};SprintScene::swing={};SprintScene::physicalReads=0;
        const auto before=insertions;
        const auto start=host.at+1000;
        const auto index=static_cast<unsigned>(test);
        const g::Grab grab{{18,scene.npc.id,71,2},g::HoldGenerations(319489+index,319489+index),g::Variant::Open,false};
        b::Received row{};auto& sample=row.frame;auto& stage=sample.move;
        stage.target=grab.target;stage.action=4573+index*100;
        stage.stage=stage.ticket.allocation=4651+index*100;stage.ticket.generation={319489+index,319489+index};
        stage.solved=true;stage.clips={17464107025737942935ULL,16367496244365267466ULL};stage.seconds={2.f,2.f};
        stage.move=stage.enemyMove=melee::StandingStruggle;
        const auto pair=[&](Id wire,Id link,Id now){
            row.at=now;sample.sequence=wire+index*100;stage.ticket.playerWire=link;
            bn::guestPair.Observe(scope,sample);
            if(sample.released){bn::current.reset();b::Unpublish();return;}
            bn::current=row;
            b::Lease lease{scope,stage.action,cast.actor[2].id,cast.body[1],cast.body[2],
                           cast.actor[1].handle,cast.actor[2].handle};
            lease.copyId=cast.actor[1].id;lease.stage=stage;lease.wire=sample.sequence;
            b::PublishLease(lease);
        };
        position(2,1.2f);
        insertOnPoll=true;
        if(test==Case::Delayed||test==Case::Replace){
            auto older=grab;older.token=g::HoldGenerations(17,19);
            // A was sent first, its first delivery is after the tap on unlinked B.
            victim.Clear(scope,0);
            victim.Publish(scope,start-10,{older,0},Step::Offer,{},false,g::Family::Knife,g::ClipDecision{g::AllFamilies});
            pair(4651,0,start);frame(start);pair(4652,0,start);frame(start);
            Check(!g::offered.load(),"unlinked pair alone cannot offer a rescue");
            tick(true);
            Check(insertions==before+1&&!g::channel.Published(scope,1).sequence&&!g::choice.deferred,
                  "unlinked B takes ordinary melee at press time");
            host.at=guest.at=start+16;
            victim.SendFrames(guest,scope,start+16,sign,[&](g::Bytes bytes){
                Check(g::channel.Receive(bytes,host,scope,start+16,verify,true,true,nullptr,false,true,true),"delayed offer accepted");
            });
            frame(start+16);
            Check(g::channel.Latest(scope,0).id.grab==older&&!g::offered.load()&&!g::grant.id.press,
                  "A cannot rescue during B");
            if(test==Case::Replace){
                ++stage.action;++stage.ticket.generation[1];
            }
            offer(grab,start+32,g::AllFamilies);pair(4653,492,start+32);frame(start+32);
            insertOnPoll=false;tick(true);tick(false);
            Check(!g::channel.Published(scope,1).sequence&&!g::grant.id.press&&insertions==before+1,
                  "neither late offer claims a held button");
            if(test==Case::Replace){
                Check(!g::offered.load(),"a newer signed pair cannot use B's late offer");
                insertOnPoll=true;tick(true);tick(false);
                Check(insertions==before+2&&!g::channel.Published(scope,1).sequence,"replacement leaves the next tap ordinary");
                continue;
            }
            Check(g::live.grab==grab&&g::live.guestWitness,"only B is live on link");
        }else{
            offer(grab,start,g::AllFamilies);pair(4651,492,start);
            if(test==Case::LocalEscape){
                g::HoldLifetime native;
                auto& observed=SprintScene::observed;
                observed.localVictim=false;observed.cast=cast;
                observed.grab=native.Bind(grab,cast.actor,{action,melee::StandingStruggle,{},42},0,true);
                Check(observed.grab.token==1&&observed.grab!=grab,"independent native host serial");
            }
            frame(start);
        }
        const auto at=g::fixtureInputTime;
        const auto count=insertions;
        Check(g::offered.load()&&g::offered.load()->assist,"verified signed approach at the tap");
        insertOnPoll=test!=Case::Delayed;tick(true);
        auto request=g::channel.Published(scope,1);
        Check(request.id.press&&request.id.grab==g::live.grab&&request.hostHold&&request.received==at&&
              request.hostHold->assist==g::Assist::Admitted&&!g::choice.deferred&&!g::edgeOffer&&insertions==count,
              "host sprint chooses rescue once even without stock insertion");
        CheckLastPress(request.id.press,0,"displayed pose sampled");
        insertOnPoll=true;tick(true);tick(false);
        Check(insertions==count&&g::channel.Published(scope,1).sequence==request.sequence,"no second outcome while held");
        if(test==Case::LocalEscape||test==Case::MissingLink){
            SprintScene::observed={};
            if(test==Case::LocalEscape){
                sample.released=true;stage.move=stage.enemyMove=melee::EllieStandingEscape;
                offer(grab,at+40,0);
            }
            pair(4652,0,at+40);frame(at+40);
        }else{
            SprintScene::swing={action,123};
            frame(at+1);
            auto entry=g::channel.Published(scope,2);
            if(test==Case::Gap){
                const auto old=request;
                Check(g::grant.Matches(old,at+1),"first approach already granted");
                SprintScene::swing={};g::HelperFrame<SprintScene>({},host,at+1);
                // The first contact is still awaiting a host decision.
                tick(true);tick(false);
                request=g::channel.Published(scope,1);
                Check(request.id.press>old.id.press&&request.id.grab==old.id.grab&&insertions==count,
                      "fresh rescue tap on the same hold has its own request");
                g::channel.Publish(scope,at+2,old.id,Step::Cancel,{},false,g::Family::Knife,
                                   g::ClipDecision{0,g::Refusal::Expired},{},{},true);
                Check(g::channel.Published(scope,1).sequence==request.sequence,"late approach cancellation cannot overwrite newer input");
                SprintScene::physicalReads=0;SprintScene::swing={action,123};frame(at+2);
                entry=g::channel.Published(scope,2);
            }
            Check(entry.step==Step::Approach&&entry.id==request.id&&g::grant.Matches(request,at+2)&&
                  g::approachMove.awaitingIdleHelper,"host grants exactly the new press");
            const auto deadline=g::grant.through;
            SprintScene::swing={};
            pair(4654,0,at+16);frame(at+16);
            Check(!g::offered.load()&&g::grant.through==deadline&&!SprintScene::physicalReads,
                  "a granted approach cannot move in a gap");
            if(test!=Case::Withdraw){
                pair(4655,493,at+32);frame(at+32);
                const auto contact=g::channel.Published(scope,1);
                Check(contact.id==request.id&&contact.hostHold&&contact.hostHold->assist==g::Assist::Placed&&
                      SprintScene::physicalReads==1&&g::channel.Published(scope,2).sequence==entry.sequence&&
                      g::grant.through==deadline,"one contact on rebind without a second grant");
            }
            offer(grab,at+40,0);frame(at+40);
        }
        const auto refusal=g::channel.Published(scope,2);
        Check(refusal.step==Step::Ordinary&&refusal.id==request.id&&!g::grant.id.press&&
              !g::channel.Published(scope,1).sequence&&!g::choice.TakeOrdinary(),"no ungranted wait or replay after loss");
        frame(at+200);
        Check(!g::offered.load()&&g::InputTime()==at+200,"ordinary tap uses the script clock with no live grab");
        tick(true);tick(false);
        Check(insertions==count+1&&!g::channel.Published(scope,1).sequence,"one fresh ordinary tap before 350 ms");
        sample.released=false;stage.move=stage.enemyMove=melee::StandingStruggle;
        offer(grab,at+220,g::AllFamilies);pair(4656,494,at+220);frame(at+220);
        Check(g::offered.load()&&!g::grant.id.press&&g::channel.Published(scope,2).sequence==refusal.sequence&&
              insertions==count+1,"late live link cannot reuse either tap");
    }
    std::puts("PASS r604 host serial escape and pre-grant link loss leave the next 200 ms tap ordinary");
    std::puts("PASS r604 delayed A and replacement cannot claim an unlinked B tap or cancel a fresh B rescue");
    std::puts("PASS r604 late approach cancellation cannot overwrite the next signed rescue tap");
    std::puts("PASS r604 host sprint reaches one contact after a granted gap and rebind");
    // The guest receives the host's signed offer and grant through the wire.
    g::ResetInput(scope);g::inputEnabled=true;tick(false);
    for(unsigned lane=0;lane<4;++lane)g::channel.Clear(scope,lane);
    b::Unpublish();g::live={};g::grant={};g::approachMove={};g::localContact={};
    const auto sendHost=[&](Id at){
        guest.at=host.at=g::fixtureInputTime=at;
        victim.SendFrames(host,scope,at,sign,[&](g::Bytes bytes){
            Check(g::channel.Receive(bytes,guest,scope,at,verify,true,true,nullptr,false,true,true),"signed host message");
        });
        g::HelperFrame<SprintScene>({},guest,at);
    };
    const auto start=host.at+1000;
    const g::Grab held{{18,scene.npc.id,71,2},31,g::Variant::Open,true};
    const g::RescuePress hold{{31,cast.actor[2].handle.generation},0,{},g::Assist::Admitted};
    victim.Publish(scope,start,{held,0},Step::Offer,{},false,g::Family::Knife,g::ClipDecision{g::AllFamilies},{},hold);
    position(2,1.2f);sendHost(start);
    const auto count=insertions;
    insertOnPoll=true;tick(true);tick(false);
    const auto first=g::channel.Published(scope,1);
    Check(first.id.grab==held&&first.hostHold&&first.hostHold->assist==g::Assist::Admitted&&insertions==count,
          "guest sprint uses signed offer before generic insertion");
    position(2,-1.f);SprintScene::swing={action,melee::FreePlayerSwings.front()};
    sendHost(start+16);tick(true);tick(false);
    Check(insertions==count+1&&g::channel.Published(scope,1).sequence==first.sequence&&!g::choice.deferred,
          "swing at a different target passes through with the first reply outstanding");
    victim.Publish(scope,start+32,first.id,Step::Ordinary,{},false,g::Family::Knife,g::ClipDecision{0,g::Refusal::Changed},{},{},true);
    sendHost(start+32);tick(false);
    Check(insertions==count+1&&!g::channel.Published(scope,1).sequence,"late refusal cannot replay either tap");
    std::puts("PASS r604 conflicting follow-up keeps ordinary melee through a delayed reply");
    SprintScene::swing={};SprintScene::physicalReads=0;
    position(2,4.f);sendHost(start+48);tick(true);tick(false);
    Check(insertions==count+2&&!g::channel.Published(scope,1).sequence,"fresh out-of-range offer leaves melee alone");
    position(2,1.2f);sendHost(start+64);insertOnPoll=false;tick(true);
    const auto second=g::channel.Published(scope,1);
    Check(second.id.press>first.id.press&&second.id.grab==held&&!g::choice.deferred,"new guest sprint request");
    victim.Publish(scope,start+80,second.id,Step::Approach,{},false,g::Family::Knife,{},{},{},true);
    sendHost(start+80);insertOnPoll=true;tick(true);tick(false);
    const auto placed=g::channel.Published(scope,1);
    Check(placed.id==second.id&&placed.hostHold&&placed.hostHold->assist==g::Assist::Placed&&
          SprintScene::physicalReads==1&&insertions==count+2,"one guest contact with no ordinary swing");
    std::puts("PASS r604 guest sprint reaches one contact on the signed host grant");
    g::fixtureInputTime=0;
    for(auto body:bodies)f::Store(body+0x1c0,Id{});
    b::Unpublish();if(oldLease)b::PublishLease(*oldLease);
    anim::fixtureBoundPose=oldBound;b::scopeLive=oldLive;
    bn::current=oldCurrent;bn::guestPair=oldPair;bn::scriptScope=oldScript;g::runtimeScope=oldScope;
    standalone::tw_state::frames.oneWayMs=oldTransit;
    g::live={};g::grant={};g::approachMove={};g::localContact={};
    for(unsigned lane=0;lane<4;++lane)g::channel.Clear(scope,lane);
}
