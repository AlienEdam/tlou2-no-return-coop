#pragma once
#include "../src/player_shot_surface.hpp"
#include "../src/enemy_wound_native.hpp"
#include "../src/host_audio.hpp"
#include "../src/clicker_reaction_wire.hpp"
#include "../src/clicker_wound_playback.hpp"
#include "enemy_wound_delivery.hpp"
#include "enemy_wound_surface.hpp"
#include "wound_contacts.hpp"
#include "wound_authority.hpp"
#include "firearm_accounting.hpp"
#include <cstdio>

namespace r267_wound_tests {
using namespace standalone;
namespace render=enemy_wound_surface;
namespace blood=enemy_wound_blood;
namespace net=enemy_wounds;
namespace reaction=clicker_reaction;
namespace fx=tests_r262_enemy_wound_surface;
namespace box=r262_enemy_wound_delivery_tests;
using Id=std::uint64_t;
using Ptr=std::uintptr_t;
inline void Require(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
inline constexpr Id Beretta=0x226cdcf298320a8cULL;

inline void Material(bool host){
    const auto saved=render::installed.exchange(1);
    fx::Actor mine(3,31),partner(4,41),target(5,51),unrelated(3,61);
    const auto body=[](fx::Actor& a){return r15_audio::identity::BodyOf(fx::Address(a.data));};
    using Handle=player_shot_surface::NativeHandle;
    const auto handle=[](fx::Actor& a,std::array<Ptr,2>& slot){
        auto b=r15_audio::identity::BodyOf(fx::Address(a.data));slot[1]=fx::Address(a.data);return Handle{fx::Address(slot),b.generation,0};};
    std::array<Ptr,2> participant{},opposite{},struck{},other{};
    const auto who=handle(mine,participant),npc=handle(target,struck),peer=handle(partner,opposite),third=handle(unrelated,other);
    player_shots::Context room{};constexpr Id now=6500;
    room.link={101,102,5,7,now,true,host,true};room.place={39,40,5};room.scene=native_join::Scene::Encounter;
    room.rules=9;room.localLook=71;room.remoteLook=81;room.peerIncarnation=10;
    auto& shots=player_shots::channel;shots.SetContext(room,now);shots.SetBodies({body(mine),body(partner)},now);
    player_shot_surface::NativeHit hit{};hit.shooter=who;hit.victim=npc;hit.weapon=Beretta;
    const Id material=blood::Sid("infected-flesh");
    auto read=[&]{return player_shot_surface::Flesh(fx::Address(hit),material,false,now);};
    Require(!r15_audio::identity::Handle(fx::Address(hit)),"r266 drops a relationship handle aliasing the physical shooter");
    auto s=read();Require(s.shooter==fx::Address(mine.data)&&s.victim==fx::Address(target.data)&&!s.peer,"physical shot binds two aliases to exact current bodies");
    hit.shooter=peer;s=read();Require(s.peer&&s.shooter==fx::Address(partner.data),"reconstructed observer shot cannot be authored as physical fire");
    hit.shooter=third;Require(!read().shooter,"third-party fire stays stock");
    hit.shooter=who;hit.victim=peer;Require(!read().shooter,"partner hit cannot create NPC blood");
    hit.victim={};Require(!read().shooter,"wall/miss without an actor cannot become flesh");
    hit.target=npc;Require(read().victim==fx::Address(target.data),"stock alternate material target identifies the same body");
    hit.victim=npc;++hit.victim.generation;Require(!read().shooter,"stale primary victim cannot be replaced by an unrelated alternate");
    hit.victim={};
    ++hit.target.generation;Require(!read().shooter,"recycled victim slot cannot be used");
    hit.target=npc;hit.weapon=0;Require(!read().shooter,"non-firearm contact stays stock");
    hit.weapon=Beretta;hit.suppress=1;Require(!read().shooter,"suppressed material branch stays stock");
    shots.SetContext({},now);render::installed.store(saved);
}
inline void Pose(){
    native_join::Body p{{400.808807f,3.130448f,236.623749f,2.f,0,0,0,1}};
    Require(!native_join::ValidBody(p)&&enemy_wound_actor::CanonicalPose(p)&&p.v[0]==400.808807f&&p.v[3]==1.f,
            "stock parent-composed pose carries metric XYZ plus an accumulator of two");
    p.v[4]=2;Require(!enemy_wound_actor::CanonicalPose(p),"invalid rotation fails");
    p.v[4]=0;p.v[0]=(std::numeric_limits<float>::infinity)();Require(!enemy_wound_actor::CanonicalPose(p),"invalid coordinates fail");
    p.v[0]=0;p.v[3]=(std::numeric_limits<float>::quiet_NaN)();Require(!enemy_wound_actor::CanonicalPose(p),"invalid accumulator fails");
}
inline Ptr __fastcall LookupAsset(Id,Id){return 200;}
inline Ptr __fastcall UnattributedSelect(Ptr out,Ptr,Ptr){
    Require(!enemy_wound_native::observing.Get()&&!render::Current(),"foreign stock selector inherited an outer donor");
    enemy_wound_native::LookupHook(201,202);return out;
}
inline void WINAPI UnrelatedFiber(void* caller){
    auto& ok=*static_cast<std::pair<void*,bool>*>(caller);
    ok.second=!render::Current()&&!enemy_wound_native::observing.Get()&&!enemy_wound_native::receiving.Get()&&!reaction::observing.Get();
    {render::OwnerScope different(291,292,Beretta);enemy_wound_native::Peer incoming{};
     enemy_wound_native::Scope remote(enemy_wound_native::receiving,&incoming);
     enemy_wound_native::LookupHook(301,302);
     enemy_wound_native::Owner independent{};enemy_wound_native::Scope local(enemy_wound_native::observing,&independent);
     enemy_wound_native::LookupHook(401,402);
     ok.second&=render::Current()&&render::Current()->shooter==291&&independent.count==1&&independent.names[0].name==401&&
                enemy_wound_native::receiving.Get()==&incoming;}
    SwitchToFiber(ok.first);
}
inline void ContactFiber(){
    const bool converted=!IsThreadAFiber();
    auto* mainFiber=converted?ConvertThreadToFiber(nullptr):GetCurrentFiber();
    std::pair<void*,bool> check{mainFiber,false};auto* other=CreateFiber(0,UnrelatedFiber,&check);
    Require(mainFiber&&other,"test fibers are available");
    auto lookup=enemy_wound_native::lookupOriginal;auto select=enemy_wound_native::selectOriginal;
    enemy_wound_native::lookupOriginal=LookupAsset;enemy_wound_native::selectOriginal=UnattributedSelect;
    {render::OwnerScope physical(81,82,Beretta);enemy_wound_native::Owner shot{};
     enemy_wound_native::Scope donor(enemy_wound_native::observing,&shot);reaction::Sample s{};reaction::observing.Set(&s);
     enemy_wound_native::LookupHook(101,102);
     Require(enemy_wound_native::SelectHook(37,0,0)==37&&shot.count==1,"nested stock selector cannot append to a different single shot");
     {render::OwnerScope unknown(0,0,0);Require(!render::Current(),"nested unknown source masks the physical gun");}
     SwitchToFiber(other);
     Require(check.second&&render::Current()&&render::Current()->shooter==81&&enemy_wound_native::observing.Get()==&shot&&
             shot.count==1&&shot.names[0].name==101&&!enemy_wound_native::receiving.Get()&&reaction::observing.Get()==&s,
             "the selector cannot acquire resources looked up by another fiber or an incoming visual");
     reaction::observing.Set(nullptr);}
    enemy_wound_native::selectOriginal=select;enemy_wound_native::lookupOriginal=lookup;
    DeleteFiber(other);if(converted)ConvertFiberToThread();
    Require(!render::Current(),"completed attack cannot own a later ambient world effect");
}
inline Ptr expectedNpc{},expectedShooter{};
inline std::uint8_t __fastcall OrdinaryResponse(void*,void* victim){
    const auto* physical=render::Current();
    Require(physical&&physical->shooter==expectedShooter&&physical->victim==expectedNpc&&physical->weapon==Beretta&&
            physical->victim==reinterpret_cast<Ptr>(victim)&&!physical->peer,"ordinary NPC response emitted outside damage/gore selection has the exact gun owner");
    return 29;
}
inline void ResponsePaths(){
    struct Body {
        alignas(16) std::array<std::byte,0x800> data{};std::array<Ptr,2> canonical{},alias{};
        Body(Id id,unsigned gen){const auto at=fx::Address(data);canonical[1]=alias[1]=at;
            fx::Store(at+0x80,fx::Address(canonical));fx::Store(at+0x94,gen);fx::Store(at+0xc0,id);}
    } shooter{31,5},victim{41,7};
    const auto player=guest_combat::Identify(fx::Address(shooter.data)),target=guest_combat::Identify(fx::Address(victim.data));
    expectedNpc=fx::Address(victim.data);expectedShooter=fx::Address(shooter.data);
    constexpr Ptr image=0x140000000ULL;
    alignas(16) std::array<std::byte,0x70> hp{};const auto component=fx::Address(hp);
    fx::Store(component,image+guest_combat::HealthVtable);fx::Store(component+0x40,90);fx::Store(component+0x4c,120);
    fx::Store(expectedNpc+0x610,component);
    alignas(16) std::array<std::byte,0xc00> event{};const auto at=fx::Address(event);
    fx::Store(at,image+guest_combat::HitEvent);fx::Store(at+8,player.handle);fx::Store(at+0x20,Beretta);fx::Store(at+0x40,17.f);
    const native_join::native::Handle alias{fx::Address(shooter.alias),5,0};
    r15_host_audio::Proof proof{};
    auto lookup=[](guest_combat::Actor p,guest_combat::Actor v,Id){r15_host_audio::Action a{};a.player=p;a.victim=v;return a;};
    auto valid=[&](const r15_host_audio::Action& a,Id,bool){return a.player==player&&a.victim==target;};
    r15_host_audio::Event(proof,at,expectedNpc,5000,image,alias,false,lookup,valid);
    Require(proof.watch.component==component&&proof.reaction.body==expectedNpc&&proof.cause==hits::Cause::MeasuredBullet,
            "P1 actual stock damage hook binds unlike seat and attack slots and observes ordinary firearms");
    r15_host_audio::contactWatch.Set(proof.parent);r15_host_audio::End(proof.watch);
    guest_combat::EffectiveContact p2{};p2.victim=expectedNpc;p2.local=player;p2.copy.actor=target;p2.component=component;
    p2.measuredCause=hits::Cause::MeasuredBullet;p2.weapon=Beretta;p2.ObserveFirearm();
    Require(guest_combat::WithEffective(&p2,OrdinaryResponse,event.data(),victim.data.data())==29&&!render::Current(),
            "P2 ordinary body hit retains stock return and releases its emission witness");
    p2.projectile=true;Require(!p2.FirearmSource().shooter,"unowned projectile cannot lend the physical shooter's gun");
    int remaining{};std::memcpy(&remaining,hp.data()+0x40,sizeof remaining);Require(remaining==90,"cosmetic observation does not debit health");
}
inline void LossOfPresence(){
    Id now=20000;auto host=box::Room(true,now),guest=box::Room(false,now);
    auto a=std::make_unique<net::Channel>(),b=std::make_unique<net::Channel>();
    a->Set(host,now);b->Set(guest,now);box::Pair(*a,*b,now);
    const auto f=fx::Spray();const auto scope=net::Scope(host.link);
    const Id serial=a->Queue(scope,box::A,f,now+1,7);Require(serial!=0,"queued original blood effect");
    auto gap=host;gap.bodies={};a->Set(gap,now+2);
    Require(!a->Epoch()&&!a->Supports(net::Feature::Blood,now+2)&&box::Take(*a,now+2).empty(),"no cosmetic work during missing body evidence");
    a->Set(host,now+3);Require(a->Supports(net::Feature::Blood,now+3),"same signed pair retains negotiation across one missed body sample");
    auto packets=box::Take(*a,now+3);box::Deliver(*b,packets,now+4);box::Deliver(*b,packets,now+5);
    unsigned visits=0;b->Drain(now+5,[&](const net::Header& h,const net::Outcome& o,Id,std::uint32_t&){
        ++visits;Require(h.serial==serial&&std::get<blood::Fields>(o)==f,"same spray and target survive the observation gap");return net::Decision::Presented;});
    Require(visits==1,"retransmission produces one native presentation");
    const auto wall=fx::Wall();Require(a->Queue(scope,box::A,wall,now+6)!=0,"old body has an unsent wall stamp");
    a->Set(gap,now+7);++host.bodies[0];a->Set(host,now+8);
    Require(!a->Supports(net::Feature::Blood,now+8)&&!a->Epoch(),"changed body cannot resume old effects");
    Require(a->Json().find("\"helloReceived\":0")==std::string::npos,"negotiation history survives room teardown");
}
struct Layer {
    Id target{},symbol{};mutable unsigned played{};float stock{};
    std::optional<float> CurrentPhase(Id t,Id s)const{Require(t==target&&s==symbol,"observer queried another body/clip");return stock;}
    float Seconds(Id,Id)const{return .75f;}
    template<class May> bool PlayLayer(Id t,Id s,std::nullptr_t,float phase,float,May may)const{
        Require(t==target&&s==symbol&&phase>.16f&&phase<.3f&&may(),"only timed source clip reaches visible body");
        ++played;return true;
    }
    void Fade(Id,Id,float)const{}
};
inline void Reaction(bool host,bool head,bool alreadyPlaying){
    const hits::Scope scope{101,102,5,7};const reaction::Key k{scope,{7711,2,45,55},head?5ULL:6ULL,host};
    const Id clip=encounter_start::Sid(head?"inf-hr-add-left":"inf-hr-add-right");
    const auto fresh=[&]{return std::make_unique<reaction::Ledger>();};
    auto donor=fresh(),observer=fresh();
    reaction::Sample sample{700,710,720,clip,1000,3,1,true,true};
    sample.impactLocal=head?std::array<float,3>{.02f,1.64f,.09f}:std::array<float,3>{.31f,.66f,.1f};
    donor->Wound(k,host,91,7,700,sample,head?1:4,1001,true,true);
    donor->Evaluate(scope,1015,12,[](const auto&,bool&){return std::optional<float>{.16f};});
    encounter_join::Digest secret{};secret[0]=7;unsigned sent{};
    donor->Pending(scope,1015,[&](const reaction::Key& key,const reaction::Witness& w){
        ++sent;const auto pkt=reaction::Encode(secret,key,w);
        Require(pkt[3]=='3'&&!w.fromLayer&&w.symbol==clip&&w.hasImpact&&w.impactLocal==sample.impactLocal,
                "selected physical descriptor keeps its observed side and impact without a clicker guess");
        reaction::Key received;reaction::Witness actual;
        Require(reaction::Decode(secret,pkt,received,actual)&&actual.firearmWitness&&received==k,"new firearm witness is signed for correct seat and victim");
        auto altered=pkt;altered[95]^=1;Require(!reaction::Decode(secret,altered,received,actual),"tampered witness rejected");
        observer->Peer(received,w,1016);observer->Peer(received,w,1017);return true;
    },host);
    Require(sent==1,"shot produced one location-specific evaluated witness");
    observer->Wound(k,!host,92,9,800,{},UINT32_MAX,1018,true,true);
    observer->Settled(k,false);
    Require(!observer->CanStart(k,clip,9),"a melee receipt cannot authorize a firearm witness");
    observer->Settled(k,true);Layer game{host?45ULL:55ULL,clip,0,alreadyPlaying?.24f:0.f};
    unsigned offers{};auto present=[&](Id time){
        observer->Present(scope,time,[&](const reaction::Row& row){
            ++offers;return reaction::PresentLayer(row,game.target,time,3.f,game,[]{return true;},
                    []{return reaction::ControlRead{reaction::Control::Free};},[&]{return observer->CanStart(k,clip,9);},[]{return 32;});});};
    observer->Present({888,102,5,7},1022,[&](const reaction::Row& row){++offers;return row.playback;});
    Require(!offers&&!observer->CanStart(k,clip,10),"different room and recycled body cannot animate");
    observer->Settled(k,true);
    present(1022);present(1023);
    Require(offers==2&&game.played==(alreadyPlaying?0u:1u),"an already visible reaction or duplicate is never started again");
    auto none=fresh();none->Wound(k,host,91,7,700,sample,0,1010,false,true);
    unsigned terminal{};none->Pending(scope,1023,[&](const auto&,const auto&){++terminal;return true;},host);
    Require(!terminal,"terminal damage cannot publish a living-body reaction");
    auto absent=fresh();sample.committed=false;absent->Wound(k,host,91,7,700,sample,1,1010,true,true);
    absent->Evaluate(scope,1024,38,[](const auto&,bool&){return std::optional<float>{.1f};},
        [](const auto&,auto&,Id,Id){throw std::runtime_error("non-clicker was searched for a clicker stun");});
}
inline void Run(){
    r267_wound_contact_tests::Run();
    r267_wound_authority_tests::Run();
    r267_firearm_accounting_tests::Run();
    Material(true);Material(false);Pose();ContactFiber();ResponsePaths();LossOfPresence();
    for(const bool host:{false,true})for(const bool head:{false,true})for(const bool stock:{false,true})Reaction(host,head,stock);
    std::puts("PASS r267 bilateral attributed blood, scoped signed recovery, and actual shot-location reaction playback");
}
}
