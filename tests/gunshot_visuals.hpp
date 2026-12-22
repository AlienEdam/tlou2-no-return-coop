#pragma once
#include "enemy_wound_delivery.hpp"
#include "enemy_wound_surface.hpp"
#include "clicker_wound_playback.hpp"
#include "wound_contacts.hpp"
#include "../src/gunshot_trace.hpp"

namespace gunshot_visual_tests {
using namespace standalone;
namespace delivery=r262_enemy_wound_delivery_tests;
namespace surfaces=tests_r262_enemy_wound_surface;
namespace reaction=clicker_reaction;
namespace trace=gunshot_trace;
using delivery::Check;
using Id=trace::Id;
struct Shot {
    unsigned archive{},run{};bool host{};Id serial{};
    hits::Target target{};Id weapon{};hits::HealthChange hp{};
    Id clip{},frame{};float phase{};Id playedFrame{},nativeFrame{};
};
// Matched hostWoundHistory and bulletHistory in the two paired archives. Missing frames stay zero.
constexpr std::array<Shot,17> shots{{
    {267, 1, true, 1, {8410816843716098218ULL,3,8419394187464436002ULL,8419394187464436002ULL}, 2437210214528333943ULL, {50.0f,0.0f}, 0, 0, -1.0f, 0, 0},
    {267, 1, true, 2, {13960413823063973792ULL,0,4325489038275473349ULL,4325489038275473349ULL}, 2437210214528333943ULL, {190.0f,70.0f}, 12413937328545881683ULL, 0, -1.0f, 0, 0},
    {267, 1, true, 3, {13960413823063973792ULL,0,4325489038275473349ULL,4325489038275473349ULL}, 2437210214528333943ULL, {70.0f,0.0f}, 0, 0, -1.0f, 0, 0},
    {267, 1, true, 6, {8410816843716098218ULL,6,8419390888929551369ULL,8419390888929551369ULL}, 2437210214528333943ULL, {14.0f,0.0f}, 0, 0, -1.0f, 0, 0},
    {267, 1, true, 7, {5454861603677196160ULL,0,14514635994184636453ULL,14514635994184636453ULL}, 2437210214528333943ULL, {60.0f,0.0f}, 0, 0, -1.0f, 0, 0},
    {267, 1, true, 8, {8410816843716098218ULL,5,8419387590394666736ULL,8419387590394666736ULL}, 2437210214528333943ULL, {50.0f,0.0f}, 0, 0, -1.0f, 0, 0},
    {267, 1, true, 9, {8410816843716098218ULL,7,8419389789417923158ULL,8419389789417923158ULL}, 2437210214528333943ULL, {50.0f,0.0f}, 0, 0, -1.0f, 0, 0},
    {267, 1, false, 1, {8410816843716098218ULL,1,8419391988441179580ULL,8419391988441179580ULL}, 2480600429267913356ULL, {50.0f,20.0f}, 4042653576507374663ULL, 15342, 0.014348f, 0, 18620},
    {267, 2, false, 1, {8410816843716098218ULL,3,8419394187464436002ULL,8419394187464436002ULL}, 2480600429267913356ULL, {70.0f,0.0f}, 0, 0, -1.0f, 0, 0},
    {267, 2, false, 2, {8410816843716098218ULL,6,8419400784534205268ULL,8419390888929551369ULL}, 2480600429267913356ULL, {70.0f,40.0f}, 7776465566243585468ULL, 0, -1.0f, 0, 0},
    {268, 1, true, 1, {8646814886783720135ULL,1,17821509623394298461ULL,17821509623394298461ULL}, 2437210214528333943ULL, {150.0f,70.0f}, 9964828056413850416ULL, 0, -1.0f, 0, 0},
    {268, 1, true, 2, {8646814886783720135ULL,1,17821509623394298461ULL,17821509623394298461ULL}, 2437210214528333943ULL, {70.0f,0.0f}, 0, 0, -1.0f, 0, 0},
    {268, 1, true, 3, {8410816843716098218ULL,2,8419395286976064213ULL,8419395286976064213ULL}, 2437210214528333943ULL, {22.0f,0.0f}, 0, 0, -1.0f, 0, 0},
    {268, 1, false, 1, {8646814886783720135ULL,0,17821508523882670250ULL,17821508523882670250ULL}, 2480600429267913356ULL, {150.0f,99.0f}, 416287019957668597ULL, 19597, 0.00236289f, 18704, 0},
    {268, 1, false, 10, {8410816843716098218ULL,0,8419393087952807791ULL,8419393087952807791ULL}, 2480600429267913356ULL, {70.0f,40.0f}, 7776465566243585468ULL, 0, -1.0f, 0, 0},
    {268, 1, false, 11, {8410816843716098218ULL,0,8419393087952807791ULL,8419393087952807791ULL}, 2480600429267913356ULL, {40.0f,0.0f}, 0, 0, -1.0f, 0, 0},
    {268, 1, false, 12, {8646814886783720135ULL,2,17821506324859413828ULL,17821506324859413828ULL}, 2480600429267913356ULL, {135.0f,84.0f}, 435441612028947928ULL, 24689, 0.000869759f, 23810, 0},
}};
inline void ArchivedContacts(){
    trace::Journal journal;
    unsigned activeStaggers{},existingLayers{},withoutFrame{};
    for(const auto& shot:shots){
        const bool older=shot.archive==267;
        const hits::Scope scope{older?6067957528397641334ULL:14080132693852782782ULL,
            older?3939740025349959498ULL:5883634214816522355ULL,shot.run,1};
        const auto victim=shot.host?shot.target.hostId:shot.target.guestId;
        const auto id=journal.Begin({scope,shot.target,{11,17,3},{22,victim,5},shot.weapon,1000,{},{},UINT32_MAX,shot.host});
        Check(id&&shot.hp.Valid()&&player_shot_surface::Firearm(shot.weapon),"matched archived firearm contact and health");
        journal.Hit(id,scope,shot.target,shot.serial,shot.hp);
        if(!shot.clip)continue;
        const reaction::Key key{scope,shot.target,shot.serial,shot.host};
        auto observer=std::make_unique<reaction::Ledger>();
        reaction::Witness witness{};
        witness.copyNumber=1;witness.symbol=shot.clip;witness.generation=8;witness.onset=1000;witness.candidates=1;witness.index=0;
        witness.firstTick=shot.frame?1010:0;witness.firstFrame=shot.frame;witness.firstPhase=shot.phase;
        witness.firearmWitness=!infected_archetype::Clicker(shot.target.spawner);
        encounter_join::Digest secret{};secret[0]=82;
        reaction::Key received{};reaction::Witness decoded{};
        Check(reaction::Decode(secret,reaction::Encode(secret,key,witness),received,decoded)&&received==key,
              "archived shooter, occurrence, hit and direction survive wire");
        observer->Peer(received,decoded,1020);observer->Peer(received,decoded,1021);
        observer->Wound(key,!shot.host,99,6,701,{},0,1012);
        observer->Settled(key,shot.hp.after>0);
        const auto entity=shot.host?shot.target.guestId:shot.target.hostId;
        r238_tests::Game game{entity,shot.clip};
        if(shot.nativeFrame)game.phase=shot.phase;
        const reaction::ControlRead ctl{shot.nativeFrame?reaction::Control::PhysicalPair:reaction::Control::Free};
        unsigned drawCalls{};reaction::Playback play{};
        auto draw=[&](Id tick){
            observer->Present(scope,tick,[&](const reaction::Row& row){
                ++drawCalls;
                play=reaction::PresentLayer(row,entity,tick,5.f,game,[]{return true;},[&]{return ctl;},
                    [&]{return observer->CanStart(key,shot.clip,6);},[&]{return shot.nativeFrame?shot.nativeFrame:shot.playedFrame;});
                return play;
            });
        };
        draw(1022);
        if(!shot.frame){
            Check(!drawCalls&&!game.starts,"an unevaluated selection cannot request a visible reaction");++withoutFrame;
        }else if(shot.nativeFrame){
            Check(play.state==reaction::Presentation::Stock&&play.firstFrame==shot.nativeFrame&&
                  !game.starts&&!game.fades,"the occupied r267 runner keeps its own evaluated gut-hit layer");
            ++existingLayers;
        }else{
            Check(!older&&!shot.host&&shot.playedFrame&&reaction::DirectionalStun(shot.clip)&&
                  game.starts==1&&game.startPhase>shot.phase,"P2 clicker stagger begins once at the advanced shooter phase");
            game.phase=game.startPhase;draw(1038);
            Check(play.firstFrame==shot.playedFrame&&game.starts==1&&!game.fades,"same directional layer reaches its observer frame");
            ++activeStaggers;
        }
    }
    Check(existingLayers==1&&activeStaggers==2&&withoutFrame==4,"three evaluated and four unevaluated archived selections");
    const auto report=journal.Json();
    Check(report.find("\"events\":[]")!=std::string::npos,"measured health alone is never reported as blood or injury");
}
inline void TraceAssociation(){
    trace::Contact c{{101,102,1,4},delivery::A,{1,7,3},{2,81,9},shots[0].weapon,900,trace::Vec{2,3,4},trace::Vec{1,0,0},2,true};
    const trace::Row hit{c,7};
    auto other=hit;other.token=8;other.contact.point=trace::Vec{3,3,4};
    auto material=hit;material.token=9;material.contact.source=trace::Source::Material;material.contact.at=850;
    Check(trace::MatchContact(material,std::array{other,hit})==7,"material before damage matches the original point and direction");
    material.contact.at=950;
    Check(trace::MatchContact(material,std::array{hit,other})==7,"worker after damage joins the same contact");
    other.contact.point=c.point;
    Check(!trace::MatchContact(material,std::array{hit,other}),"identical overlapping shots cannot acquire a guessed identity");
    ++material.contact.victim.generation;
    Check(!trace::MatchContact(material,std::array{hit}),"replaced actor cannot match an asynchronous output");
    material.contact.victim=c.victim;material.contact.at=1200;
    Check(!trace::MatchContact(material,std::array{hit}),"late material cannot attach to an older impact");
    trace::Journal journal;
    const auto token=journal.Begin(c);
    Check(journal.SameImpact(token,c.point,c.ray)&&!journal.SameImpact(token,trace::Vec{2,3,5},c.ray),
          "a material job sharing the victim and fiber must also carry this exact impact");
    journal.Hit(token,c.scope,c.target,15,{60,30});
    journal.Note(token,"native blood emitter",27,11);journal.Note(token,"native world stamp",37,12);
    journal.Selected(token,3,4,51,900);
    journal.Poll(c.scope,920,35,[](const auto&,bool&){return std::optional{.2f};});
    const auto report=journal.Json();
    for(const char* field:{"\"hitSerial\":15","\"effectSerial\":11","\"effectSerial\":12","\"firstEvaluatedFrame\":35"})
        Check(report.find(field)!=std::string::npos,"one contact joins the damage, distinct visuals and evaluated reaction");
}
namespace combat=r267_wound_contact_tests;
inline std::uint8_t __fastcall StockImpact(void* event,void* victim){
    auto& trial=*combat::From(event);auto& room=trial.game;
    const auto* src=enemy_wound_surface::Current();
    Check(src&&src->trace&&src->shooter==room.owner.Address()&&src->victim==reinterpret_cast<trace::Ptr>(victim),
          "the native blood scope carries this shooter's contact");
    const auto body=r15_audio::identity::BodyOf(src->victim);const auto now=GetTickCount64();
    enemy_wound_surface::Witness(*src,body,surfaces::Spray(),{},now,0);
    enemy_wound_surface::Witness(*src,body,surfaces::Wall(),{},now,0);
    if(room.host)r15_host_audio::Note(room.Hp(0));
    else Check(!guest_combat::CaptureDebit(combat::room,room.owner.handle,room.Hp(0),51.f,now),"physical debit stays with stock");
    trial.StockDebit();return 73;
}
inline void PhysicalShot(bool host){
    auto room=std::make_unique<combat::Room>(host,nullptr);
    combat::Trial shot{*room,0,51};
    const auto shooter=room->owner.Address(),body=room->victims[0].Address(),event=reinterpret_cast<trace::Ptr>(shot.event->data.data());
    const auto now=GetTickCount64();
    const auto token=trace::journal.Begin({combat::room,combat::Room::Target(0),r15_audio::identity::BodyOf(shooter),
        r15_audio::identity::BodyOf(body),combat::revolver,now,{},{},0,host});
    trace::Frame frame{token,event,shooter,body,combat::revolver,r15_audio::identity::BodyOf(shooter),r15_audio::identity::BodyOf(body)};
    auto* prior=trace::active.Set(&frame);
    if(host){
        const auto lookup=[&](guest_combat::Actor p,guest_combat::Actor v,Id tick){
            return r15_host_audio::Action{{combat::room.hostBoot,combat::room.guestBoot,combat::room.run,combat::room.encounter,tick,true,true,true},
                room->rows[0].key,room->rows[0].peerId,0,tick,p,v,true};
        };
        shot.returned=r15_host_audio::Track(reinterpret_cast<void*>(event),reinterpret_cast<void*>(body),now,true,combat::image,
            room->owner.handle,lookup,[&](const auto& a,Id,bool){return a.player.Matches(shooter)&&a.victim.Matches(body);},room->channel,StockImpact);
    }else shot.returned=guest_combat::RunContact(room->copies,room->channel,combat::room,room->owner.handle,combat::image,event,body,
        now,StockImpact,false,{},nullptr,true);
    trace::active.Set(prior);
    int hp{};
    Check(shot.returned==73&&shot.writes==1&&room->channel.queued==1&&combat::mem::Read(room->Hp(0)+0x40,hp)&&hp==99,
          "one native debit and one signed health event across two independent visual submissions");
    const auto json=trace::journal.Json();
    const auto first=json.find("{\"id\":"+std::to_string(token)+",\"source\":\"damage\"");
    Check(first!=std::string::npos,"physical contact is present in the trace");
    const auto contact=json.substr(first,json.find('}',first)-first);
    Check(contact.find("\"hitSerial\":1,\"zone\":0")!=std::string::npos&&json.find("\"kind\":\"blood-world-decal\"")!=std::string::npos&&
          json.find("\"kind\":\"blood-emitter\"")!=std::string::npos,"native damage and actual surface fields retained without a visual peer");
}
inline void LateBlood(bool host){
    namespace w=enemy_wounds;
    constexpr Id now=2000;
    auto tx=std::make_unique<w::Channel>(),rx=std::make_unique<w::Channel>();
    auto room=delivery::Room(host,now),peer=delivery::Room(!host,now);
    tx->Set(room,now);rx->Set(peer,now);delivery::Pair(*tx,*rx,now);
    const auto scope=w::Scope(room.link);
    const auto spray=surfaces::Spray(),wall=surfaces::Wall();
    const auto queue=[&](const hits::Target& target,const auto& effect){return tx->Queue(scope,target,effect,now,9);};
    Check(queue(delivery::A,spray)==1&&queue(delivery::A,wall)==2&&queue(delivery::A,spray)==3&&
          queue(delivery::B,spray)==4&&queue(delivery::B,wall)==5,"distinct shots and separate victims get independent serials");
    const auto packets=delivery::Take(*tx,now);
    delivery::Deliver(*rx,{packets.at(2),packets.at(3),packets.at(1)},now+5);
    std::array<unsigned,6> count{};
    w::Pins pins;
    const nr_enemy::Key ka{1,2,7,delivery::A.spawner,host?delivery::A.guestId:delivery::A.hostId,delivery::A.occurrence};
    const nr_enemy::Key kb{1,2,7,delivery::B.spawner,host?delivery::B.guestId:delivery::B.hostId,delivery::B.occurrence};
    std::array<w::Body,2> bodies{{{ka,101,6},{kb,201,8}}};
    pins.Observe(bodies,2,peer.generation);
    const auto show=[&](const w::Header& h,const w::Outcome& value,Id epoch,std::uint32_t& gen){
        const bool first=h.target==delivery::A;
        Check(first||h.target==delivery::B,"effect has an original occurrence");
        const auto body=pins.Lookup(first?ka:kb,epoch);gen=body.generation;
        if(!body)return w::Decision::Refused;
        Check(std::get<enemy_wound_blood::Fields>(value)==(h.serial==2||h.serial==5?wall:spray),
              "signed surface anchor and victim-relative spray survive reordering");
        ++count.at(static_cast<size_t>(h.serial));return w::Decision::Presented;
    };
    rx->Drain(now+6,show);
    Check(count[2]==1&&count[3]==1&&count[4]==1,"other witnessed outputs play while the first blood packet is missing");
    ++bodies[1].generation;pins.Observe(bodies,2,peer.generation);
    peer.link.at=now+510;rx->Set(peer,now+510);
    delivery::Deliver(*rx,packets,now+510);delivery::Deliver(*rx,packets,now+511);rx->Drain(now+512,show);
    Check(count==std::array<unsigned,6>{0,1,1,1,1,0},"each distinct blood effect once, with a late predecessor and a replacement victim");
}
inline void LateInjury(bool host,bool independent){
    namespace w=enemy_wounds;
    constexpr Id now=4500;
    auto tx=std::make_unique<w::Channel>(),rx=std::make_unique<w::Channel>();
    const auto self=delivery::Room(host,now),other=delivery::Room(!host,now);
    tx->Set(self,now);rx->Set(other,now);delivery::Pair(*tx,*rx,now);
    auto first=delivery::Injury(),second=first;
    if(independent){++second.joint;second.changedRegions=2;}
    const auto scope=w::Scope(self.link);
    Check(tx->Queue(scope,delivery::A,first,now)&&tx->Queue(scope,delivery::A,second,now),"two observed injuries queued");
    const auto packets=delivery::Take(*tx,now);
    std::vector<Id> shown;
    const auto show=[&](const w::Header& h,const auto&,Id,std::uint32_t&){shown.push_back(h.serial);return w::Decision::Presented;};
    delivery::Deliver(*rx,{packets.at(1)},now+1);rx->Drain(now+406,show);
    delivery::Deliver(*rx,packets,now+430);rx->Drain(now+431,show);
    Check(shown==(independent?std::vector<Id>{2,1}:std::vector<Id>{2}),
          "late distinct joints survive while an older wound cannot rewind the same body region");
}
inline void WorkerStamp(){
    namespace fx=enemy_wound_surface;
    surfaces::Actor shooter(17,10),victim(23,20);
    const auto spray=surfaces::Spray(),stamp=surfaces::Wall();
    surfaces::Emitter emitter(31,spray.group);
    const fx::Source src{surfaces::Address(shooter.data),surfaces::Address(victim.data),shots[0].weapon,spray.material,2,0,false,5000};
    const auto body=r15_audio::identity::BodyOf(src.victim);
    constexpr Id base=0x140000000,now=50000;
    std::array<trace::Ptr,16> stack{};stack[15]=emitter.slot;
    fx::Remember(emitter.Handle(31),spray,src,body,false,now,0,true);
    for(Id epoch:{0ULL,12ULL}){
        const auto parent=fx::Worker(base,base+0x1b64773,surfaces::Address(stack),now+100,epoch);
        Check(parent.traceOnly&&!parent.replayed&&parent.source.trace==src.trace,"a delayed native stamp keeps its evidence-only origin across negotiation");
    }
    surfaces::Store(src.victim+0x94,24u);
    Check(!fx::Worker(base,base+0x1b64773,surfaces::Address(stack),now+101,0).object,"a new body cannot inherit a particle's stamp");
    fx::Pose world{};bool readVictim{};
    Check(fx::OutputPose(stamp,[&](fx::Pose&){readVictim=true;return false;},world)&&!readVictim&&
          world.point==stamp.point&&world.rotation==stamp.rotation,"a wall or floor retains its captured pose independently of the moving corpse");
    Check(fx::OutputPose(spray,[](fx::Pose& p){p={{80,0,0,1},{0,0,0,1}};return true;},world)&&
          world.point[0]==80.f&&world.point[1]==spray.point[1],"body spray uses the recipient victim frame");
}
struct FiberProbe {void* caller{};bool clear{};};
inline void WINAPI InspectOtherFiber(void* data){
    auto& probe=*static_cast<FiberProbe*>(data);
    probe.clear=!enemy_wounds::presenting&&!enemy_wound_surface::materialParams&&!enemy_wound_surface::stamping.Get();
    SwitchToFiber(probe.caller);
}
inline void FiberScopes(){
    using namespace enemy_wound_surface;
    const bool converted=!IsThreadAFiber();
    FiberProbe probe{converted?ConvertThreadToFiber(nullptr):GetCurrentFiber()};
    auto* other=CreateFiber(0,InspectOtherFiber,&probe);Check(probe.caller&&other,"offline worker fibers");
    bool restored{};
    {enemy_wounds::Presenting replay;Values params(42);StampWitness witness{};
     auto* previous=stamping.Set(&witness);SwitchToFiber(other);
     restored=enemy_wounds::presenting&&materialParams==42&&stamping.Get()==&witness;stamping.Set(previous);}
    DeleteFiber(other);if(converted)ConvertFiberToThread();
    Check(probe.clear&&restored&&!enemy_wounds::presenting&&!materialParams&&!stamping.Get(),"a yielding replay or stamp cannot swallow another physical shot");
}
inline void Run(){
    ArchivedContacts();TraceAssociation();
    WorkerStamp();FiberScopes();
    for(bool host:{false,true}){PhysicalShot(host);LateBlood(host);LateInjury(host,false);LateInjury(host,true);}
    std::puts("PASS r282 archived firearm contacts and evaluated reactions, late distinct blood and exact victim traces");
}
} // namespace gunshot_visual_tests
