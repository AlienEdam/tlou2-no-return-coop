// Included in grapple_rescue_tests. Substitute only the scene queries that
// require the game. The players, swing slots and drawing lease use owned memory.
inline void CheckLastPress(Id edge,Id pending,std::string_view source){
    std::ostringstream out;g::WritePressSamples(out);
    const auto data=out.str();const auto at=data.rfind("\"edge\":");
    Check(at!=std::string::npos&&data.find("\"edge\":"+std::to_string(edge)+",",at)==at&&
          data.find("\"pendingPress\":"+std::to_string(pending)+",",at)!=std::string::npos&&
          data.find("\"source\":\""+std::string(source)+"\"",at)!=std::string::npos,
          "press trace names the earlier reservation and the sampled pose");
}
struct SprintScene {
    static inline g::Cast cast{};
    static inline g::Action swing{};
    static inline unsigned physicalReads{};
    static g::Live Observe(void*,const nr_enemy::Link&,bool,bool){return {};}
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
        g::OwnerFrame<SprintScene>({},host,now);
        g::HelperFrame<SprintScene>({},host,now);
    };
    enum class Case {Sprint,Escape,Release,EndOnly,Withdraw,Replace,Conflict};
    for(auto test:{Case::Sprint,Case::Escape,Case::Release,Case::EndOnly,Case::Withdraw,Case::Replace,Case::Conflict}){
        g::ResetInput(scope);g::inputEnabled=true;tick(false);
        for(unsigned lane=0;lane<4;++lane)g::channel.Clear(scope,lane);
        b::Unpublish();g::grant={};g::approachMove={};g::live={};g::localContact={};
        const auto before=insertions;
        const auto start=GetTickCount64();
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
        position(2,test==Case::Conflict?-1.f:1.2f);
        SprintScene::swing=test==Case::Conflict?g::Action{action,melee::FreePlayerSwings.front()}:g::Action{};
        SprintScene::physicalReads=0;
        if(test!=Case::Sprint)offer(grab,start,g::AllFamilies);
        pair(4651,0,start);frame(start);
        pair(4652,0,start);frame(start);
        Check(g::offered.load()&&g::offered.load()->awaitingOffer&&!g::live.grab,"unlinked struggle only offers input");
        insertOnPoll=test==Case::Conflict;tick(true);
        const auto request=g::channel.Published(scope,1);
        if(test==Case::Conflict){
            Check(!request.sequence&&!g::choice.deferred&&!g::rescueEdge&&insertions==before+1,
                  "swing aimed at the other enemy in front bypasses a grab behind");
            tick(false);pair(4653,492,start);frame(start);
            Check(g::live.grab==grab&&!g::offered.load()->awaitingOffer,"verified offer behind helper");
            tick(true);tick(false);
            Check(!g::channel.Published(scope,1).sequence&&!g::choice.deferred&&insertions==before+2,
                  "a linked offer cannot steal the other target either");
            std::puts("PASS r604 conflicting swing keeps ordinary melee with an unlinked or linked grab behind");
            continue;
        }
        Check(request.id.grab==grab&&request.id.press&&g::choice.deferred&&request.hostHold&&
              request.hostHold->hold.episode==stage.action,"sprint tap reserves original signed episode");
        CheckLastPress(request.id.press,0,"displayed pose awaiting offer");
        const auto at=request.received;
        insertOnPoll=true;tick(true);frame(at);
        Check(!g::grant.id.press&&!SprintScene::physicalReads&&insertions==before,"no grant or movement in initial gap");
        if(test==Case::Sprint){
            tick(false);tick(true);
            CheckLastPress(g::mappedPress.press,request.id.press,"displayed pose awaiting offer");
            offer(grab,at+16,g::AllFamilies);
        }
        if(test==Case::Escape||test==Case::Release||test==Case::EndOnly){
            sample.released=test!=Case::Escape;
            if(!sample.released)stage.move=stage.enemyMove=melee::EllieStandingEscape;
            pair(4653,0,at+40);
            if(test==Case::Release)offer(grab,at+40,0);
            frame(at+40);
        }else{
            SprintScene::swing={action,123}; // Occupied until the helper returns to idle.
            pair(4653,492,at+16);frame(at+16);
            const auto entry=g::channel.Published(scope,2);
            Check(g::live.guestWitness&&g::live.grab==grab&&entry.step==Step::Approach&&entry.id==request.id&&
                  g::grant.Matches(request,at+16)&&g::approachMove.awaitingIdleHelper,"linked lease grants the original attempt");
            const auto deadline=g::grant.through;
            SprintScene::swing={};
            pair(4654,0,at+32);frame(at+32);
            Check(!g::live.grab&&g::grant.through==deadline&&!SprintScene::physicalReads&&
                  g::channel.Published(scope,1).sequence==request.sequence,"second gap cannot advance or refresh the grant");
            if(test==Case::Sprint){
                pair(4655,493,at+48);frame(at+48);
                const auto contact=g::channel.Published(scope,1);
                Check(contact.step==Step::Request&&contact.hostHold&&contact.hostHold->assist==g::Assist::Placed,
                      "verified helper at stock contact publishes the placed request");
                Check(contact.id==request.id&&
                      SprintScene::physicalReads==1&&g::channel.Published(scope,2).sequence==entry.sequence&&
                      g::grant.through==deadline,"rebind reaches contact exactly once without another grant");
                offer(grab,at+64,0);frame(at+64);
            }else if(test==Case::Withdraw){
                offer(grab,at+40,0);frame(at+40);
            }else{
                ++stage.ticket.generation[1];pair(4655,0,at+40);frame(at+40);
            }
        }
        const auto refusal=g::channel.Published(scope,2);
        Check(refusal.step==Step::Ordinary&&refusal.id==request.id&&!g::choice.deferred&&!g::grant.id.press&&
              !g::channel.Published(scope,1).sequence&&!g::choice.TakeOrdinary(),"confirmed end retires the exact press immediately");
        tick(true);tick(false);
        Check(insertions==before,"no replay on hold or button up");
        if(test==Case::Release){
            frame(at+200);Check(!g::offered.load(),"no candidate after release and withdrawal");
            tick(true);tick(false);
            Check(insertions==before+1,"ordinary queue works before the old 350 ms deadline");
        }
        sample.released=false;stage.move=stage.enemyMove=melee::StandingStruggle;
        stage.ticket.generation={319489+index,319489+index};
        const Id late=test==Case::Release?at+220:at+80;
        pair(4656,494,late);frame(late);
        Check(!g::grant.id.press&&g::channel.Published(scope,2).sequence==refusal.sequence&&
              SprintScene::physicalReads==(test==Case::Sprint?1u:0u),"late link cannot resurrect the retired attempt");
        if(test!=Case::Release){position(2,4.f);frame(at+200);tick(true);tick(false);}
        Check(insertions==before+1&&!g::choice.deferred&&!g::channel.Published(scope,1).sequence,
              "fresh unrelated tap at 200 ms enters the ordinary queue exactly once");
    }
    std::puts("PASS r604 sprint tap through host offer, lease, grant, gap and rebind reaches one contact");
    std::puts("PASS r604 release, escape, withdrawal and replacement retire input before the next ordinary tap");
    for(auto body:bodies)f::Store(body+0x1c0,Id{});
    b::Unpublish();if(oldLease)b::PublishLease(*oldLease);
    anim::fixtureBoundPose=oldBound;b::scopeLive=oldLive;
    bn::current=oldCurrent;bn::guestPair=oldPair;bn::scriptScope=oldScript;g::runtimeScope=oldScope;
    standalone::tw_state::frames.oneWayMs=oldTransit;
    g::live={};g::grant={};g::approachMove={};g::localContact={};
    for(unsigned lane=0;lane<4;++lane)g::channel.Clear(scope,lane);
}
