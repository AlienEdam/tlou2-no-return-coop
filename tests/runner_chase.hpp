#pragma once
#include "infected_navigation.hpp"

namespace guest_chase_tests {
using namespace infected_navigation_tests;
namespace gp=standalone::runner_guest_position;
// Body coordinates and packet ages come from Shipyard. Use fixture process
// identities, with deliberately different local and host IDs for the runner.
constexpr Id runnerId=147031,hostRunnerId=147032;
constexpr Id hostBoot=147401,guestBoot=147402;
struct Endpoint { unsigned ms,age;Id sequence;xyz guest,host; };
constexpr std::array<Endpoint,4> recorded{{
    {0,0,9631,{402.476074f,1.740849f,239.051102f},{402.444031f,1.740184f,241.167572f}},
    {1234,16,9920,{401.843536f,1.741015f,240.100006f},{401.092285f,1.740831f,241.953964f}},
    {1562,15,9995,{401.933014f,1.741036f,239.737640f},{400.672821f,1.740999f,242.360992f}},
    {1875,0,10062,{401.455780f,1.741067f,240.541107f},{400.493622f,1.741185f,242.574722f}}
}};
inline nr_enemy::View PairRunner(Id now,Id spawner=standalone::runner_swing::Spawner,Id guestActorId=runnerId,Id hostActorId=hostRunnerId){
    host_hit_fixture::Roster game;
    game.now=now-ej::EnemyPollMs-2;
    auto peer=std::make_unique<ej::EnemyBook>();
    const auto setup=[&](ej::EnemyBook& book,ej::Role role){
        book.Link(0,false);book.Configure(role,true,ej::EnemyFollow::Off);book.HostAuthority(true);
        book.Link(1,true);book.EnterStandaloneEncounter();
        book.Spawned(spawner,29,role==ej::Role::Host?hostActorId:guestActorId,game.now-10);
        book.AfterStandaloneFrame(game,ej::VmCallSite,1);
    };
    setup(en::book,ej::Role::Join);setup(*peer,ej::Role::Host);
    ej::EnemyPage page;
    Require(en::book.Build(game.now,true,guestBoot,hostBoot,page)&&peer->Build(game.now,true,hostBoot,guestBoot,page),"both runner rosters");
    en::book.Receive(page,game.now);game.now=now;en::book.AfterStandaloneFrame(game,ej::VmCallSite,1);
    const auto view=en::book.TrialView(spawner,0);
    Require(view.paired&&view.alive&&view.peerAlive&&!view.friendly&&view.key.id==guestActorId&&view.peerId==hostActorId,"both identities of the Shipyard runner are paired");
    return view;
}
struct SwingOpening { unsigned episode; Id name,sequence; unsigned age,windupMs; xyz guest,host; };
constexpr std::array<SwingOpening,2> openings{{
    {92,0x47e83685417cb440ULL,10623,15,407,{398.787628f,1.753570f,242.886978f},{399.871094f,1.743656f,242.580536f}},
    {144,0xc81ec7315a56e424ULL,12885,0,828,{399.026001f,1.746910f,242.235138f},{398.739838f,1.744085f,241.136429f}}
}};
inline void Run(){
    RunnerScene s;
    Put(s.body+0xc0,runnerId);s.track.binding.id=runnerId;
    Put(Address(s.f.enemyRow)+0x40,runnerId);
    s.npc.body[0x4560]=0;s.npc.perception[0x38]=0;
    const auto binding=s.track.binding;
    const auto player=standalone::guest_combat::Identify(s.physical);
    s.f.Rows(false);s.NpcAction({});
    const auto nativeAction=[&]{return draw::IndependentRunner(s.body,runnerId,binding.generation);};
    const auto chase=nativeAction();
    Require(chase==NavigationAction::Chase,"runner with ordinary AI has no shared move");
    for(unsigned seat:{0u,1u}){
        s.Performer(seat);s.f.Rows(true);s.NpcAction(s.PlayerAction());
        Require(nativeAction()==NavigationAction::Engaged,"either player's active action excludes the runner");
    }
    s.Performer(0);s.f.Rows(false);s.NpcAction({});
    Require(nativeAction()==chase,"releasing the runner restores native chase selection");
    std::array<NavigationAction,2> openingActions{},strikeActions{};
    for(unsigned i=0;i<openings.size();++i){
        s.f.SetAction(openings[i].name,rootLineage);s.NpcAction(s.PlayerAction());
        openingActions[i]=nativeAction();
        s.f.SetAction(standalone::runner_swing::RunnerStrikeFor(openings[i].name),rootLineage);
        strikeActions[i]=nativeAction();
        Require(openingActions[i]==NavigationAction::Swing&&strikeActions[i]==NavigationAction::Swing,
                "both exact Shipyard windups and their strikes are solo with independent player actions");
        for(unsigned seat:{0u,1u}){
            s.Performer(seat);s.f.Rows(true);
            Require(nativeAction()==NavigationAction::Engaged,"the same named strike yields when either seat shares it");
        }
        s.Performer(0);s.f.Rows(false);
    }
    for(const auto move:{flinch,finish}){
        s.f.SetAction(move,rootLineage);s.NpcAction(s.PlayerAction());
        Require(nativeAction()==NavigationAction::Engaged,"an infected flinch or finisher keeps native navigation");
    }
    s.NpcAction({});
    // The archived life predicate and the stock-controller fixture have
    // separate image bases. Use the action just verified for the locator replay.
    Require(r52_native::Initialize(),"retail game image for the local life check");
    const auto support=r52_native::Body(false,s.scope,standalone::runner_swing::Spawner,runnerId,runnerId,0);
    std::uintptr_t table{},hp{};
    Require(mem::Read(support.actor,table)&&mem::Read(support.actor+0x610,hp)&&hp,"living retail actor");
    ea::game=table-standalone::enemy_death::retail::Classes.front();Put(s.body,table);Put(s.body+0x610,hp);
    r52_native::Health(true);
    ea::MapActors({},0,false);ea::active=false;en::publishedRoots=0;
    native_join::practiceProfile=false;native_join::shared.actorAllowed=true;ea::nativeCommands=true;en::worldActive=true;
    actionReads=0;engageDuring=dieDuring=false;actionState=chase;
    const auto oldReader=en::readIndependentRunner.exchange(ReadFixtureAction);
    en::originalNavigationStep=Stock;
    const auto started=GetTickCount64();
    const auto view=PairRunner(started);
    nr_enemy::Link link{hostBoot,guestBoot,view.key.run,view.key.encounter,started,true,false,true};
    nr_enemy::Signer auth{encounter_join::Digest{87,1,29}};
    en::channel.Reset();en::channel.LinkState(link);
    auto send=[&](nr_enemy::Packet packet,Id tick){
        nr_enemy::Packet decoded{};
        Require(auth.Read(auth.Sign(packet),decoded)&&en::channel.Receive(decoded,tick),"signed guest chase delivery");
    };
    nr_enemy::Packet offer{nr_enemy::Kind::Offer,true,hostBoot,guestBoot,1,link.run,link.encounter};
    offer.capabilities=nr_enemy::CapAuthority;send(offer,started);
    Id now=started,frame{},seq{},lastScript{};gp::Follow follow;
    Pose primary{},secondary{};unsigned phases{},updates{};
    const auto read=[&]{return now;};
    const auto ask=[&]{return en::PlaceGuestChaseNavigation(s.body,&primary,&secondary,read);};
    const auto pose=[&](unsigned t,Id sequence,xyz host,unsigned age){
        now=started+t;link.at=now;en::channel.LinkState(link);seq=sequence;
        nr_enemy::Sample sample{};sample.sequence=seq;sample.spawner=view.key.spawner;sample.look=binding.look;
        sample.poseReady=true;sample.pose.position=host;sample.age=age;sample.capturedUs=static_cast<std::uint32_t>((now-age)*1000);
        send({nr_enemy::Kind::Observation,true,hostBoot,guestBoot,seq,link.run,link.encounter,sample},now);
    };
    const auto publish=[&]{
        en::BeginChaseFrame(++frame);lastScript=now;
        const auto motion=gp::Follow::ReadForPlacement(en::channel,view.key,read);
        const auto step=follow.Apply(link,view,binding,s.scope,frame,now,motion.sample,
            [&](Pose& from){from=primary;return actionState;},[](const Pose&,const Pose&,NavigationAction){return true;},
            now,motion.bindingAt);
        en::PublishChase(view,binding,player,s.scope,frame,link,motion,step);
    };
    const auto decline=[&]{
        primary=BodyAt(recorded.back().guest);secondary=primary;
        const auto stock=primary;
        Require(!ask()&&Close(primary,stock)&&Close(secondary,stock),"stock navigation retains both output locators");
    };
    const auto& first=recorded.front();
    pose(0,first.sequence,first.host,0);primary=BodyAt(first.guest);secondary=primary;
    stockActor=s.body;stockRoot=primary;stockLocator=&s;stockState=&view;stockJob=&link;differentReturn=nullptr;
    en::BeginChaseFrame(++frame);
    auto retailStep=[&]{return en::InfectedNavigationStep(&primary,s.body,&s,&view,&link,&secondary,5);};
    Require(retailStep()==&primary&&Close(primary,stockRoot),"local AI reaches the stock job before any current script permission");
    publish();
    Require(retailStep()==&primary&&Close(secondary,primary)&&!Close(primary,stockRoot),"registered job consumes both unleased outputs");
    const float cold=standalone::enemy_roots::Distance(primary,BodyAt(first.host));
    Require(cold>1.7f&&cold<1.8f,"first correction starts with a bounded 35 cm step");
    float peakAtLaterEndpoints{};
    for(unsigned index=1;index<recorded.size();++index){
        const auto& prev=recorded[index-1];const auto& next=recorded[index];
        const auto count=(next.ms-prev.ms+15)/16;
        for(unsigned i=1;i<=count;++i){
            const auto t=prev.ms+(next.ms-prev.ms)*i/count;
            const float ratio=float(t-prev.ms)/float(next.ms-prev.ms);
            xyz target{},stock{};
            // Endpoint coordinates are readbacks. We interpolate the host and
            // model the stock job drifting back from the previous correction.
            for(unsigned a=0;a<3;++a){
                target[a]=std::lerp(prev.host[a],next.host[a],ratio);
                stock[a]=std::lerp(prev.host[a],next.guest[a],ratio);
            }
            // Source time stays monotonic into an endpoint whose packet already had age.
            const unsigned age=static_cast<unsigned>(std::lerp(float(prev.age),float(next.age),ratio));
            pose(t,prev.sequence+(next.sequence-prev.sequence)*i/count,target,age);
            primary=BodyAt(stock);secondary=primary;
            if(now-lastScript>=50)publish();
            Require(ask()&&Close(primary,secondary),"current guest chase job consumes the host's position");
            ++updates;
            if(i==count){
                peakAtLaterEndpoints=(std::max)(peakAtLaterEndpoints,standalone::enemy_roots::Distance(primary,BodyAt(next.host)));
                ++phases;
            }
        }
    }
    Require(phases==3&&peakAtLaterEndpoints<.01f,"after acquisition, all later recorded endpoints follow the host within one centimetre");
    const auto resume=[&]{
        actionState=chase;
        pose(static_cast<unsigned>(now-started)+16,seq+1,recorded.back().host,0);publish();
        Require(ask(),"verified script pass reacquires the locally controlled chase");
    };
    for(auto state:{NavigationAction::Engaged,NavigationAction::Unreadable}){
        actionState=state;decline();actionState=chase;decline();resume();
    }
    // The recordings give two opening positions, packet ages and elapsed
    // times. Model the unsampled navigation calls at 16 ms with a fixed host.
    for(unsigned i=0;i<openings.size();++i){
        const auto& o=openings[i];
        actionState=NavigationAction::Engaged;decline();
        const auto base=static_cast<unsigned>(now-started)+64;
        pose(base-32,o.sequence-1,o.guest,0);
        actionState=chase;primary=BodyAt(o.guest);secondary=primary;publish();
        Require(ask(),"fresh independent chase begins at the modeled stock position");
        actionState=openingActions[i];
        const auto startDistance=standalone::enemy_roots::Distance(primary,BodyAt(o.host));
        unsigned calls{},matches{};float firstResidual{},lastResidual{};
        for(unsigned ms=0;;ms=(std::min)(ms+16,o.windupMs)){
            pose(base+ms,o.sequence+calls,o.host,ms?0:o.age);
            primary=BodyAt(o.guest);secondary=primary;
            if(ms==o.windupMs)actionState=strikeActions[i];
            // Exercise a worker seeing the change first and a script publishing it first.
            if((i==1&&!ms)||now-lastScript>=48)publish();
            if(ask())++matches;
            ++calls;
            Require(Close(primary,secondary),"the two retail result locators always agree");
            lastResidual=standalone::enemy_roots::Distance(primary,BodyAt(o.host));
            if(!ms)firstResidual=lastResidual;
            if(ms==o.windupMs)break;
        }
        std::printf("Shipyard solo navigation %u: %u/%u inputs, recorded %.4f m, first %.4f m, at strike %.4f m\n",
                    o.episode,matches,calls,startDistance,firstResidual,lastResidual);
        Require(matches==calls&&std::fabs((startDistance-firstResidual)-.35f)<.001f&&lastResidual<.01f,
                "solo attack starts with a bounded correction and converges over its recorded duration");
        const auto recent=[&](auto v,auto route,auto b,Id scope,Id sequence,Id at){
            return en::RecentRunnerNavigation(v,route,b,scope,sequence,at);
        };
        const auto n=recent(view,link,binding,s.scope,seq,now);
        Require(n&&n->action==NavigationAction::Swing&&n->sequence==seq&&n->at==now&&n->host==o.host&&
                n->stock==o.guest&&n->output[0]==primary.position[0],"the contact identifies the actual committed job");
        auto other=view;++other.key.occurrence;
        auto peer=link;++peer.joinBoot;
        auto replacement=binding;++replacement.generation;
        Require(!recent(other,link,binding,s.scope,seq,now)&&!recent(view,peer,binding,s.scope,seq,now)&&
                !recent(view,link,replacement,s.scope,seq,now)&&!recent(view,link,binding,s.scope+1,seq,now)&&
                !recent(view,link,binding,s.scope,seq-1,now)&&!recent(view,link,binding,s.scope,seq,now+101),
                "a different runner, connection, lifetime, or outdated job cannot explain this contact");
        engageDuring=true;actionReads=0;decline();engageDuring=false;
        actionState=NavigationAction::Swing;decline();resume();
    }
    std::puts("PASS r156 Shipyard independent runner windups and strikes, signed guest navigation and paired handoff");
    engageDuring=true;actionReads=0;decline();Require(actionReads==2,"paired action acquired immediately before commit");engageDuring=false;
    resume();r52_native::Health(false);decline();r52_native::Health(true);
    Put(s.body+0x610,std::uintptr_t{});decline();Put(s.body+0x610,hp);
    Put(s.body+0x94,binding.generation+1);decline();Put(s.body+0x94,binding.generation);resume();
    s.npc.body[0x4560]=4;decline();s.npc.body[0x4560]=0;resume();
    now+=151;decline();
    pose(static_cast<unsigned>(now-started)+16,seq+1,recorded.back().host,0);
    en::BeginChaseFrame(++frame);decline();
    actionState=NavigationAction::Engaged;publish();decline();
    actionState=chase;publish();
    auto wrong=link;++wrong.joinBoot;en::channel.LinkState(wrong);decline();
    wrong=link;wrong.host=true;en::channel.LinkState(wrong);decline();
    Require(en::navigationRecords[view.slot].guestChaseSteps>=updates+1&&en::NavigationJson().find("firstGuestChase")!=std::string::npos,
            "report distinguishes runner updates with ordinary guest AI");
    std::cout<<"r147 guest chase journal "<<en::NavigationJson()<<'\n';
    en::BeginChaseFrame(++frame);en::readIndependentRunner=oldReader;
    en::book.Link(0,false);en::channel.Reset();r52_native::Close();
    std::printf("PASS r147 Shipyard unleased runner navigation: %u interpolated and endpoint updates, cold residual %.4f m, maximum at three later endpoints %.4f m; stock at paired melee, stale input, lease and death\n",
                updates,cold,peakAtLaterEndpoints);
}
}
