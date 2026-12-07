#pragma once
#include "../src/enemy_wound_bindings.hpp"
#include "enemy_wound_delivery.hpp"
#include "enemy_wound_native.hpp"
#include "enemy_wound_surface.hpp"
#include "gunshot_routing.hpp"
#include <fstream>

namespace enemy_wound_observer_tests {
using namespace standalone;
namespace wounds=enemy_wounds;
namespace wire=r262_enemy_wound_delivery_tests;
namespace injury=enemy_wound_native;
namespace blood=enemy_wound_blood;
namespace fx=tests_r262_enemy_wound_surface;
using wire::Check;
using wire::Id;

inline nr_enemy::View View(const nr_enemy::Link& link,const hits::Target& target){
    nr_enemy::View row{};
    row.key={link.run,link.encounter,9,target.spawner,link.host?target.hostId:target.guestId,target.occurrence};
    row.peerId=link.host?target.guestId:target.hostId;
    row.sampled=link.at;row.following=row.alive=row.peerAlive=row.paired=true;
    return row;
}
struct alignas(16) ObserverBody {
    std::array<std::uint8_t,0x1b00> data{};
    std::array<std::uintptr_t,2> entry{};
    ObserverBody(unsigned gen,Id id){
        entry[1]=fx::Address(data);
        fx::Store(entry[1]+0x80,fx::Address(entry));fx::Store(entry[1]+0x94,gen);fx::Store(entry[1]+0xc0,id);
    }
};
inline void Relocate(ObserverBody& first,ObserverBody& next){
    next.data=first.data;
    first.entry[1]=fx::Address(next.data);
}
inline void Presentation(bool host,const hits::Target& target,unsigned ownerGeneration,const std::vector<wounds::Outcome>& outputs,
                         unsigned run=1,unsigned encounter=2,bool lethal=false){
    const Id now=2000;
    auto sender=wire::Room(host,now),receiver=wire::Room(!host,now);
    sender.link.run=receiver.link.run=run;sender.link.encounter=receiver.link.encounter=encounter;
    const auto local=View(sender.link,target);auto remote=View(receiver.link,target);
    fx::Actor ownerBody(ownerGeneration,local.key.id);
    ObserverBody observerBody(285269,remote.key.id),moved(1,1);
    const auto actual=r15_audio::identity::BodyOf(fx::Address(ownerBody.data));
    wounds::Pins authored,observer;
    Check(wounds::BindContact(authored,local,sender.link,actual,sender.generation)==wounds::Decision::Presented,
        "physical firearm contact binds its signed roster enemy without an ordinary animation source");
    const auto address=fx::Address(observerBody.data);
    wounds::Body initial;
    const auto fresh=[&](Id id){return nr_enemy::Binding{address,1,1,1,1,id,1,285269};};
    if(lethal){
        auto corpse=remote;corpse.alive=false;corpse.killed=true;
        Check(wounds::CurrentBody(observer,corpse,receiver.generation,initial,fresh)==wounds::Decision::Pending,
            "an unobserved corpse cannot borrow an actor from a later occurrence");
    }
    if(lethal){
        hits::Event damage{};damage.cause=hits::Cause::MeasuredBullet;damage.serial=1;damage.scope=wounds::Scope(receiver.link);
        damage.health={70,0};damage.target=target;
        auto wrong=damage;++wrong.target.occurrence;
        Check(!wounds::BindMeasuredObserver(observer,wrong,remote,receiver.link,address,receiver.generation),
            "another signed occurrence cannot enroll the observer body");
        Check(wounds::BindMeasuredObserver(observer,damage,remote,receiver.link,address,receiver.generation),
            "the signed health read retains the actual observer target before lethal retirement");
        remote.alive=false;remote.killed=true;
    }else{
        Check(wounds::CurrentBody(observer,remote,receiver.generation,initial,fresh)==wounds::Decision::Presented&&initial.actor==address,
            "a living paired observer can enroll before it has an ordinary animation source");
    }
    Relocate(observerBody,moved);
    // The original body remains readable. Only its handle now points at the second address.
    const auto movedAddress=fx::Address(moved.data);
    wounds::Body selected;
    unsigned lookupCalls{};
    const auto find=[&](Id id){++lookupCalls;return fresh(id);};
    Check(wounds::CurrentBody(observer,remote,receiver.generation,selected,find)==wounds::Decision::Presented&&
        selected.actor==movedAddress,"observer follows the enrolled handle to its currently resolved body");
    const auto tx=std::make_unique<wounds::Channel>(),rx=std::make_unique<wounds::Channel>();
    tx->Set(sender,now);rx->Set(receiver,now);wire::Pair(*tx,*rx,now);
    for(const auto& output:outputs)Check(tx->QueueEffect(wounds::Scope(sender.link),target,output,now,ownerGeneration).serial!=0,
        "owner signs each distinct witnessed stock output");
    const auto packets=wire::Take(*tx,now);wire::Deliver(*rx,packets,now+1);wire::Deliver(*rx,packets,now+2);
    unsigned count{};
    rx->Drain(now+15,[&](const wounds::Header& h,const wounds::Outcome& out,Id epoch,std::uint32_t& gen)->wounds::Verdict{
        Check(count<outputs.size()&&out==outputs[count]&&h.target==target,"signed effect preserves the owner fields and order");
        auto ready=wounds::CurrentBody(observer,remote,epoch,selected,find);gen=selected.generation;
        Check(ready==wounds::Decision::Presented&&selected.actor==movedAddress,"one observer delivery uses the moved body");
        if(const auto* spray=std::get_if<blood::Fields>(&out)){
            enemy_wound_surface::Pose draw{};
            Check(enemy_wound_surface::OutputPose(*spray,[](auto& root){root={{10,2,1,1},{0,0,0,1}};return true;},draw)&&
                std::abs(draw.point[0]-10.f-spray->point[0])<.00001f,"blood follows the observer's body frame");
            fx::Emitter emitter(gen,spray->group);
            Check(enemy_wound_surface::LiveParticle(emitter.Handle(gen),spray->group),"observer accepts the matching stock emitter handle");
        }else{
            const auto& fields=std::get<injury::Fields>(out);
            namespace renderer=r262_enemy_wound_native_tests;
            renderer::Art art(fields.joint);
            injury::Vec point{},ray{};
            Check(art.def()&&injury::Project(fields,{{10,2,1,1},{0,0,0,1}},point,ray)&&
                std::abs(point[0]-10.f-fields.point[0])<.00001f,"selected injury keeps its contact on the observer");
            injury::Levels program{},before{};
            for(unsigned i=0;i<injury::Regions;++i){
                program[i]=std::uint32_t(fields.levels[i])<<16;before[i]=std::uint32_t(fields.before[i])<<16;
            }
            Check(fields.changedRegions==1&&injury::RegionPlan(program)==fields.plan,"fixture program matches the archived region plan");
            renderer::Write(art.descriptor()+0x18,fields.table);renderer::Write(art.descriptor()+0x20,program);
            renderer::Write(selected.actor+0x1a40,before);
            renderer::expectedAsset=art.def();renderer::returnSeverity=fields.severity;
            renderer::changedIndex=0;renderer::changedLevel=fields.levels[0];renderer::extraRegion=false;
            const auto oldApply=injury::applyOriginal;injury::applyOriginal=renderer::Draw;
            injury::Peer observed{selected.actor,art.def(),0,&fields};
            alignas(16) std::array<std::byte,0x50> result{};
            injury::ShowSelected(observed,fx::Address(result),art.descriptor(),selected.actor,0);
            injury::applyOriginal=oldApply;
            Check(observed.entered&&observed.matched&&observed.applied,"native wound adapter confirms observer severity and changed regions");
        }
        ++count;return wounds::Decision::Presented;
    });
    Check(count==outputs.size()&&rx->Json().find("\"stage\":\"refused\"")==std::string::npos,"each witnessed output presented once");
    fx::Store(movedAddress+0x94,285270u);
    auto wrong=wounds::CurrentBody(observer,remote,receiver.generation,selected,find);
    Check(wrong==wounds::Decision::Refused&&wrong.reason,"recycled handle produces an explicit refusal");
    Check(!lookupCalls,"an enrolled occurrence uses only its retained handle");
}

inline void ReplayArchive(){
    char path[4096]{};
    if(!GetEnvironmentVariableA("NR_WOUND_CONTACT_REPLAY",path,sizeof(path)))return;
    std::ifstream input(path);
    Check(input.good(),"open archived firearm contact replay");
    std::array<unsigned,2> bound{},positive{},presented{},bloodCount{},injuryCount{};
    std::vector<wounds::Outcome> outputs;
    hits::Target target{};unsigned gen{},seat{},token{},run{},encounter{},serial{},before{},after{};Id weapon{};
    auto finish=[&]{
        if(!token)return;
        Presentation(seat!=0,target,gen,outputs,run,encounter,after==0);++bound[seat];
        if(!outputs.empty())++positive[seat];
        presented[seat]+=static_cast<unsigned>(outputs.size());outputs.clear();
    };
    char tag{};
    while(input>>tag){
        if(tag=='C'){
            finish();
            input>>seat>>token>>run>>encounter>>target.spawner>>target.occurrence>>target.hostId>>target.guestId>>gen>>weapon>>serial>>before>>after;
            Check(seat<2&&target&&gen&&serial&&before>after&&run&&encounter,"archive supplies a measured physical hit");
        }else if(tag=='B'){
            blood::Fields f{};f.kind=blood::Kind::Spray;input>>f.group>>f.material;
            for(auto& n:f.point)input>>n;for(auto& n:f.rotation)input>>n;
            Check(blood::Valid(f),"archived accepted emitter remains representable");outputs.emplace_back(f);++bloodCount[seat];
        }else{
            Check(tag=='I',"recognized archive output");
            injury::Fields f{};unsigned severity{},secondary{};
            input>>f.effect>>f.table>>f.joint>>f.plan>>f.changedRegions>>severity>>secondary;
            f.weapon=weapon;f.contact=true;f.severity=static_cast<std::uint8_t>(severity);f.secondary=secondary!=0;
            for(auto& n:f.levels)input>>n;for(auto& n:f.point)input>>n;for(auto& n:f.ray)input>>n;
            // The archive omits pre-state, selection flags and distance. Zeroes here are fixture inputs.
            Check(injury::Valid(f),"archived named wound and reported plan remain representable");
            outputs.emplace_back(f);++injuryCount[seat];
        }
        Check(input.good(),"complete archived contact or output");
    }
    finish();
    Check(bound==std::array<unsigned,2>{15,16}&&positive==std::array<unsigned,2>{8,10}&&
          bloodCount==std::array<unsigned,2>{14,20}&&injuryCount==std::array<unsigned,2>{6,8}&&
          presented==std::array<unsigned,2>{20,28},"retain all physical targets and all recorded positive owner outputs");
    std::puts("Archived r306 observer fixture: guest 15/15 bindings, 20 outputs on 8 contacts; host 16/16 bindings, 28 outputs on 10 contacts");
}

inline void ResourceSelection(){
    using namespace r262_enemy_wound_native_tests;
    Art art(Head);injury::Owner capturedShot;capturedShot.input.weapon=Weapon;
    const Id selectedName=0x55a1;
    capturedShot.Remember(art.def(),selectedName,Table);capturedShot.Remember(art.def(),selectedName,0,3);
    Write(art.descriptor()+0x18,Table+1);
    Write(art.descriptor()+0xe4,std::uint8_t{0xd0});
    injury::Fields f{};
    const auto resolve=[&](Id name,Id table){return name==selectedName&&table==Table?art.def():0;};
    Check(injury::SelectedFields(capturedShot,art.descriptor(),f,resolve)&&f.effect==selectedName&&f.table==Table,
        "a typed lookup of the actual stock selection survives an uninitialized descriptor lane");
    capturedShot.Remember(art.def(),selectedName+1,Table);
    const char* reason{};
    Check(!injury::SelectedFields(capturedShot,art.descriptor(),f,[&](Id,Id){return art.def();},&reason)&&reason,
        "ambiguous stock selection reports why no wound was sent");
}
inline void SignedFallback(){
    const auto now=GetTickCount64();
    auto local=wire::Room(false,now),peer=wire::Room(true,now);
    auto other=std::make_unique<wounds::Channel>();
    auto& ch=wounds::channel;ch.Set(local,now);other->Set(peer,now);wire::Pair(ch,*other,now);
    const auto contactScope=wounds::Scope(local.link);
    fx::Actor shooter(10,5001),victim(40,wire::A.guestId);
    const auto physical=r15_audio::identity::BodyOf(fx::Address(shooter.data)),npc=r15_audio::identity::BodyOf(fx::Address(victim.data));
    auto journal=std::make_unique<gunshot_trace::Journal>();
    const auto contact=journal->Begin({contactScope,{},physical,npc,2437210214528333943ULL,now});
    const wounds::Outcome spray=wire::Spray();
    auto held=journal->AwaitMeasured(contact,contactScope,physical,npc,spray,now);
    Check(!held.serial&&held.waiting&&held.reason&&wire::Take(ch,now).empty(),"unmapped native emitter waits for its own damage event");
    journal->Hit(contact,contactScope,wire::B,1,{70,0});
    Check(wire::Take(ch,now).empty(),"another victim cannot release an orphan output");
    journal->Hit(contact,contactScope,wire::A,2,{70,0});journal->Hit(contact,contactScope,wire::A,2,{70,0});
    const auto packets=wire::Take(ch,GetTickCount64());Check(packets.size()==1,"measured lethal hit releases one signed owner output");
    wire::Deliver(*other,packets,GetTickCount64());
    other->Drain(GetTickCount64(),[](const auto&,const auto&,Id,std::uint32_t&)->wounds::Verdict{
        return {wounds::Decision::Refused,"enemy handle now belongs to another generation"};
    });
    Check(other->Json().find("\"reason\":\"enemy handle now belongs to another generation\"")!=std::string::npos,
        "the signed receiver journal retains the terminal reason with its serial");
    ch.Set({},now);
}
inline void DirectSurface(bool host){
    namespace surface=player_shot_surface;
    namespace shots=player_shots;
    const auto now=GetTickCount64();auto room=wire::Room(host,now),peer=wire::Room(!host,now);
    shots::Context ctx{};ctx.link=room.link;ctx.scene=native_join::Scene::Encounter;
    ctx.place={0x39ac2,0x125bb,12};ctx.rules=172;ctx.localLook=11;ctx.remoteLook=22;ctx.peerIncarnation=1;
    fx::Actor shooter(21,111),partner(45,222);
    const shots::BodyPair bodies{r15_audio::identity::BodyOf(fx::Address(shooter.data)),r15_audio::identity::BodyOf(fx::Address(partner.data))};
    shots::channel.SetContext(ctx,now);shots::channel.SetBodies(bodies,now);
    surface::NativeHit hit{};hit.shooter={bodies.local.entry,bodies.local.generation};hit.target=hit.shooter;
    hit.weapon=2437210214528333943ULL;hit.effectClass=1;hit.point={10,2,5,1};hit.travel={0,0,1,0};hit.basis={0,0,0,1};
    surface::Quad normal{0,0,-1,0},face{.3f,.7f,.8f,.7f},tangent{1,0,0,0};float uv[]{.25f,.75f};
    shots::Event event;surface::Source source;
    const auto capture=[&](Id caller,const surface::Quad* direction){
        return surface::Capture(fx::Address(hit),0x7226f312cd1575ecULL,false,55,&hit.point,&normal,false,&face,uv,direction,now,source,event,caller);
    };
    Check(!capture(surface::QueryReturn,nullptr)&&!capture(retail::gunshot::ProjectileSurfaceReturn+1,nullptr)&&
        capture(retail::gunshot::ProjectileSurfaceReturn,nullptr),"direct projectile material has its own owner proof without a queued ray");
    auto& ch=wounds::channel;ch.EnableSurfaceGeometry();ch.Set(room,now);
    Check(!capture(retail::gunshot::CollisionSurfaceReturn,&tangent),"legacy observer keeps its existing material format");
    auto other=std::make_unique<wounds::Channel>();other->EnableSurfaceGeometry();other->Set(peer,now);wire::Pair(ch,*other,now);
    face[3]=.9f;hit.target={};
    Check(capture(retail::gunshot::CollisionSurfaceReturn,&tangent),"signed surface support admits the actual collision tangent and fourth color lane");
    event.surface.outputs=surface::ParticleA;event.surface.tableHash=12;
    shots::Packet packet{ctx,1,0,event},decoded{};const auto bytes=shots::Encode(packet);
    Check(shots::Valid(event)&&shots::Decode(bytes,decoded)&&decoded.event.surfaceRotation==tangent&&decoded.event.surface.face==face,
        "direct material color and projection tangent survive the production wire codec");
    unsigned calls{};
    const auto applied=surface::Apply(decoded.event,bodies,[&](Id material){return material==event.cue;},[]{return true;},
        [&](const surface::Replay& replay){
            ++calls;return replay.hit.shooter.entry==bodies.remote.entry&&replay.tangent==tangent&&
                replay.face==face&&replay.point==hit.point&&replay.normal==normal;
        });
    Check(applied==surface::Result::Played&&calls==1,"observer submits the preserved direct material geometry for the peer");
    hit.victim=hit.shooter;Check(!capture(retail::gunshot::CollisionSurfaceReturn,&tangent),"attached character never becomes a stationary mark");
    ch.Set({},now);shots::channel.SetContext({},now);
}
inline void Run(){
    ResourceSelection();SignedFallback();
    for(bool host:{false,true}){Presentation(host,wire::A,40,{wire::Spray()});DirectSurface(host);}
    ReplayArchive();
    std::puts("PASS r309 physical gun contacts retain their occurrence through relocation and replay stock wounds, blood and direct material impacts");
}
}
