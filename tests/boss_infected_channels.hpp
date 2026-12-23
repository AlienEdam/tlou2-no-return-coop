#pragma once
#include "boss_infected_motion.hpp"
#include "rescue_camera_target.hpp"
#include "../src/melee_script.hpp"
#include "../src/enemy_wound_bindings.hpp"

namespace boss_infected_tests::channels {
namespace en=standalone::enemies;
namespace gc=standalone::guest_combat;
namespace mem=native_join::native;
namespace ew=standalone::enemy_wounds;
namespace hits=standalone::hits;
namespace audio=standalone::r15_host_audio;

// All work was queued on the original living row. The oracle is a script of
// physical changes and their position in the order, independent of game reads.
enum class Event {Movement,Melee,Hit,Death,Stun,Audio};
enum class Change {Stay,Relocate,NewSlot,NewGeneration,ReuseAddress,NewBody,Missing};
struct Body {
    alignas(16) std::array<std::byte,0x680> data{};
    Id Address()const{return reinterpret_cast<Id>(data.data());}
    template<class T> void Put(unsigned offset,T v){std::memcpy(data.data()+offset,&v,sizeof(v));}
};
struct World {
    Body first{},second{};
    std::array<Id,2> original{},other{};
    alignas(16) std::array<std::byte,0x60> health{};
    nr_enemy::View row{};
    nr_enemy::Binding binding{};
    Id Slot()const{return reinterpret_cast<Id>(original.data());}
    void Set(Change change,Id id,unsigned gen,unsigned next){
        original[1]=other[1]=0;binding={};
        if(change==Change::Missing)return;
        const bool replaced=change==Change::NewBody||change==Change::ReuseAddress;
        auto& body=(change==Change::Relocate||change==Change::NewBody)?second:first;
        auto& slot=(change==Change::NewSlot||replaced)?other:original;
        const auto life=(change==Change::NewGeneration||replaced)?next:gen;
        slot[1]=body.Address();
        body.Put(0x80,reinterpret_cast<Id>(slot.data()));body.Put(0x94,life);body.Put(0xc0,id);
        body.Put(0x610,reinterpret_cast<Id>(health.data()));
        binding={body.Address(),1,1,1,1,id,11,life};
    }
    bool Current(const hits::Event&)const{return true;}
    nr_enemy::View Row(const hits::Target&)const{return row;}
    nr_enemy::Binding Find(Id)const{return binding;}
};
inline void Orders(std::span<const motion::Name> cases,bool assault){
    using enum Change;
    const auto image=mem::game,version=en::scopeVersion.exchange(Guest.scope);
    std::array<mem::Handle,2> seats{};
    mem::game=reinterpret_cast<Id>(seats.data())-0x41227b0;
    const auto active=en::worldActive.exchange(true),allowed=native_join::shared.actorAllowed.exchange(true);
    World player;
    player.Set(Stay,700,21,22);
    const auto own=gc::Identify(player.binding.actor);
    seats[0]=own.handle;
    const hits::Scope room{Guest.host,Guest.guest,Guest.run,Guest.encounter};
    const auto copies=std::make_unique<gc::ProtectedCopies>();
    const auto pins=std::make_unique<ew::Pins>();
    standalone::infected_archetype::registry.Begin(Guest.scope);
    unsigned schedules{},accepted{},rejected{};
    // Link resets the encounter but the shared roster retains its last poll time.
    Id tick=(Id{1}<<51)+(assault?(Id{1}<<32):0);
    for(const auto& name:cases)for(bool host:{false,true}){
        World world;
        const auto gen=host?name.host:name.guest,next=host?name.nextHost:name.nextGuest;
        const auto hp=reinterpret_cast<Id>(world.health.data());
        const auto base=mem::game;
        mem::Write(hp,base+gc::HealthVtable);mem::Write(hp+0x40,50);mem::Write(hp+0x4c,100);
        world.Set(Stay,name.id,gen,next);
        auto arena=Guest;arena.hosting=host;
        en::book.Link(0,false);Start(en::book,host);
        auto born=Draw(name.id,gen,name.type,false);born.body.handle=world.Slot();
        if(assault)arena=RattlerRoom(host);
        motion::Human(name,arena,born);
        Enroll(en::book,arena,born,tick-10);
        if(assault&&host)bi::PublishRoot(Guest.scope,born.body,tick,true);
        ej::EnemyPage p{};p.role=host?ej::Role::Join:ej::Role::Host;
        p.sender=host?Guest.guest:Guest.host;p.receiver=host?Guest.host:Guest.guest;
        p.seq=Guest.run;p.epoch=Guest.encounter;p.serial=p.total=p.count=1;
        p.entries[0].id=name.id;p.entries[0].spawner=born.spawner;p.entries[0].flags=ej::EnemyAlive;
        en::book.Receive(p,tick-1);
        Scene scene;scene.roster=&en::book;scene.generation=gen;scene.handle=world.Slot();scene.Frame(tick);
        const auto v=world.row=en::book.Local(name.id);
        Check(v.key&&v.paired&&v.alive&&v.peerAlive&&!v.friendly,"queued on a paired named body");
        nr_enemy::Link link{Guest.host,Guest.guest,Guest.run,Guest.encounter,tick,true,host,true};
        nr_enemy::CameraReadFixture::Seed(en::channel,link);
        hits::Event hit{};hit.scope=room;hit.target={v.key.spawner,v.key.occurrence,name.id,name.id};
        gc::GuestWoundTarget target{world,base,static_cast<gc::HealthDamage>(nullptr)};
        std::array order{Event::Movement,Event::Melee,Event::Hit,Event::Death,Event::Stun,Event::Audio};
        do{
            for(const auto change:{Stay,Relocate,NewSlot,NewGeneration,ReuseAddress,NewBody,Missing})
            for(unsigned cut=0;cut<=order.size();++cut){
                ++schedules;
                world.Set(Stay,name.id,gen,next);
                for(unsigned i=0;i<=order.size();++i){
                    if(i==cut)world.Set(change,name.id,gen,next);
                    if(i==order.size())break;
                    const bool expected=i<cut||change==Stay||change==Relocate;
                    const auto& b=world.binding;
                    const auto who=gc::Identify(b.actor);
                    const auto check=[&](bool pass,const char* why){Check(pass==expected,why);};
                    switch(order[i]){
                    case Event::Movement:{
                        if(host){
                            const auto before=en::channel.captures.load();
                            const auto map=standalone::enemy_animation::Mapping(b,v.key,Guest.scope,v.peerId);
                            en::CaptureCommandRoot(map,{},tick+1+i,100+schedules);
                            check(en::channel.captures!=before,"outbound command root");
                        }else{
                            nr_enemy::Packet packet{};packet.kind=nr_enemy::Kind::BoundMotion;packet.host=true;
                            auto& s=packet.sample;s.sourceId=s.targetId=name.id;s.run=Guest.run;s.encounter=Guest.encounter;
                            s.spawner=v.key.spawner;s.occurrence=v.key.occurrence;
                            check(en::CurrentMotionBody(packet),"incoming motion before history");
                        }
                        break;
                    }
                    case Event::Melee:{
                        const standalone::r97_melee::ActorPair pair{own,who,player.binding.actor,b.actor,v};
                        check(pair.Live(0),"melee publication and playback");
                        check(en::FindActor(who).key==v.key,"physical action capture");
                        break;
                    }
                    case Event::Hit:{
                        copies->Select({});copies->Select(room);copies->Remember(room,v,who);
                        check(copies->Find(room,who)==v.key,"first guest contact cannot bind a replacement");
                        check(target.Read(hit,{}).state==standalone::host_wounds::State::Alive,"incoming health target");
                        break;
                    }
                    case Event::Death:
                        check(en::book.ScriptBody(v.key,who.handle.generation,who.handle.slot).valid,"death occurrence lookup");
                        break;
                    case Event::Stun:{
                        namespace by=standalone::bystander;
                        standalone::clicker_reaction::Row stun{};
                        stun.key={room,hit.target,schedules,host};stun.host=host;stun.body=b.actor;
                        check(by::native::ShooterBound(stun,who),"outbound stun witness");
                        // Even a first receipt whose local stamp agrees with the replacement
                        // needs the body that was enrolled before the gap.
                        stun.key.hostOrigin=!host;
                        stun.appliedTo={v.key.book,who.handle.generation,who.handle.slot,hp};
                        stun.local.generation=stun.peer.generation=gen;
                        standalone::wd::Probe probe{};
                        const by::clips::Script script{};
                        const by::native::knee::Adapter adapter{script,link,stun,who,b.actor,Guest.scope,tick,probe};
                        check(adapter.Bound(),"incoming stun request");
                        const auto live=standalone::r15_audio::identity::BodyOf(b.actor);
                        check(ew::BindContact(*pins,v,link,live,schedules)==ew::Decision::Presented,"wound capture");
                        ew::Body out{};
                        check(ew::CurrentBody(*pins,v,schedules,out,[&](Id){return b;})==ew::Decision::Presented,"wound playback");
                        break;
                    }
                    case Event::Audio:
                        check(audio::Lookup(own,who,tick+i).key==v.key,"outgoing contact sound");
                        check(en::AudioBody(v,b)!=0,"incoming enemy sound");
                        break;
                    }
                    if(expected)++accepted;else ++rejected;
                }
            }
        }while(std::next_permutation(order.begin(),order.end()));
        tick+=1000;
    }
    en::book.Link(0,false);en::channel.Reset();en::scopeVersion=version;mem::game=image;
    en::worldActive=active;native_join::shared.actorAllowed=allowed;
    standalone::infected_archetype::registry.Begin(0);
    Check(schedules==70560*cases.size()&&accepted+rejected==schedules*6,"every channel permutation and change boundary");
    std::cout<<(assault?"PASS Rattler six channels ":"PASS boss infected six channels ")<<schedules<<" orders "<<accepted<<" original or relocated "<<rejected<<" refused\n";
}

// Exercise the actual order service, including a change inside the life read.
// Missing evidence may recover. A readable conflict is final even if the
// original later returns at its old address.
struct Changing : Scene {
    enum class Swap {None,Slot,Generation,Both,Missing};
    Swap event{};
    bool during{};
    void ChangeBody(){
        if(event==Swap::Slot||event==Swap::Both)handle+=8;
        if(event==Swap::Generation||event==Swap::Both)++generation;
        if(event==Swap::Missing)handle=0;
        event=Swap::None;
    }
    ej::EnemyReading ReadEnemy(Id id){
        const auto read=Scene::ReadEnemy(id);
        if(during)ChangeBody();
        return read;
    }
    ej::EnemyReading ReadEnemyLife(Id id){return ReadEnemy(id);}
    void Step(Id at){now=at;roster->AfterStandaloneFrame(*this,ej::VmCallSite,1);}
};
inline void Deaths(std::span<const motion::Name> group,bool assault){
    using enum Changing::Swap;
    unsigned cases{};
    for(const auto& name:group)for(bool host:{false,true})for(bool held:{false,true})
    for(bool during:{false,true})for(bool dead:{false,true})for(auto swap:{None,Slot,Generation,Both,Missing})
    for(unsigned delay:{50u,100u,150u,199u,200u,201u,250u}){
        if((host&&(held||delay<200))||(held&&delay<=50))continue;
        const auto gen=host?name.host:name.guest;
        auto roster=std::make_unique<bi::Book>();Start(*roster,host);
        auto arena=Guest;arena.hosting=host;
        auto row=Draw(name.id,gen,name.type,false);
        if(assault)arena=RattlerRoom(host);
        motion::Human(name,arena,row);
        Enroll(*roster,arena,row,900);
        Changing game;game.roster=roster.get();game.generation=gen;game.Step(1000);
        ej::EnemyPage p{};p.role=host?ej::Role::Join:ej::Role::Host;
        p.sender=host?Guest.guest:Guest.host;p.receiver=host?Guest.host:Guest.guest;
        p.seq=Guest.run;p.epoch=Guest.encounter;p.serial=p.total=p.count=1;
        auto& e=p.entries[0];e.id=name.id;e.spawner=row.spawner;e.flags=ej::EnemyAlive;
        roster->Receive(p,1010);game.Step(1200);
        if(!host){
            e.flags=ej::EnemyDead;++p.serial;roster->Receive(p,1205);
            Check(roster->Local(name.id).peerKilled,"host order addressed to the enrolled guest");
        }
        if(held){game.holding=true;game.Step(1250);game.holding=false;}
        game.dead=dead;game.event=swap;game.during=during;
        if(!during)game.ChangeBody();
        game.Step(1200+delay);
        const auto v=roster->Local(name.id);
        const bool original=swap==None;
        Check(v.killed==(original&&dead)&&!v.guestDeathReported,"only original native zero confirms the death");
        Check(game.issues==unsigned(original&&!dead&&!host),"only an original living guest can receive a request");
        if(!original){
            Check(v.alive==(swap==Missing),"unknown is deferred and confirmed replacement retired");
            game.handle=row.body.handle;game.generation=gen;game.dead=true;game.Step(1700);
            Check(roster->Local(name.id).killed==(swap==Missing),"only a deferred reading may recover");
        }
        ++cases;
    }
    std::cout<<(assault?"PASS Rattler ":"PASS boss infected ")<<cases<<" held, missing and changed life reads on both seats\n";
}
inline void Resort(){
    static_assert(bi::Captain==5491210265261420448ULL);
    auto room=Guest;room.sub=bi::Resort;
    bi::Census census;census.Activate(room);
    const auto place=bi::Context(room.node,room.sub,6,41,true,true);
    Check(census.Accepts(room.scope,2)&&!census.Accepts(room.scope,1)&&
          place==bi::Encounter{room.node,bi::Resort,41,6}&&place.Matches(6)&&!place.Matches(7)&&
          !bi::Context(room.node,room.sub,0,41,true,true).start&&
          !bi::SupportedRoom(Sid("t2r-assault"),bi::Resort),"human offers only at the signed Resort Farm start");
    const auto trace=standalone::trace_options::wave;standalone::trace_options::wave=false;
    for(const auto& name:motion::names)if(name.human){
        const auto row=Draw(name.id,name.guest,name.type,false);
        census.Draw(room.scope,row.body,173644078,2);
        Check(census.UniqueName(room,row.body),"one physical owner per name");
        const auto key=bi::NamedKey(room.sub,name.id,name.type,0x2badd30,171);
        Check(key&&key!=bi::NamedKey(room.sub,name.id,name.type,0x2badd30,172)&&
              key!=bi::NamedKey(room.sub,name.id,name.type+1,0x2badd30,171)&&
              !bi::NamedKey(room.sub,name.id,name.type,0x2b9e658,171)&&
              standalone::infected_archetype::registry.Find(key)==standalone::infected_archetype::Kind::Unknown,
              "both peers must agree on the human descriptor and rig");
    }
    Check(census.Copy().count==5,"trace-off gameplay offers");
    standalone::trace_options::wave=trace;
    const auto& attacker=motion::names[5];
    census.Offer(room.scope,{attacker.id,0x8100,1879385},false,173686343);
    Check(!census.UniqueName(room,{attacker.id,0x8000,1836269}),"two names cannot share the later struggle");
    auto book=std::make_unique<bi::Book>();Start(*book);
    for(Id id:{1345272150431008401ULL,11024872865724605127ULL,7793544255646298675ULL,11024873965236233338ULL}){
        auto unknown=Draw(id,10,0,false);
        bi::Admit(*book,room,unknown,173644078);
        Check(!book->Local(id).key,"a draw without human type and rig is not a guard");
    }
    using F=r15_awareness_fixture::EngagementPair;
    struct Emission{unsigned name;Id tick;};
    for(const auto& fire:{Emission{7,173687062},Emission{8,173707953},Emission{8,173715000},Emission{7,173727625}}){
        const auto& name=motion::names[fire.name];
        const auto key=bi::NamedKey(room.sub,name.id,name.type,0x2badd30,171);
        auto f=std::make_unique<F>();
        f->host.target=f->guest.target={key,name.id,name.id,0};
        f->host.npc.id=f->guest.npc.id=name.id;
        f->host.npc.generation=name.host;f->guest.npc.generation=name.guest;
        auto owner=[&](Id tick){return f->p2.authority.GuestWeapon(F::Link(false,tick),F::GuestScope,f->guest,tick);};
        Check(!owner(fire.tick-500),"unowned guest keeps physical fire");
        f->Read(fire.tick-380);
        f->p1.authority.ObserveHost(F::Link(true,F::H),F::HostScope,F::HostSlot,f->host,F::H,true,{},r67_weapons::Revolver);
        f->Round(F::H,fire.tick-380);f->Round(F::H+190,fire.tick-190);
        Check(owner(fire.tick)==r67_weapons::Revolver&&!owner(fire.tick+1200),"one guest suppression under fresh host ownership only");
        ++f->guest.npc.generation;Check(!owner(fire.tick),"a later name cannot inherit weapon control");
    }
    for(unsigned index:{5u,6u,8u}){
        const auto& n=motion::names[index];auto row=Draw(n.id,n.guest,n.type,false);
        motion::Human(n,room,row);bi::Admit(*book,room,row,173644078);
        const auto v=book->Local(n.id);
        Check(v.key&&v.AdmitsBody(n.id,row.body.handle,n.guest)&&!v.AdmitsBody(n.id,row.body.handle,n.nextGuest),
              "contacts 197 and 198 and struggle 67/68 never migrate to a later occupant");
    }
    std::cout<<"PASS r782 Resort Farm captain, four guards, four guest emissions, contacts 197/198 and changed struggle name\n";
}
inline void SwitchRooms(){
    bi::Census census;
    auto room=Guest;
    for(const auto sub:{bi::Theater,bi::Rattler,bi::Resort,bi::Theater}){
        room=sub==bi::Rattler?RattlerRoom():Guest;
        room.sub=sub;
        census.Activate(room);
        const auto scope=room.scope;
        Check(census.Active(scope,bi::Theater)==(sub==bi::Theater),"only Theater can start extra arrivals");
        census.Draw(scope,{bi::Names[0],10,1},100,1);
        census.Draw(scope,{bi::Special,11,1},101,1);
        census.Draw(scope,{bi::Captain,12,1},102,2);
        census.Draw(scope,{bi::Names[1],13,1},103,0);
        const auto snap=census.Copy();
        Check(snap.count==(sub==bi::Theater?2u:1u)&&snap.rows[0].body.id==(sub==bi::Resort?bi::Captain:bi::Names[0]),
              "room switches reset the list and apply both family and name filters");
    }
}
inline void Run(){
    SwitchRooms();
    Orders(motion::names,false);Deaths(motion::names,false);
    Orders(motion::assaultNames,true);Deaths(motion::assaultNames,true);
    Resort();
}
}
