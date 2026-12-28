#include <winsock2.h>
#include <windows.h>
#include <fcntl.h>
#include <io.h>
#include <iostream>
#include <limits>
#include <vector>
#include "../src/lib/run-join/encounter-join/join_net.hpp"
#include "../src/lib/enemy/wire.hpp"
#include "../src/player_shot_events.hpp"
#include "player_shot_visual.hpp"
#include "player_shot_sound.hpp"
#include "player_shot_muzzle.hpp"
#include "player_throw_launch_samples.hpp"
#include "player_throw_native.hpp"
#include "player_throw_impact.hpp"
#include "player_throw_arrow.hpp"
#include "enemy_detail.hpp"
#include "player_throw_mine.hpp"
#include "player_fire_flame.hpp"
#include "player_shot_surface.hpp"
#include "player_shot_pressure.hpp"
#include "player_fire_twelve_weeks.hpp"

namespace shot_test {
using namespace standalone::player_shots;
using Data=std::vector<std::uint8_t>;
constexpr Id Start=1200,HostLook=0x57e7ad8e62d36813ULL,GuestLook=0xb24049aeb2888ba3ULL;
constexpr Id Beretta=0xf5363301a2ac71a0ULL,Suppressed=0x4dde5999c20a9af1ULL;
static void Check(bool value,const char* description){if(!value)throw std::runtime_error(description);}
static Context At(bool host,bool hub=false){
    Context c;c.link={41,94,0,0,Start,true,host,true};
    c.scene=hub?native_join::Scene::Hub:native_join::Scene::Encounter;
    c.place={0x39ac2,0x125bb,hub?0u:12u};c.rules=172;c.board[3]=49;
    c.localLook=host?HostLook:GuestLook;c.remoteLook=host?GuestLook:HostLook;
    return c;
}
struct Endpoint{
    Channel ch;
    encounter_join::Digest key{};
    nr_enemy::Signer signer;
    bool host,hub;
    BodyPair bodies{{11,19,2},{23,49,3}};
    explicit Endpoint(bool isHost,bool isHub=false):signer(TestKey()),host(isHost),hub(isHub){Bind(Start);}
    static encounter_join::Digest TestKey(){encounter_join::Digest k{};k[3]=64;k[29]=199;return k;}
    void Bind(Id now,Id peerIncarnation=1){
        auto c=At(host,hub);c.link.at=now;c.peerIncarnation=peerIncarnation;ch.SetContext(c,now);ch.SetBodies(bodies,now);
    }
    std::vector<Data> Send(Id time){
        std::vector<Data> wire;
        ch.Send(time,[this](Span data){return signer.Mac(data);},[&](Span data){
            Check(data.size()>=8&&data.size()==PayloadSize(static_cast<Kind>(data[4]))+32u,"wire size for effect");
            wire.emplace_back(data.begin(),data.end());return true;
        });
        return wire;
    }
    bool Rx(const Data& packet,Id t){
        return ch.Receive(packet,t,[this](Span bytes,Span tag){const auto mac=signer.Mac(bytes);return std::equal(mac.begin(),mac.end(),tag.begin(),tag.end());});
    }
};
static std::array<Event,4> Shots(bool host){
    Event sound;sound.kind=Kind::Sound;sound.cue=host?Beretta:Suppressed;sound.origin=2;
    sound.start=host?Vec{1070.25f,4.5f,206.5f}:Vec{-24.f,17.5f,4.f};
    Event travel;travel.kind=Kind::Trail;travel.cue=0x2ed43226bbbb92caULL;travel.start=sound.start;
    travel.direction=host?Vec{0,0,-20}:Vec{12,0,16};travel.distance=host?23.25f:8.5f;travel.style=2;travel.particles=1;
    auto rapid=sound;rapid.start[0]+=.25f;
    Event muzzle;muzzle.kind=Kind::Muzzle;muzzle.start=sound.start;
    muzzle.joint=0x226cdcf298320a8cULL;
    muzzle.cue=host?0x99894320c022bfb8ULL:0xe692c681e563b2f9ULL;
    muzzle.rotation=host?std::array<float,4>{0,1,0,0}:std::array<float,4>{0,.6f,0,.8f};
    return {sound,travel,rapid,muzzle};
}
static std::vector<Data> Outgoing(Endpoint& sender){
    const auto c=sender.ch.Current(Start);for(const auto& e:Shots(sender.host))Check(sender.ch.Publish(c,e,Start),"local signed shot");
    auto first=sender.Send(Start);Check(first.size()==4,"each owner emission has its own serial");
    Check(sender.Send(Start+35).empty(),"no early resend");
    auto again=sender.Send(Start+50);Check(again.size()==4,"timed retries");
    // Lose the initial sound. Reorder the trail and retry the sound and visuals.
    return {first[1],first[2],again[0],first[3],again[1],again[2],again[3]};
}
static void Observe(Endpoint& observer,const std::vector<Data>& wire){
    unsigned accepted{};for(const auto& d:wire)if(observer.Rx(d,Start+70))++accepted;
    Check(accepted==4,"out-of-order authentic events accepted once");
    std::vector<Event> played;
    observer.ch.Present(Start+70,[&](const Event& e,const BodyPair& bodies,SoundAttempt& attempt){
        Check(bodies==observer.bodies&&!attempt.entry,"first draw bound to local partner");
        if(e.kind==Kind::Sound){attempt.entry=0x701;attempt.generation=2;return Presentation::Pending;}
        played.push_back(e);return Presentation::Played;
    });
    observer.ch.Present(Start+95,[&](const Event& e,const BodyPair&,SoundAttempt& pending){
        Check(e.kind==Kind::Sound&&pending.entry==0x701&&pending.generation==2,"pending bank retains its original process");
        played.push_back(e);return Presentation::Played;
    });
    const auto expected=Shots(!observer.host);
    Check(played.size()==4&&played[0]==expected[1]&&played[1]==expected[3]&&
          played[2]==expected[2]&&played[3]==expected[0],
          "captured ray, distance, muzzle transform, particle and selected pistol sound survive in the opposite role");
    observer.ch.Present(Start+126,[](const Event&,const BodyPair&,SoundAttempt&)->Presentation{throw std::runtime_error("duplicate presentation");});
}
static std::array<Event,2> Bottle(bool host){
    Event release;release.kind=Kind::Throw;release.cue=MolotovItem;release.objectId=41;
    const auto& sample=host?throw_launch_samples::Host:throw_launch_samples::Guest;
    release.start=sample.origin;
    release.direction=sample.velocity;
    release.destination=release.start;release.destination[2]+=28;
    release.rotation={0,.6f,0,.8f};
    Event burst;burst.kind=Kind::ThrowEnd;burst.cue=MolotovItem;burst.objectId=release.objectId;
    burst.start=release.start;burst.start[2]+=9.25f;burst.rotation={.6f,0,0,.8f};
    burst.origin=3;burst.destination=burst.start;burst.destination[1]-=.1f;
    burst.surfaceRotation={0,0,0,1};burst.direction={.12f,.94f,.3f};burst.distance=1.f;
    return {release,burst};
}
static std::vector<Data> ThrowPackets(Endpoint& sender){
    const auto pair=Bottle(sender.host);const auto ctx=sender.ch.Current(Start);
    Check(sender.ch.Publish(ctx,pair[0],Start),"physical bottle release accepted");
    const auto release=sender.Send(Start);Check(release.size()==1,"one release datagram");
    // Discard the initial release and deliver its retry after the collision.
    sender.Bind(Start+140);
    Check(sender.ch.Publish(sender.ch.Current(Start+140),pair[1],Start+140),"owner collision accepted");
    const auto impact=sender.Send(Start+140);Check(impact.size()==2,"release retry and new impact sent");
    const auto retries=sender.Send(Start+220);Check(retries.size()==2,"both stages retried during flight");
    return {impact[1],impact[0],retries[0],retries[1]};
}
static void ObserveThrow(Endpoint& receiver,const std::vector<Data>& wire){
    const auto pair=Bottle(!receiver.host);
    unsigned accepted{},launches{},impacts{};bool flight{};
    for(const auto& msg:wire)if(receiver.Rx(msg,Start+225))++accepted;
    Check(accepted==2,"one signed release and one signed impact survive reordering and retries");
    auto apply=[&](const Event& e,const BodyPair& bodies,SoundAttempt& attempt){
        Check(bodies==receiver.bodies,"partner bottle belongs to the paired player");
        if(e.kind==Kind::ThrowEnd){
            Check(e==pair[1],"retain owner's physical impact and surface orientation");
            if(!flight)return Presentation::Pending;
            ++impacts;flight=false;return Presentation::Played;
        }
        Check(e==pair[0],"retain owner's actual origin, orientation, destination and velocity");
        if(!attempt.entry){
            attempt.entry=0x2a8;attempt.generation=3;++launches;return Presentation::Pending;
        }
        Check(attempt.entry==0x2a8&&attempt.generation==3,"reuse the first bottle while physics becomes ready");
        flight=true;return Presentation::Played;
    };
    for(unsigned t:{225,250,275,300})receiver.ch.Present(Start+t,apply);
    Check(launches==1&&impacts==1&&!flight,"one visible bottle and one terminal stage after reordering");
}
static Event WallHit(bool indexed=true){
    Event hit;hit.kind=Kind::Surface;hit.cue=0x7226f312cd1575ecULL;hit.joint=0x226cdcf298320a8cULL;
    hit.start={10,2,5};hit.destination=hit.start;hit.direction={0,0,-1};hit.rotation={0,0,0,1};
    hit.style=1;hit.surface.travel={0,0,1};hit.surface.face={1,1,1,1};
    hit.surface.uv={-1,-1};hit.surface.lanes={1,0,1,0};hit.surface.outputs=1;
    if(indexed)hit.surface.decal={0x3fc8f10ea9848089ULL,1.f,{10,2,5,1},{0,0,0,1}};
    else{
        hit.cue=0xe9fca1c2604a18eeULL;
        hit.origin=1;hit.surface.outputs=6;hit.surface.tableHash=0x824980ddce6751c2ULL;
        hit.surface.selected=Id{1}<<40;
    }
    return hit;
}
static std::vector<Event> ExtraEffects(bool host){
    const auto pair=Bottle(host);std::vector<Event> events;
    Event fire;fire.kind=Kind::Fire;fire.cue=0x226cdcf298320a8cULL;fire.origin=15u;fire.style=host?1u:3u;
    fire.start=pair[0].start;fire.destination=pair[0].destination;fire.rotation=pair[0].rotation;fire.direction={0,0,10};
    events.push_back(fire);
    Id number=53;
    for(const auto item:{MolotovItem,PipeBombItem,StunBombItem,SmokeBombItem}){
        auto launch=pair[0];launch.cue=item;launch.objectId=++number;events.push_back(launch);
        Event track;track.kind=Kind::ThrowTrack;track.cue=item;track.objectId=number;track.start=launch.start;track.start[2]+=1.1f;
        track.direction=launch.direction;events.push_back(track);
        auto end=pair[1];end.objectId=number;end.cue=item;events.push_back(end);
    }
    Event mine;mine.kind=Kind::MinePlace;mine.cue=TrapMineItem;mine.objectId=++number;mine.start={12.f,1.5f,33.f};
    mine.direction={0,1,0};mine.rotation={0,0,0,1};events.push_back(mine);
    Event remove;remove.kind=Kind::MineRemove;remove.cue=mine.cue;remove.objectId=mine.objectId;events.push_back(remove);
    events.push_back(standalone::player_throw_arrow::Event(++number,0x253e69372b4f0763ULL,pair[1].start));
    Event flame;flame.kind=Kind::Flame;flame.cue=FlamethrowerItem;flame.objectId=++number;flame.style=1;
    events.push_back(flame);events.push_back(flame);
    flame.style=0;events.push_back(flame);
    events.push_back(WallHit(host));
    return events;
}
static std::vector<Data> ExtraPackets(Endpoint& tx){
    const auto ctx=tx.ch.Current(Start);const auto effects=ExtraEffects(tx.host);
    for(const auto& e:effects)Check(tx.ch.Publish(ctx,e,Start),"valid baseline family published");
    auto packets=tx.Send(Start);Check(packets.size()==effects.size(),"one packet per authored change");
    packets.push_back(packets.front());packets.push_back(packets[2]);return packets;
}
static void ObserveExtra(Endpoint& rx,const std::vector<Data>& wire){
    const auto expected=ExtraEffects(!rx.host);
    unsigned accepted{};for(const auto& p:wire)if(rx.Rx(p,Start+8))++accepted;
    Check(accepted==expected.size(),"physical changes accepted exactly once");
    unsigned index{};
    auto observe=[&](const Event& e,const BodyPair& bound,SoundAttempt& attempt){
        Check(index<expected.size()&&expected[index]==e&&bound==rx.bodies&&attempt.serial==index+1,
              "Twelve Weeks presentation payload keeps the sender's original identity and geometry");
        ++index;return Presentation::Played;
    };
    rx.ch.Present(Start+8,observe);
    rx.ch.Present(Start+24,observe);
    Check(index==expected.size(),"all firearm, smoke, explosive, mine and arrow stages delivered");
}
static void Units(){
    for(bool hub:{false,true})for(bool host:{false,true}){
        Endpoint sender(host,hub),receiver(!host,hub);const auto wire=Outgoing(sender);
        Observe(receiver,wire);
        Check(!sender.Rx(wire.front(),Start+80),"same-role echo rejected");
        auto broken=wire.front();broken[Payload-1]^=1;
        Check(!receiver.Rx(broken,Start+80),"tamper rejected");
        auto moved=At(!host,hub);++moved.place.sub;receiver.ch.SetContext(moved,Start+80);receiver.ch.SetBodies(receiver.bodies,Start+80);
        Check(!receiver.Rx(wire.front(),Start+80),"wrong scene refused");
        auto stale=sender.ch.Current(Start+80);++sender.bodies.remote.generation;sender.ch.SetBodies(sender.bodies,Start+80);
        Check(!sender.ch.Publish(stale,Shots(host)[0],Start+81),"prior replica generation refused");
    }
    Event invalid=Shots(true)[1];invalid.direction={};Check(!Valid(invalid),"zero ray refused");
    invalid=Shots(true)[1];invalid.particles=0;Check(!ReadyForWire(invalid),"no trail synthesized for an invisible owner shot");
    invalid=Shots(true)[3];invalid.rotation={};Check(!Valid(invalid),"missing muzzle orientation refused");
    invalid=Shots(true)[3];invalid.joint=0;Check(!Valid(invalid),"missing held item refused");
    invalid=Shots(true)[3];invalid.cue=Shots(true)[1].cue;Check(!Valid(invalid),"bullet asset cannot be used as a muzzle group");
    invalid=Shots(true)[0];invalid.start[2]=std::numeric_limits<float>::quiet_NaN();Check(!Valid(invalid),"invalid muzzle location refused");
    invalid=Shots(true)[0];invalid.cue=1;Check(!Valid(invalid),"unrecognized generic sound refused");
    invalid.nativeDischarge=true;Check(Valid(invalid),"actual native weapon callback may identify its own original cue");
    Endpoint tx(true),rx(false);auto wire=Outgoing(tx);Check(rx.Rx(wire.front(),Start+2),"lifetime seed");
    rx.Bind(Start+Life+5);bool fired=false;rx.ch.Present(Start+Life+5,[&](const Event&,const BodyPair&,SoundAttempt&){fired=true;return Presentation::Played;});
    Check(!fired,"expired shot never plays after a pause");
    Endpoint lost(true);auto old=lost.ch.Current(Start);lost.ch.SetContext({},Start+5);
    Check(!lost.ch.Publish(old,Shots(true)[0],Start+5)&&lost.Send(Start+7).empty(),"disconnect invalidates local observations");
    Endpoint late(true),rebound(false);const auto retries=Outgoing(late);
    ++rebound.bodies.remote.generation;rebound.ch.SetBodies(rebound.bodies,Start+65);
    Check(!rebound.Rx(retries[2],Start+70),"old unseen retry cannot attach to a replacement partner");
    late.Bind(Start+72,rebound.ch.AdvertisedIncarnation(Start+72));
    Check(late.ch.Publish(late.ch.Current(Start+72),Shots(true)[1],Start+72),"fresh shot after partner replacement");
    const auto fresh=late.Send(Start+72);
    Check(fresh.size()==1&&rebound.Rx(fresh.front(),Start+75),"new same-look shot enters the replacement binding");
    unsigned draws{};
    rebound.ch.Present(Start+75,[&](const Event&,const BodyPair&,SoundAttempt&){return Presentation::Pending;});
    rebound.ch.Present(Start+100,[&](const Event&,const BodyPair&,SoundAttempt&){++draws;return Presentation::Played;});
    Check(draws==1,"a ready native partner can play a queued visual once after initial lease unavailability");
    for(bool host:{false,true}){
        Endpoint thrower(host),observer(!host);
        const auto throwWire=ThrowPackets(thrower);
        ObserveThrow(observer,throwWire);
        Check(!thrower.Rx(throwWire.front(),Start+225),"owner cannot replay its own collision");
        auto wrong=Bottle(host)[0];wrong.cue=Beretta;Check(!Valid(wrong),"non-Molotov item rejected");
        wrong=Bottle(host)[1];wrong.objectId=0;Check(!Valid(wrong),"impact requires its originating bottle");
        wrong=Bottle(host)[1];wrong.surfaceRotation={};Check(!Valid(wrong),"present surface requires a unit frame");
        wrong=Bottle(host)[1];wrong.origin=0;Check(!Valid(wrong),"unflagged surface/contact cannot inject extra values");
        wrong=Bottle(host)[0];wrong.rotation={};Check(Valid(wrong),"factory default orientation supported");
        Event flame;flame.kind=Kind::Flame;flame.cue=FlamethrowerItem;flame.style=1;
        Check(!ReadyForWire(flame),"a sustained flame needs a stream identity");
        flame.objectId=1;Check(ReadyForWire(flame),"a confirmed flame stream can refresh");
        flame.start={1,2,3};Check(!ReadyForWire(flame),"a flame state cannot supply an unrelated position");
        flame={};flame.kind=Kind::Fire;flame.cue=FlamethrowerItem;
        Check(!ReadyForWire(flame),"continuous fire cannot enter the ordinary gun action");
        Endpoint wallShooter(host),impacted(!host);
        auto wall=WallHit();Check(wallShooter.ch.Publish(wallShooter.ch.Current(Start),wall,Start),"physical wall contact");
        auto walls=wallShooter.Send(Start);Check(walls.size()==1&&walls.front().size()==MaxWireSize,"material event has an extension");
        auto shortened=walls.front();shortened.pop_back();Check(!impacted.Rx(shortened,Start+7),"short wall data is refused");
        auto changed=walls.front();changed[Payload+9]^=1;Check(!impacted.Rx(changed,Start+7),"surface fields are authenticated");
        auto badStamp=walls.front();badStamp[MaxPayload-1]^=1;
        Check(!impacted.Rx(badStamp,Start+7),"decal frame is authenticated");
        Check(impacted.Rx(walls.front(),Start+8),"intact wall contact is accepted after rejected packets");
        wall.surface.travel={};Check(!ReadyForWire(wall),"a missing shot direction cannot create a wall contact");
        Endpoint extra(host),partner(!host);ObserveExtra(partner,ExtraPackets(extra));
    }
}
}
#include "continuous_fire.hpp"
int main(int argc,char** argv){
    try{
        using namespace shot_test;
        if(argc==3){
            const bool host=std::string_view(argv[2])=="host";
            Check(host||std::string_view(argv[2])=="guest","invalid seat");
            Endpoint endpoint(host);
            const std::string_view mode=argv[1];
            if(mode=="emit"||mode=="emit-throw"||mode=="emit-extra"){
                _setmode(_fileno(stdout),_O_BINARY);
                const auto packets=mode=="emit"?Outgoing(endpoint):mode=="emit-throw"?ThrowPackets(endpoint):ExtraPackets(endpoint);
                for(const auto& packet:packets){
                    const auto length=packet.size();
                    Check(length<=1200,"fixture packet size");
                    const std::array<std::uint8_t,2> header{static_cast<std::uint8_t>(length),static_cast<std::uint8_t>(length>>8)};
                    std::cout.write(reinterpret_cast<const char*>(header.data()),2);
                    std::cout.write(reinterpret_cast<const char*>(packet.data()),static_cast<std::streamsize>(length));
                }
                return std::cout?0:1;
            }
            Check(mode=="observe"||mode=="observe-throw"||mode=="observe-extra","invalid action");
            _setmode(_fileno(stdin),_O_BINARY);std::vector<Data> wire;
            for(;;){
                std::array<std::uint8_t,2> header{};
                std::cin.read(reinterpret_cast<char*>(header.data()),2);
                if(!std::cin.gcount()&&std::cin.eof())break;
                Check(std::cin.gcount()==2,"partial fixture packet length");
                const auto size=unsigned(header[0])+(unsigned(header[1])<<8);
                Check(size>=WireSize&&size<=1200,"invalid fixture packet size");
                Data packet(size);
                std::cin.read(reinterpret_cast<char*>(packet.data()),size);
                Check(std::cin.gcount()==size,"partial fixture packet body");
                wire.push_back(std::move(packet));
            }
            const auto count=mode=="observe"?7u:mode=="observe-throw"?4u:22u;
            Check(std::cin.eof()&&std::cin.gcount()==0&&wire.size()==count,"incomplete datagram");
            if(mode=="observe")Observe(endpoint,wire);else if(mode=="observe-throw")ObserveThrow(endpoint,wire);else ObserveExtra(endpoint,wire);
            std::cout<<"PASS observer "<<argv[2]<<"\n";return 0;
        }
        Units();
        player_shot_visual_tests::Run();
        player_shot_sound_tests::Run();
        shot_muzzle_test::Run();
        player_throw_native_tests::Run();
        player_throw_impact_tests::Run();
        player_throw_arrow_tests::Run();
        enemy_detail_fixture::Run(player_shot_visual_tests::Need,static_cast<player_shot_visual_tests::Scene*>(nullptr),
            [](auto& f,bool host,std::uint64_t now){player_shot_visual_tests::Start(f,host,now);});
        player_throw_mine_tests::Run();
        player_fire_flame_tests::Run();
        ContinuousFire();
        shot_surface_test::Run();
        shot_pressure_tests::Run();
        player_fire_twelve_weeks_tests::Run();
        player_fire_twelve_weeks_tests::CheckWeaponAudio();
        std::cout<<"PASS r439 replica fire uses an authored spatial cue for the recorded rifle and pistol\n";
        std::cout<<"PASS r382 replica spatial cue selection and per-weapon sound process evidence\n";
        std::cout<<"PASS scoped player shot transport and presentation lifecycle\n";return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}
}
