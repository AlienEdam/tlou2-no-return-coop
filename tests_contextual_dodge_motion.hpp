// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "src/player_dodge_native.hpp"
#include "tests_tw_player_animation.hpp"
#include "tests_tw_player_locator.hpp"
#include "tests_tw_root_owner.hpp"

namespace contextual_dodge_motion_tests {
namespace owner=standalone::tw_player_root_owner;
namespace paired=standalone::tw_player_paired;
namespace dodge=standalone::tw_player_dodge_root;
namespace replay=standalone::player_dodge;
namespace melee=standalone::r97_melee;
namespace players=standalone::r97_players;
namespace locator=standalone::tw_player_locator;
namespace commit=standalone::tw_player_root_commit;
namespace state=standalone::tw_state;
namespace move=standalone::tw_movement;
namespace mem=native_join::native;
namespace animation=tw_player_animation_tests;
using tw_root_commit_tests::Address;
using tw_root_commit_tests::Put;
using tw_root_commit_tests::Require;
using native_join::Body;
using Id=std::uint64_t;

// Data-only retail-layout fixture. Only the playable vtable and seat-cache pages are committed.
struct Image {
    void* mapping=VirtualAlloc(nullptr,0x4124000,MEM_RESERVE,PAGE_NOACCESS);
    std::uintptr_t base=reinterpret_cast<std::uintptr_t>(mapping);
    std::uintptr_t previous=mem::game;
    Image(){
        const auto page=[&](std::uintptr_t offset){
            return VirtualAlloc(reinterpret_cast<void*>(base+(offset&~std::uintptr_t{4095})),4096,MEM_COMMIT,PAGE_READWRITE);
        };
        if(!mapping||!page(locator::PlayerVtable)||!page(commit::Cache)){
            if(mapping)VirtualFree(mapping,0,MEM_RELEASE);
            throw std::runtime_error("could not allocate the contextual-dodge fixture pages");
        }
        for(const auto& slot:locator::Slots)Put(base+locator::PlayerVtable+slot.offset,base+slot.rva);
        mem::game=base;
    }
    ~Image(){mem::game=previous;VirtualFree(mapping,0,MEM_RELEASE);}
    Image(const Image&)=delete;
};

inline constexpr Id remoteLook=0x54,localLook=0x46,ticket=59,enemyId=8419393087952807791ULL;
inline constexpr native_join::Place scene{29,31,3};
inline constexpr unsigned actionGeneration=43,enemyGeneration=48;
using Lineage=standalone::victim_roots::Lineage;
inline constexpr Lineage rootLineage{27,0,117},directionLineage{27,1,117};

struct Fixture {
    Image image;
    bool oldAllowed=native_join::shared.actorAllowed.exchange(true);
    tw_root_owner_tests::Player physical,replica;
    alignas(16) std::array<std::byte,0x170> controller{};
    alignas(16) std::array<std::byte,0x1140> action{};
    alignas(16) std::array<std::byte,0x1140> childAction{};
    alignas(16) std::array<std::byte,0x210> playerRow{},enemyRow{},enemy{};
    alignas(16) std::array<Id,0x130/sizeof(Id)> definition{};
    alignas(16) std::array<std::byte,0x60> resource{};
    std::array<std::uintptr_t,2> actionSlot{},enemySlot{};
    std::atomic<Id> scope{53};
    std::atomic<bool> encounter{true};
    Id session=owner::Session(ticket);
    Id serial=0;
    std::uintptr_t actor=Address(replica.object);
    mem::Handle enemyHandle{Address(enemySlot),enemyGeneration};
    dodge::Proof proof{};
    animation::Body graph{14,animation::source};
    animation::CommandList commands;
    state::Channel channel;
    tw_player_locator_tests::Trace setTrace{};
    owner::Health life{};
    unsigned poseCalls{},stockCalls{};
    inline static thread_local Fixture* active{};
    static constexpr Body still{{3.f,0.f,2.f,1.f,0.f,0.f,0.f,1.f}};

    Fixture(){
        active=this;
        physical.Bind(0,9,localLook);
        replica.Bind(1,14,remoteLook);
        commit::Frame initial{};initial.parent.names[0]=initial.parent.names[1]=0x7fcccccc;
        initial.parent.pose.v[7]=1.f;initial.local=still;Put(actor+0x100,initial);
        Put(actor+0x80,replica.handle.slot);Put(actor+0xc0,Id{93});
        Put(Address(physical.object)+0x80,physical.handle.slot);
        const auto mob=Address(enemy),instance=Address(action),ctrl=Address(controller);
        enemySlot[1]=mob;Put(mob+0x80,enemyHandle.slot);Put(mob+0x94,enemyGeneration);Put(mob+0xc0,enemyId);
        actionSlot[1]=instance;Put(instance+0x94,actionGeneration);
        Put(actor+0x3108,ctrl);Put(ctrl,image.base+paired::ControllerTable);Put(ctrl+0x118,actor);
        Put(Address(playerRow),image.base+paired::PlayerRow);Put(Address(playerRow)+0x10,instance);
        Put(Address(playerRow)+0x40,Id{93});Put(Address(playerRow)+0xd0,replica.handle);
        Put(Address(enemyRow),image.base+paired::CharacterRow);Put(Address(enemyRow)+0x10,instance);
        Put(Address(enemyRow)+0x40,enemyId);Put(Address(enemyRow)+0x1c0,enemyHandle);
        Put(instance+0xe90,Address(definition));Put(instance+0xe98,Address(resource));Put(instance+0xea0,Id{112});
        Put(instance+0xeb0,17u);Put(Address(resource)+0x58,17u);
        Put(actor+0x1b8,Address(graph.control));Put(actor+0x1c0,Address(graph.fg));
        proof={session,scope.load(),19,&scope,&encounter,{replica.handle,93},{enemyHandle,enemyId},actor,mob,{},actionGeneration};
        SetAction(melee::PlayerDodgeRoot,rootLineage);
        channel.Bind(ticket,scene,remoteLook);
        players::ResetFrames();players::BindFrameSeats(nullptr);
        players::InstallFrames(reinterpret_cast<std::uintptr_t>(&animation::Exact)-0x1351a30);
        players::FrameStart();players::ApplyFrame(actor,nullptr,0.f);
        tw_player_locator_tests::trace=&setTrace;
        setTrace.actor=actor;
        Require(owner::HasLife(actor,life),"replica must carry a live, address-bound health component");
    }
    ~Fixture(){
        End();
        tw_player_locator_tests::trace=nullptr;owner::Release();owner::Session(0);channel.Disconnect();
        players::ResetFrames();players::FrameStart();players::InstallFrames(0);move::peer.Reset();
        native_join::shared.actorAllowed=oldAllowed;active=nullptr;
    }
    void Rows(bool enrolled,bool both=true){
        const auto instance=Address(action);
        Put(Address(controller)+0x130,enrolled?Address(actionSlot):std::uintptr_t{});
        Put(Address(controller)+0x138,enrolled?actionGeneration:0u);
        Put(instance+0x10e8,Address(playerRow));Put(instance+0x10f0,both?Address(enemyRow):std::uintptr_t{});
    }
    void SetAction(Id name,const Lineage& lineage){
        auto instance=Address(action);unsigned generation=actionGeneration;
        if(melee::DodgeDirection(name)){
            childAction=action;instance=Address(childAction);++generation;
        }
        actionSlot[1]=instance;
        std::uintptr_t selected{};
        if(mem::Read(Address(controller)+0x130,selected)&&selected)Put(Address(controller)+0x138,generation);
        Put(Address(playerRow)+0x10,instance);Put(Address(enemyRow)+0x10,instance);
        definition[0]=name;Put(instance+0x94,generation);Put(instance+0xd18,lineage);
        proof.action={instance,name,lineage,generation};proof.generation=generation;
    }
    void Start(Id until){
        players::dodgeBody=actor;players::dodgeUntil=until;
        dodge::Update(proof,until);
    }
    void End(){dodge::Clear();players::dodgeBody=0;players::dodgeUntil=0;Rows(false);}
    Body Read(std::uintptr_t at)const{
        Body out{};Require(mem::Read(at+offsetof(commit::Frame,local),out),"read native BoundFrame");
        return out;
    }
    bool Selected(){
        commit::Selection selection{};bool accepted{};
        commit::Change([&]{accepted=owner::Select(actor,replica.handle.generation,selection);});
        return accepted;
    }
    static void* __fastcall Copy(void* dst,const void* src){
        return std::memcpy(dst,src,sizeof(commit::Frame));
    }
    void NativeWrite(const Body& body){
        Put(actor+0x100+offsetof(commit::Frame,local),body);
        auto* cache=reinterpret_cast<void*>(image.base+commit::Cache+sizeof(commit::Frame));
        Require(commit::Dispatch(image.base,&owner::Select,&Copy,cache,reinterpret_cast<const void*>(actor+0x100))==cache,
                "native playable copy returned the observer's physical cache");
    }
    static std::uintptr_t __fastcall Stock(std::uintptr_t ac,std::uintptr_t context,std::uintptr_t list){
        auto& f=*active;++f.stockCalls;
        Require(ac==Address(f.graph.control)&&context==Address(f.graph.ctx)&&list==Address(f.commands.descriptor),
                "native contextual animation retained its original physical arguments");
        // A known native list, so forwarding a return value alone cannot pass this check.
        f.commands.words[3]=0x20004;f.commands.words[4]=0;Put(list+12,5u);
        return Address(f.commands.words)+16;
    }
    void DrawGraph(bool expectStock){
        commands.Clear();const unsigned before=stockCalls;
        const auto result=players::CreateFrame(true,actor,Address(graph.control),Address(graph.ctx),Address(commands.descriptor),&Stock);
        Require(result==Address(commands.words)+16,"remote animation returns the native command cursor");
        if(expectStock){
            Require(stockCalls==before+1&&commands.End()==5&&commands.Find(4)==3,
                    "contextual native graph owns the dodge while its locator moves");
        }else{
            Require(stockCalls==before&&commands.Find(0xd)>=0,"ordinary TW graph reacquires the same remote actor");
        }
    }
    move::Display DrawSigned(bool senderGuest,unsigned seq,const Body& source,Id at,std::optional<Id> elapsedMs={}){
        state::Frame packet{};
        packet.owner={scene,remoteLook,7};packet.seq=seq;packet.ownerAlive=true;packet.lifeStartSeq=1;
        packet.locator={{source.v[0],source.v[1],source.v[2]},{source.v[4],source.v[5],source.v[6],source.v[7]}};
        const join_flow::Bytes32 key{47,11};
        const Id elapsed=elapsedMs.value_or(Id{16}*seq);
        const auto wire=state::Wrap({state::Kind::State,packet.owner,seq,Id{100000}+1000*elapsed},senderGuest,key,state::Encode(packet));
        state::Header header{};join_flow::Span payload{};
        Require(!state::Open(wire,senderGuest,key,header,payload)&&state::Open(wire,!senderGuest,key,header,payload),
                "authenticated source routes to its opposite observer only");
        const double tick=1000.+static_cast<double>(elapsed);
        Require(channel.Receive(header,payload,ticket,at,tick),"accept current signed owner state on this encounter");
        state::Remote latest{};move::Display draw{};
        Require(channel.DrawWith(ticket,scene,remoteLook,tick,16.,latest,draw,[](auto,auto,auto){})&&(seq==1||draw.locatorValid)&&
                latest.ownerAlive&&latest.seq==seq&&owner::Fresh(at,latest.received),"draw the newly received living owner locator");
        return draw;
    }
    Body Place(const move::Locator& draw,owner::RootAccess access,Id now){
        Body desired{{draw.position[0],draw.position[1],draw.position[2],1.f,
                      draw.rotation[0],draw.rotation[1],draw.rotation[2],draw.rotation[3]}};
        Require(access.mode!=owner::RootMode::Blocked&&owner::Access(actor,now)==access,"locator must still belong to this action");
        owner::Release();setTrace.step=0;setTrace.good=true;setTrace.expected=desired;
        const locator::detail::Receiver receiver{image.base,actor,physical.handle,replica.handle};
        {
            commit::NetworkSetScope ownSet;
            const auto admitted=[&]{return access.mode==owner::RootMode::Ordinary||owner::Access(actor,GetTickCount64())==access;};
            Require(locator::detail::ApplyTo(actor,desired,tw_player_locator_tests::mock,receiver,admitted)&&setTrace.good&&setTrace.step==4,
                    "full physical BoundFrame SET and completion ran for this source pose");
        }
        owner::Publish(ticket,session,++serial,now,now,remoteLook,actor,physical.handle,replica.handle,life,desired,access);
        Require(Selected(),"retain the measured setter readback for the same action epoch");
        access.ApplyOrdinary([&]{++poseCalls;players::ApplyFrame(actor,nullptr,0.f);});
        NativeWrite(still);
        Require(Read(actor+0x100).v==desired.v&&Read(image.base+commit::Cache+sizeof(commit::Frame)).v==desired.v,
                "native cache contention preserves the same displayed translation and facing");
        Require(Read(Address(physical.object)+0x100).v==Body{}.v,"the local player is untouched by incoming motion");
        return desired;
    }
};

inline melee::Move Opening(unsigned episode){
    melee::Move m{};m.episode=episode;m.hostId=enemyId;m.guestId=enemyId;m.spawner=127;m.ordinal=3;m.name=melee::PlayerDodgeRoot;
    return m;
}
inline replay::Mirror OpenMirror(Fixture& f,unsigned episode){
    replay::Mirror mirror;
    const auto move=Opening(episode);
    const replay::Pair current{{},enemyId,f.proof.player,f.proof.enemy,f.actor,Address(f.enemy)};
    const auto read=[&]{return std::optional{f.proof.action};};
    const auto start=[&](const replay::Action&){return f.proof.action;};
    Require(mirror.StartOrAdvance(f.scope.load(),1000,move,current,read,start,[]{return Id{1000};})==replay::Result::Started&&
            mirror.MovesLocator(f.proof.action),"signed contextual opening accepted by the native mirror");
    return mirror;
}

// Scope the same serialized producer globals used by the encounter script. No game code runs.
struct NativeLease {
    using Session=standalone::tw_player_native::PublicSession;
    replay::Mirror oldMirror=replay::mirror;
    decltype(standalone::tw_player_native::publicSession.load()) oldSession=standalone::tw_player_native::publicSession.load();
    Id oldScope=standalone::enemies::scopeVersion.load();
    bool oldActive=standalone::enemies::worldActive.load();
    nr_enemy::Link link{};
    NativeLease(Fixture& f,bool sourceGuest){
        link={71,73,3,9,GetTickCount64(),true,sourceGuest,true};
        standalone::tw_player_native::publicSession.store(std::make_shared<const Session>(Session{71,73,ticket,f.session}));
        standalone::enemies::scopeVersion=f.scope.load();standalone::enemies::worldActive=true;
    }
    void Start(const replay::Mirror& mirror,const replay::Action& live,Id now){
        replay::mirror=mirror;replay::SetLease(link,now,true,&live);
    }
    void End(){replay::SetLease(link,GetTickCount64(),false);}
    ~NativeLease(){
        End();replay::mirror=oldMirror;standalone::tw_player_native::publicSession.store(oldSession);
        standalone::enemies::scopeVersion=oldScope;standalone::enemies::worldActive=oldActive;
    }
};

template<class Check> inline void SignedMoves(const nr_enemy::Link& link,Id scope,bool sourceIsHost,Check check){
    nr_enemy::Link sender=link,receiver=link;
    sender.host=sourceIsHost;receiver.host=!sourceIsHost;
    const auto now=GetTickCount64();sender.at=receiver.at=now;
    melee::Messages out(melee::Stream::PlayerDodges),in(melee::Stream::PlayerDodges);
    const join_flow::Bytes32 key{29,91};
    const auto sign=[&](join_flow::Span data){return join_flow::Sha(key,{data});};
    const auto verify=[&](join_flow::Span data,join_flow::Span tag){
        const auto expected=sign(data);
        return tag.size()==expected.size()&&std::equal(tag.begin(),tag.end(),expected.begin());
    };
    const auto forward=[&](auto packet){return in.Receive(packet,receiver,scope,now,verify);};
    const auto acknowledge=[&](auto packet){return out.Receive(packet,sender,scope,now,verify);};
    const auto exchange=[&](const melee::Move& sent){
        Require(out.Publish(scope,now,sent)!=0,"owner publishes the retail dodge action");
        out.Send(sender,scope,now,sign,forward);
        melee::Move received{};Require(in.Take(scope,now,received),"opposite role accepted this exact signed dodge phase");
        in.Send(receiver,scope,now,sign,acknowledge);
        return received;
    };
    check(exchange,out);
}

inline void Trajectory(bool ownerIsGuest,unsigned episode,Id direction,unsigned frames=42,unsigned branchFrame=17,Id witnessedEvasion=0){
    Fixture f;
    NativeLease native(f,ownerIsGuest);
    f.proof.episode=episode;
    move::peer.Configure({});move::peer.Reset();
    replay::Mirror mirror;
    if(witnessedEvasion){
        f.SetAction(witnessedEvasion,rootLineage);
        SignedMoves(native.link,f.scope.load(),!ownerIsGuest,[&](const auto& exchange,const auto&){
            auto request=Opening(0);request.name=witnessedEvasion;request.witnessedPair=true;
            const auto received=exchange(request);
            const replay::Pair actors{{},enemyId,f.proof.player,f.proof.enemy,f.actor,Address(f.enemy)};
            Require(received.name==witnessedEvasion&&melee::ValidPlayerMelee(received)&&!melee::ValidPlayerDodge(received),
                    "the actual strike evasion takes the authenticated witnessed player-melee wire path");
            const auto result=mirror.PlayerMelee(f.scope.load(),1000,received,actors,[&]{return std::optional{f.proof.action};},
                []{return replay::Occupancy::Ready;},[](const auto&){return true;},
                [&](const auto&){return standalone::victim_roots::Submission{f.proof.action,false};},[]{return Id{1000};});
            Require(result==replay::Result::Started,"observer accepted the same contextual action against the runner");
            f.proof.episode=received.episode;
        });
    }else mirror=OpenMirror(f,episode);
    const float side=ownerIsGuest?1.f:-1.f;
    unsigned moving{},turning{},during{},after{};
    Body previous=Fixture::still,endPose{};
    // The r84 guest episodes lasted 671/672 ms on the observer. The reciprocal
    // r83 host episode lasted 672 ms. The world trajectory is controlled test input.
    constexpr unsigned warmup=5;
    for(unsigned seq=1;seq<=warmup+frames+10;++seq){
        const bool contextual=seq>warmup&&seq<=warmup+frames;
        const unsigned step=std::clamp(seq,warmup,warmup+frames)-warmup;
        const float progress=static_cast<float>(step)/frames;
        const float angle=side*.5f*progress;
        const Body sent{{3.f+side*progress,0.f,2.f+.4f*progress,1.f,0.f,std::sin(angle),0.f,std::cos(angle)}};
        const auto now=GetTickCount64();
        if(seq==warmup+1){
            f.Rows(true);
            Require(!f.Selected(),"the previous ordinary pose is retired when the action starts");
        }
        if(seq==warmup+branchFrame&&direction){
            f.SetAction(direction,directionLineage);
            Require(!f.Selected()&&mirror.MovesLocator(f.proof.action),"only the immediate local direction bridges the in-flight phase");
            melee::Move next{};
            Require(replay::Next(mirror.last,direction,next)&&
                    mirror.StartOrAdvance(f.scope.load(),now,next,mirror.pair,[&]{return std::optional{f.proof.action};},
                        [](const replay::Action&){return replay::Action{};},[&]{return now;})==replay::Result::AlreadyPlaying,
                    "the signed branch adopts its already-running native direction");
        }
        if(contextual){
            native.Start(mirror,f.proof.action,now);
            Require(owner::Mode(f.actor,now)==owner::RootMode::ContextualDodge,
                    "signed contextual player evasion must admit the owner world locator on observer startup and through the strike");
        }
        if(seq==warmup+frames+1){native.End();f.End();Require(!f.Selected(),"the old dodge target cannot survive native release");}
        const auto draw=f.DrawSigned(ownerIsGuest,seq,sent,now);
        if(!draw.locatorValid)continue; // TW needs two ordinary states to initialize its locator.
        const auto access=owner::Access(f.actor,now);
        Require(access.mode==(contextual?owner::RootMode::ContextualDodge:owner::RootMode::Ordinary),
                "switch the signed locator and animation independently on the same replica");
        const auto before=f.poseCalls;
        const auto actual=f.Place(draw.locator,access,now);
        Require(f.poseCalls==before+(contextual?0u:1u),"spine and equipment dispatch are held only during contextual playback");
        f.DrawGraph(contextual);
        if(contextual){
            ++during;
            if(std::abs(actual.v[0]-previous.v[0])>.001f)++moving;
            if(std::abs(actual.v[5]-previous.v[5])>.0005f)++turning;
            if(step==10||step==21||step==32)
                Require(std::abs(actual.v[0]-sent.v[0])<.13f,"interior dodge position follows the signed trajectory");
            if(step==frames)endPose=actual;
        }else if(seq>warmup+frames)++after;
        previous=actual;
    }
    Require(during==frames&&moving>=frames-5&&turning>=frames-5&&after==10,
            "native graph stays active while the remote body visibly moves and turns throughout the dodge");
    Require(std::abs(previous.v[0]-(3.f+side))<.02f&&std::abs(previous.v[0]-endPose.v[0])<.10f&&
            std::abs(previous.v[5]-std::sin(side*.5f))<.02f,
            "handback retains the final world transform without a late position or facing snap");
}

inline void Boundaries(){
    Fixture f;
    const auto now=GetTickCount64();
    const Id longEnough=now+30000;
    f.Rows(true);
    f.Start(longEnough);
    const auto mode=[&]{return owner::Mode(f.actor,GetTickCount64());};
    const auto contextual=owner::RootMode::ContextualDodge;
    const auto blocked=owner::RootMode::Blocked;
    const auto current=owner::Access(f.actor,now);
    Require(current.mode==contextual&&current.epoch,"native two-character contact requires exact actors and action");
    f.Place({{6,1,2},{0,0,0,1}},current,now);
    f.Rows(true,false);
    Require(mode()==contextual,"a real contextual action retains the locator during a solo native participant phase");
    f.Rows(true);
    const auto revoked=[&](const char* message){
        Require(mode()==blocked&&!f.Selected(),message);
        f.NativeWrite(Fixture::still);
        Require(f.Read(f.actor+0x100).v==Fixture::still.v,"an expired target cannot overwrite native motion");
    };
    Put(f.actor+0x100+offsetof(commit::Parent,handle),Id{76});revoked("contextual movement cannot detach a natively parented player");
    Put(f.actor+0x100+offsetof(commit::Parent,handle),Id{});
    Put(Address(f.enemy)+0x94,enemyGeneration+1);revoked("recycled opponent handle rejects a retained action");Put(Address(f.enemy)+0x94,enemyGeneration);
    Put(f.actor+0xc0,Id{94});revoked("reused player with a different actor ID rejects the target");Put(f.actor+0xc0,Id{93});
    Put(Address(f.action)+0x94,actionGeneration+1);revoked("recycled action generation rejects the target");Put(Address(f.action)+0x94,actionGeneration);
    Put(Address(f.action)+0xd18,Lineage{28,0,117});revoked("reused action address with another lineage rejects placement");Put(Address(f.action)+0xd18,rootLineage);
    Put(Address(f.resource)+0x58,18u);revoked("outdated local action-definition cache cannot authorize placement");Put(Address(f.resource)+0x58,17u);
    Put(Address(f.enemyRow)+0x1c0,f.physical.handle);revoked("a third participant prevents contextual authority");Put(Address(f.enemyRow)+0x1c0,f.enemyHandle);
    const auto player=Address(f.playerRow);
    Put(Address(f.action)+0x10e8,Address(f.enemyRow));Put(Address(f.action)+0x10f0,player);
    Require(mode()==contextual,"native participant order does not change ownership");
    Put(Address(f.action)+0x10f8,player);revoked("a duplicate participant cannot conceal another contact");Put(Address(f.action)+0x10f8,std::uintptr_t{});
    f.encounter=false;revoked("closed encounter drops pending movement");f.encounter=true;
    ++f.scope;revoked("the old scope does not control the new encounter");--f.scope;
    f.Start(now+79);players::dodgeUntil=longEnough;
    Require(owner::Mode(f.actor,now+78)==contextual&&owner::Mode(f.actor,now+79)==blocked,"proof expires at the exact time boundary");
    f.Start(longEnough);
    f.definition[0]=0x9d0b2edb8be2bb43ULL;
    revoked("a new native standing grab on the same actor pair immediately owns its root");
    f.SetAction(melee::DodgeBackCounter,{27,2,117});f.Start(longEnough);
    revoked("a counter remains native even if its broad contact lease is renewed");
    f.SetAction(melee::PlayerDodgeRoot,rootLineage);f.Start(longEnough);
    Require(mode()==contextual&&owner::Access(f.actor,now)!=current,"a new proof cannot resurrect an earlier action epoch");
    owner::Session(0);revoked("network session end invalidates the proof on the current actor");
    f.session=owner::Session(ticket);revoked("reused attempt after reconnect refuses the previous proof");
    f.proof.session=f.session;f.Start(longEnough);
    Require(mode()==contextual,"the same actors can start an independently confirmed new session");
    dodge::Clear();revoked("a witnessed attack or generic contact cannot borrow the broad dodge hold");
    f.End();f.Rows(true,false);
    Require(mode()==owner::RootMode::Ordinary,"ordinary targetless dodges retain ordinary source motion");
    f.Rows(true);Require(mode()==blocked,"ordinary paired grabs continue to use native root ownership");
}

inline void ProducerBoundaries(){
    Fixture f;NativeLease native(f,true);
    auto mirror=OpenMirror(f,23);
    f.Rows(true);
    const auto now=GetTickCount64();
    const auto mode=[&]{return owner::Mode(f.actor,now);};
    const auto contextual=owner::RootMode::ContextualDodge;
    const auto blocked=owner::RootMode::Blocked;
    native.Start(mirror,f.proof.action,now);
    Require(mode()==contextual,"the script mirror publishes a confirmed same-session dodge");
    replay::Action inPlace{f.proof.action.instance,melee::DodgeForwardLeft,directionLineage,actionGeneration};
    Require(mirror.MovesLocator(inPlace),"retail can start the next direction on the opening's original process");
    ++inPlace.generation;
    Require(!mirror.MovesLocator(inPlace),"a recycled process cannot pretend to advance the same local direction");
    inPlace.generation=actionGeneration;inPlace.lineage.step+=1;
    Require(!mirror.MovesLocator(inPlace),"an unobserved intermediate phase cannot be skipped");
    ++native.link.joinBoot;native.Start(mirror,f.proof.action,now);
    Require(mode()==blocked,"a valid native action on a different network boot cannot publish");
    --native.link.joinBoot;
    auto witnessed=mirror;witnessed.last.witnessedPair=true;
    native.Start(witnessed,f.proof.action,now);
    Require(players::Held(f.actor,now)&&mode()==blocked,"witnessed melee retains its existing native hold without borrowing the dodge locator");
    auto back=mirror.last;melee::Move counter{};
    Require(replay::Next(mirror.last,melee::DodgeBack,back)&&replay::Next(back,melee::DodgeBackCounter,counter),
            "use the native back-dodge and counter action chain");
    f.SetAction(counter.name,{rootLineage.id,2,rootLineage.context});
    mirror.last=counter;mirror.accepted=f.proof.action;native.Start(mirror,f.proof.action,now);
    Require(players::Held(f.actor,now)&&mode()==blocked,"confirmed back counter plays natively on both participants");
    f.DrawGraph(true);
}

inline locator::detail::BoundFrame* __fastcall GrabDuringConstructor(locator::detail::BoundFrame* frame,const Body* pose,
                                                                      const locator::detail::Parent* parent){
    auto* result=tw_player_locator_tests::MakeFrame(frame,pose,parent);
    Fixture::active->definition[0]=0x9d0b2edb8be2bb43ULL;
    return result;
}
inline void TransitionDuringSet(){
    Fixture f;NativeLease native(f,true);
    auto mirror=OpenMirror(f,19);
    f.Rows(true);
    native.Start(mirror,f.proof.action,GetTickCount64());
    const auto access=owner::Access(f.actor,GetTickCount64());
    Require(access.mode==owner::RootMode::ContextualDodge,"current native dodge owns the locator before frame construction");
    const auto prior=f.Read(f.actor+0x100);
    Body desired=prior;desired.v[0]+=2.f;
    f.setTrace.expected=desired;
    const locator::detail::Receiver current{f.image.base,f.actor,f.physical.handle,f.replica.handle};
    auto calls=tw_player_locator_tests::mock;calls.frame=&GrabDuringConstructor;
    const auto admitted=[&]{return owner::Access(f.actor,GetTickCount64())==access;};
    Require(!locator::detail::ApplyTo(f.actor,desired,calls,current,admitted)&&
            f.setTrace.good&&f.setTrace.step==2&&f.Read(f.actor+0x100).v==prior.v&&
            owner::Mode(f.actor,GetTickCount64())==owner::RootMode::Blocked,
            "a new grab inside stock frame construction cannot receive the retired dodge's SET or finish callback");
}

inline void SignedDirection(bool sourceIsHost,Id direction){
    Fixture f;NativeLease native(f,!sourceIsHost);
    SignedMoves(native.link,f.scope.load(),sourceIsHost,[&](const auto& exchange,const auto& out){
        const auto now=GetTickCount64(),scope=f.scope.load();
        const auto root=exchange(Opening(0));
        auto mirror=OpenMirror(f,static_cast<unsigned>(root.episode));
        f.Rows(true);
        melee::Move next{};
        Require(replay::Next(root,direction,next),"retail alternate direction can extend the accepted root");
        const auto received=exchange(next);
        Require(received.name==direction&&received.phase.index==1&&received.phase.root==melee::PlayerDodgeRoot&&
                received.phase.previous==melee::PlayerDodgeRoot&&out.wireAcknowledged==2,"signed branch retains its original name and predecessor");
        f.SetAction(direction,directionLineage);
        Require(mirror.StartOrAdvance(scope,now,received,mirror.pair,[&]{return std::optional{f.proof.action};},
                    [](const replay::Action&){return replay::Action{};},[&]{return now;})==replay::Result::AlreadyPlaying,
                "receiver adopts the stock-selected alternate direction");
        native.Start(mirror,f.proof.action,now);
        Require(owner::Mode(f.actor,now)==owner::RootMode::ContextualDodge,"alternate signed dodge direction carries its own locator");
        melee::Move forbidden{};
        Require(!replay::Next(received,melee::DodgeBackCounter,forbidden),"alternate directions cannot open the restricted back counter");
    });
}

// Run the same regression header against the older published signature too.
template<class Mirror,class... Args>
replay::Result WitnessedPhase(Mirror& mirror,Args&&... args){
    if constexpr(requires{mirror.PlayerMelee(std::forward<Args>(args)...,&dodge::Clear);})
        return mirror.PlayerMelee(std::forward<Args>(args)...,&dodge::Clear);
    else return mirror.PlayerMelee(std::forward<Args>(args)...);
}
inline void WitnessedOwnershipBoundaries(){
    Fixture f;NativeLease native(f,true);replay::Mirror mirror;
    const auto now=GetTickCount64(),scope=f.scope.load();
    auto open=Opening(57);open.witnessedPair=true;open.name=0x0b08f2e35113aa34ULL;
    f.SetAction(open.name,rootLineage);
    const replay::Pair pair{{},enemyId,f.proof.player,f.proof.enemy,f.actor,Address(f.enemy)};
    const auto read=[&]{return std::optional{f.proof.action};};
    const auto paired=[](const replay::Action&){return true;};
    const auto submit=[&](const replay::Action&){return standalone::victim_roots::Submission{f.proof.action,false};};
    const auto at=[&]{return now;};
    Require(mirror.PlayerMelee(scope,now,open,pair,read,[]{return replay::Occupancy::Ready;},paired,submit,at)==replay::Result::Started,
            "the native evasion was submitted against the authenticated player and enemy");
    f.Rows(true,false);native.Start(mirror,f.proof.action,now);
    Require(owner::Mode(f.actor,now)==owner::RootMode::Blocked,"a signed evasion cannot start placing from an unpaired player row");
    f.Rows(true);native.Start(mirror,f.proof.action,now);
    const auto access=owner::Access(f.actor,now);
    Require(access.mode==owner::RootMode::ContextualDodge,"both currently enrolled actors confirm the witnessed opening");
    const move::Locator pose{{4.f,0.f,2.f},{0.f,0.f,0.f,1.f}};
    f.Place(pose,access,now);f.Rows(true,false);
    Require(!f.Selected()&&owner::Mode(f.actor,now)==owner::RootMode::Blocked,"detaching just the enemy immediately invalidates the measured target");
    native.Start(mirror,f.proof.action,now);f.Rows(true);
    Require(owner::Mode(f.actor,now)==owner::RootMode::Blocked,"a player-only refresh cannot leave a stale proof available");
    native.Start(mirror,f.proof.action,now);f.Place(pose,owner::Access(f.actor,now),now);
    auto strike=open;strike.name=0x81a34d755887b6a1ULL;strike.phase={open.name,open.name,1};
    const auto waiting=[&]{
        Require(!f.Selected(),"the signed non-dodge successor revokes the prior target before checking native readiness");
        return replay::Occupancy::Unknown;
    };
    const auto dispatch=[&](const melee::Move& next,const replay::Pair& actors){
        return WitnessedPhase(mirror,scope,now,next,actors,read,waiting,paired,submit,at);
    };
    auto wrong=strike;wrong.phase.index=2;
    Require(dispatch(wrong,pair)==replay::Result::Ignore&&f.Selected(),"a skipped signed phase cannot revoke the real evasion");
    wrong=strike;++wrong.hostId;
    Require(dispatch(wrong,pair)==replay::Result::Ignore&&f.Selected(),"another registered enemy cannot revoke the real evasion");
    wrong=strike;wrong.name=UINT64_MAX;
    Require(dispatch(wrong,pair)==replay::Result::Ignore&&f.Selected(),"an unrecognized action cannot revoke the real evasion");
    auto wrongPair=pair;wrongPair.defender=f.proof.player;
    Require(dispatch(strike,wrongPair)==replay::Result::Ignore&&f.Selected(),"an unrelated physical pairing cannot revoke the real evasion");
    Require(dispatch(strike,pair)==replay::Result::Wait&&!f.Selected(),"the ordered successor owns the boundary even if the game must wait");
    native.Start(mirror,f.proof.action,now);
    Require(owner::Mode(f.actor,now)==owner::RootMode::Blocked,"the earlier evasion can no longer renew during the native transition");
}

inline void Run(){
    Trajectory(true,19,0);
    Trajectory(true,23,melee::DodgeForwardLeft);
    Trajectory(false,11,melee::DodgeForwardLeft);
    // The r86 guest performed two left dodges and one opening with no confirmed direction.
    // Both PCs recorded each. Use the observer's elapsed interval at a modeled 16 ms cadence.
    Trajectory(true,7,melee::DodgeLeft,42,2);
    Trajectory(true,14,0,32);
    Trajectory(true,22,melee::DodgeLeft,42,2);
    // Actual r93 owner names and durations. Independent signed inputs drive
    // a known world trajectory; the capture did not timestamp the sampled poses.
    struct Recorded {unsigned episode,ownerMs;Id move;};
    constexpr Recorded jackson[]{
        {1,344,0x0b08f2e35113aa34ULL},{3,1156,0x63f0335b7dbeb74eULL},
        {5,1172,0x0b08f0e35113a6ceULL},{7,672,0x5f57dc4285effaffULL},
        {9,656,0x5b0bd186475dce0fULL},{11,1156,0xec497df42bf502cbULL},
        {13,1140,0x63f0325b7dbeb59bULL},{15,1157,0x0b08f5e35113af4dULL},
        {17,1172,0x27f5bf3716c94fe4ULL},{19,375,0x0b08f2e35113aa34ULL}
    };
    for(bool guest:{true,false}){
        for(const auto& dodge:jackson)Trajectory(guest,dodge.episode,0,(dodge.ownerMs+15)/16,0,dodge.move);
        Trajectory(guest,21,0,45,0,0x08867c31789fdc70ULL); // recorded two-handed contextual evasion family
    }
    WitnessedOwnershipBoundaries();
    Boundaries();
    ProducerBoundaries();
    TransitionDuringSet();
    for(bool host:{false,true}){
        SignedDirection(host,0xafb6d57cfa7b9f27ULL); // player-dodge-back-rt-a-open-combat
        SignedDirection(host,0xb6502d1abd926c38ULL); // player-dodge-right-lt-a-open-combat
    }
}
} // namespace contextual_dodge_motion_tests
