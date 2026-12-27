#pragma once
#include "boss_infected.hpp"

namespace boss_infected_tests::motion {
namespace en=standalone::enemies;
namespace hr=en::host_root;
namespace anim=standalone::enemy_animation;
namespace mem=native_join::native;

// Only these byte arrays and slots are read by the production handle resolver.
struct Image {
    alignas(16) std::array<std::byte,0x200> bytes{};
    Id Address()const{return reinterpret_cast<Id>(bytes.data());}
    template<class T> void Put(unsigned offset,T value){std::memcpy(bytes.data()+offset,&value,sizeof(value));}
};
struct Fixture {
    Image first{},second{};bool human{};
    std::array<Id,2> original{},replacement{};
    nr_enemy::Binding current{};
    void Set(Image& image,bool otherSlot,Id id,unsigned gen){
        original[1]=replacement[1]=0;
        auto& slot=otherSlot?replacement:original;
        slot[1]=image.Address();
        image.Put(0,anim::game+(human?0x2badd30:0x2b9e658));image.Put(0x80,reinterpret_cast<Id>(slot.data()));
        image.Put(0x94,gen);image.Put(0xc0,id);image.Put(0x180,Id{11});
        if(bi::Known(id))image.Put(0x12c,1.f);
        current={image.Address(),1,1,1,1,id,11,gen};
    }
    nr_enemy::Binding RootIdentity(Id)const{return current;}
    nr_enemy::Binding IdentityBinding(Id)const{return current;}
    nr_enemy::Reading Read(Id)const{return {current,{},0,0,0,0,true};}
};
struct Name {Id id,type;unsigned host,guest,nextHost,nextGuest;bool human{};};
// Theater guest generation 1028062 is a later draw, never the enrolled life.
constexpr Name names[]{
    {Sid("npc-infected-stalker-2"),Stalker,1288891,964795,1340124,1101356},
    {Sid("npc-infected-clicker-2"),Clicker,1288887,964791,1391905,1008178},
    {Sid("npc-infected-shambler-2"),Sid("infected-shambler"),1288889,964793,1388424,1148560},
    {Sid("npc-infected-super-stalker-3"),bi::SpecialType,657604,938081,1507676,1028062},
    // Archived captain and four guards with direct combat evidence. The rig,
    // descriptors and missing host generations are simulation inputs.
    {bi::Captain,Sid("fixture-captain"),850,1836349,851,1836350,true},
    {1345268851896123768ULL,Sid("fixture-guard"),1472624,1836269,1472625,1879385,true},
    {5276235173946111660ULL,Sid("fixture-guard"),853,1836272,854,1894761,true},
    {5276238472480996293ULL,Sid("fixture-guard"),855,1836283,856,1836284,true},
    {5276236273457739871ULL,Sid("fixture-guard"),857,1836286,858,1925773,true}
};
constexpr Name assaultNames[]{
    {extras[0].id,Clicker,209614,290060,209615,290061},
    {extras[1].id,Clicker,209619,290065,209620,290066},
    {extras[2].id,Clicker,209623,290069,209624,290070}
};
inline void Human(const Name& name,bi::Room& room,bi::Row& row){
    if(!name.human)return;
    room.sub=bi::Resort;row.signature.npcClass=0x2badd30;row.skeleton=171;
}
enum class Change {Stay,Move,NewSlot,NewGeneration,Respawn,Dead,OtherId};
// The oracle knows only the script of physical events. Neither discovery, a
// delayed poll, nor a packet renews a retired life. Addresses are irrelevant.
struct Model {
    Change change;
    unsigned delay;
    bool Owns(unsigned elapsed)const{return elapsed<delay||change==Change::Stay||change==Change::Move;}
};
inline void Host(Fixture& f,const nr_enemy::Link& link,const nr_enemy::View& original,bool expected){
    en::PoseActors actors{},commands{};en::Sources sources{};
    unsigned mapped{},count{},seen{};
    const auto before=en::channel.captures.load();
    en::CaptureHost(f,link,link.at,actors,mapped,commands,count,sources,seen,Guest.scope);
    Check(mapped==unsigned(expected)&&seen==mapped&&!count&&en::channel.captures==before+mapped&&
          (!mapped||(actors[0].actor==f.current.actor&&actors[0].handle==original.enrolledHandle&&
          actors[0].generation==original.enrolledGeneration)),"script capture, source and actor must belong to the enrolled life");
    const auto map=anim::Mapping(f.current,original.key,Guest.scope,original.peerId);
    en::CaptureCommandRoot(map,{},link.at,123);
    Check(en::channel.captures==before+2*mapped,"independent command capture rechecks the live body");
    en::book.ObserveHostGeneration(original,f.current.generation,link.at);
    Check(en::book.TrialAt(original.slot).observedHostGeneration==original.enrolledGeneration,
          "a replacement cannot change the recorded host generation");
}
inline void Receive(const nr_enemy::View& original,Id sequence,unsigned source,bool expected){
    nr_enemy::Packet packet{};packet.kind=nr_enemy::Kind::BoundMotion;packet.host=true;
    auto& s=packet.sample;s.sourceId=original.peerId;s.targetId=original.key.id;s.sourceGeneration=source;
    s.hostBoot=Guest.host;s.joinBoot=Guest.guest;s.run=Guest.run;s.encounter=Guest.encounter;
    s.spawner=original.key.spawner;s.sequence=sequence;s.capturedUs=static_cast<unsigned>(sequence);
    s.poseReady=true;s.look=11;
    Check(en::CurrentMotionBody(packet)==expected,"shared motion cache checks the destination before admission");
    // Invoke the second check independently, even if the cache rejected this packet.
    hr::Receive(s,Guest.scope,anim::Micros(),nullptr);
    const auto& state=hr::slots[original.slot];
    const auto* latest=state.stream.Latest();
    Check((latest&&latest->sequence==sequence&&state.lastSequence==sequence)==expected,
          "a packet between roster refreshes cannot enter a replacement's history");
    if(!expected)Check(!latest&&!hr::bodies[original.slot].load().handle,"withdraw the stale mapping and history");
}
inline void RunSet(std::span<const Name> cases,bool assault){
    const auto scope=en::scopeVersion.exchange(Guest.scope);
    const auto all=standalone::host_timing::humanAllStates.exchange(true);
    const auto motion=en::requestHostMotion.exchange(true);
    const auto hosting=anim::host.exchange(false);
    const auto practice=native_join::practiceProfile.exchange(false);
    const auto image=mem::game;
    std::array<mem::Handle,2> seats{};
    mem::game=reinterpret_cast<Id>(seats.data())-0x41227b0;
    standalone::infected_archetype::registry.Begin(Guest.scope);
    // Link resets the encounter but the shared roster retains its last poll time.
    Id tick=(Id{1}<<50)+(assault?(Id{1}<<32):0),sequence=0;
    unsigned schedules{},prefixes{},rejected{},accepted{};
    for(const auto& name:cases)for(bool host:{false,true})
    for(const auto change:{Change::Stay,Change::Move,Change::NewSlot,Change::NewGeneration,Change::Respawn,Change::Dead,Change::OtherId})
    for(unsigned step:{50u,55u,63u,75u,100u,125u,200u})for(unsigned delay=1;delay<=200;++delay){
        tick+=1000;const Model model{change,delay};
        Fixture f;f.human=name.human;Scene scene;scene.roster=&en::book;
        const unsigned gen=host?name.host:name.guest,next=host?name.nextHost:name.nextGuest;
        f.Set(f.first,false,name.id,gen);
        scene.handle=reinterpret_cast<Id>(f.original.data());scene.generation=gen;
        auto room=assault?RattlerRoom(host):Guest;room.hosting=host;
        nr_enemy::Link link{Guest.host,Guest.guest,Guest.run,Guest.encounter,tick,true,host,true};
        en::book.Link(0,false);Start(en::book,host);en::channel.LinkState(link);
        auto row=Draw(name.id,gen,name.type,false);row.body.handle=scene.handle;
        Human(name,room,row);Enroll(en::book,room,row,tick-10);
        ej::EnemyPage p{};p.role=host?ej::Role::Join:ej::Role::Host;
        p.sender=host?Guest.guest:Guest.host;p.receiver=host?Guest.host:Guest.guest;
        p.seq=Guest.run;p.epoch=Guest.encounter;p.serial=p.total=p.count=1;
        p.entries[0].id=name.id;p.entries[0].spawner=row.spawner;p.entries[0].flags=ej::EnemyAlive;
        en::book.Receive(p,tick-1);scene.Frame(tick);
        const auto original=en::book.Local(name.id);
        Check(original.alive&&original.peerAlive&&original.paired&&original.enrolledHandle==scene.handle&&
              original.enrolledGeneration==gen,"motion test starts on the enrolled life");
        const bi::Candidate chained{name.id,scene.handle,gen};
        if(bi::RattlerKey(row.spawner,name.id)){
            if(bi::Freed(Guest.scope,chained))bi::freed[bi::NameIndex(name.id)]=bi::Release{};
            Check(!bi::MayMove(row.spawner,Guest.scope,chained),"nobody moves a body that is still chained");
            bi::Free(Guest.scope,chained,tick);
        }
        bool changed=false;
        for(unsigned elapsed=0;;elapsed+=step){
            if(!changed&&elapsed>=delay){
                changed=true;
                const bool respawn=change==Change::Respawn||change==Change::Dead;
                const bool slot=respawn||change==Change::NewSlot;
                const bool moved=respawn||change==Change::Move;
                scene.generation=respawn||change==Change::NewGeneration?next:gen;
                scene.dead=change==Change::Dead;
                f.Set(moved?f.second:f.first,slot,change==Change::OtherId?name.id+1:name.id,scene.generation);
                scene.handle=reinterpret_cast<Id>((slot?f.replacement:f.original).data());
                if(respawn||change==Change::NewSlot||change==Change::NewGeneration){
                    auto again=Draw(name.id,scene.generation,name.type,false);again.body.handle=scene.handle;
                    Human(name,room,again);Enroll(en::book,room,again,tick+elapsed);
                    Check(!again.registered,"a new observation does not enroll into an occupied name");
                }
            }
            const bool expected=model.Owns(elapsed);
            link.at=tick+elapsed;en::channel.LinkState(link);
            if(!host&&elapsed)Receive(original,++sequence,name.host,expected);
            if(elapsed)scene.Frame(link.at);
            if(host)Host(f,link,original,expected);
            else{
                hr::Roster(f,link,Guest.scope,true);
                hr::Body body{};anim::Map map{};
                hr::ForActor(f.current.actor,body,map);
                if(expected)Check(body.human==name.human,"named bodies use the verified movement family");
                Check(bool(map.actor)==expected&&(!expected||map.actor==f.current.actor),"guest follows relocation only");
                Receive(original,++sequence,name.host,expected);
            }
            ++prefixes;if(expected)++accepted;else ++rejected;
            if(elapsed>=200)break;
        }
        ++schedules;
    }
    Fixture empty;hr::Roster(empty,{},Guest.scope,false);
    en::channel.Reset();en::book.Link(0,false);mem::game=image;
    en::scopeVersion=scope;en::requestHostMotion=motion;anim::host=hosting;native_join::practiceProfile=practice;
    standalone::infected_archetype::registry.Begin(0);
    standalone::host_timing::humanAllStates=all;
    Check(schedules==19600*cases.size()&&accepted&&rejected,"all service intervals and replacement delays covered");
    std::cout<<(assault?"PASS Rattler movement model ":"PASS boss infected independent movement model ")<<schedules<<" schedules "<<prefixes<<" prefixes "
             <<accepted<<" original or moved "<<rejected<<" rejected\n";
}
inline void Run(){RunSet(names,false);RunSet(assaultNames,true);}
}
