#pragma once
#include "enemy_motion_writers.hpp"
#include "../src/human_melee_native.hpp"
#include "../src/melee_trace_calls.hpp"
#include "../src/player_hit_feedback_native.hpp"
#include "../src/bystander_native.hpp"
#include "../src/gunshot_draw_watch.hpp"
#include "../src/rendered_stage_native.hpp"
#include <chrono>

// Run in a dedicated offline process. The fixture supplies the original callees and
// their owned memory. Every observation enters through a production replacement.
namespace human_melee_hook_tests {
namespace hm=standalone::human_melee_trace;
namespace mt=standalone::melee_trace;
namespace pd=standalone::player_dodge;
namespace vr=standalone::victim_roots;
namespace en=standalone::enemies;
namespace em=standalone::enemy_motion;
namespace fb=standalone::player_feedback;
using U=std::uintptr_t;
template<class T> U Addr(T& x){return reinterpret_cast<U>(&x);}
template<class T> void Put(U address,const T& value){std::memcpy(reinterpret_cast<void*>(address),&value,sizeof value);}
template<unsigned N> struct Block {alignas(16) std::array<unsigned char,N> bytes{};U at(){return Addr(bytes);}};
inline constexpr U HumanId=70081,PeerId=70082,Spawn=70080,Move=0xe8abce0411ULL;
struct Fixture {
    NavigationActor physical{0,31},copy{1,32},human{2,33},action{3,34};
    Block<256> descriptor,cacheOwner,agent,data,humanMethods,track[2],art[2],clipData[2],hitEvent,hitCtl;
    Block<384> definition,inlineRows;
    Block<32> trackTable;
    Block<512> ctl[2],rig[2],resource[2],hierarchy[2];
    Block<96> reference,alignment[2];
    Block<64> roleProcess[2];
    Block<512> job,model,manager;
    U frame=20;bool drawEvidence=true;
    native::Handle actors[2]{};U bodies[2]{};
    bool half{},missing{},reject{},retireOnRelease{},lateBinding{},playerLate{},inlineTracks{},alias{};
    unsigned stocks{},rejections{},begins{},lookups{},alignments{},hits{},ends{},playerRole{},seat{};
    U base{};std::uint64_t sum{};
    Fixture* world{};
    unsigned index{},rosterSlot{};
    static inline thread_local Fixture* active{};
    U LocalId()const{return HumanId+2*index;}
    U Track(unsigned role){return inlineTracks?inlineRows.at()+0xa0*role:track[role].at();}
    U Spawner()const{return Spawn+index;}
    void Frame(U ptr,float x){
        Put(ptr,std::array<unsigned,2>{0x7fcccccc,0x7fcccccc});
        Put(ptr+0x10,std::array<float,8>{0,0,0,0,0,0,0,1});
        Put(ptr+0x30,std::array<float,4>{x,0,0,1});Put(ptr+0x40,std::array<float,4>{0,0,0,1});
    }
    explicit Fixture(Fixture* sharedWorld=nullptr,unsigned number=0):world(sharedWorld?sharedWorld:this),index(number){
        active=this;
        if(!sharedWorld){
            base=reinterpret_cast<U>(VirtualAlloc(nullptr,0x4270000,MEM_RESERVE,PAGE_NOACCESS));
            Check(base!=0,"reserve sparse fixture image");
            for(const auto rva:{0x2b9c020u+0xe90,0x41227b0u,0x4250bb8u})
                Check(VirtualAlloc(reinterpret_cast<void*>((base+rva)&~U{4095}),4096,MEM_COMMIT,PAGE_READWRITE)!=nullptr,"commit fixture data page");
            native::game=base;standalone::enemy_animation::game=base;
            Put(base+0x4250bb8,manager.at());Put(manager.at()+0x48,frame);
            Put(base+0x41227b0,physical.handle);Put(base+0x41227c0,copy.handle);
            Put(base+0x2b9c020+0xe90,base+0x4d1c90);
        }else base=sharedWorld->base;
        Put(human.Address()+0x1b0,model.at());Put(model.at()+0x48,static_cast<unsigned short>(0x0101));
        Put(job.at()+0x1b8,human.handle);Put(model.at()+0x50,frame);
        Put(human.Address(),base+0x2b9c020);
        Put(human.Address()+0x1bc8,agent.at());Put(agent.at()+8,data.at());Put(data.at()+0x28,ctl[1].at());
        Put(ctl[1].at(),humanMethods.at());Put(humanMethods.at()+0xe8,base+0x623810);
        Put(human.Address()+0xc0,LocalId());Put(human.Address()+0x1c0,rig[1].at());Frame(human.Address()+0x100,1.f);
        for(auto* p:{&physical,&copy}){
            Put(p->Address()+0x1b0,model.at());Put(p->Address(),base+standalone::tw_player_locator::PlayerVtable);Put(p->Address()+0x3108,ctl[0].at());
            Put(p->Address()+0xc0,U{37010}+p->handle.generation);
        }
        Put(ctl[0].at(),base+standalone::tw_player_paired::ControllerTable);
        Put(definition.at(),Move);Put(descriptor.at(),definition.at());
        Put(cacheOwner.at()+0x58,9u);
        Put(action.Address()+0xe90,standalone::human_state::native::DefinitionCache{definition.at(),cacheOwner.at(),1,0,9});
        for(unsigned i=0;i<2;++i){
            Put(definition.at()+0x68+8*i,track[i].at());Put(track[i].at()+0x20,Move+1+i);
            Put(art[i].at()+0x18,Move+1+i);Put(art[i].at()+0x38,clipData[i].at());
            Put(clipData[i].at()+4,64u);Put(clipData[i].at()+0x22,static_cast<unsigned short>(17));
            Put(rig[i].at()+0x28,resource[i].at());Put(resource[i].at()+0x50,hierarchy[i].at());
            Put(rig[i].at()+0xd8,hierarchy[i].at());Put(hierarchy[i].at()+4,64u);
            Put(rig[i].at()+0x40,std::array<float,16>{1,0,0,0,0,1,0,0,0,0,1,0,float(i),0,0,1});
            Frame(alignment[i].at(),float(i));Frame(descriptor.at()+0x50+i*0x50,float(i));
        }
        Frame(reference.at(),0);
        pd::original=&Stock;vr::stock=&pd::Commit;
        mt::original<mt::AnimBegin> =reinterpret_cast<void*>(&Begin);
        mt::original<mt::ChannelLocator> =reinterpret_cast<void*>(&Channel);
        mt::original<mt::ControllerEnd> =reinterpret_cast<void*>(&End);
        mt::original<mt::TakeHit> =reinterpret_cast<void*>(&Hit);
        mt::exactLookup=&Exact;mt::tableLookup=&Table;mt::roleLookup=&RoleAsset;fb::stockTick=&Tick;fb::stockHit=&PlayerHit;
        mt::original<mt::ControllerStart> =reinterpret_cast<void*>(&Start);
        mt::playerBoundDefinition=&GetDefinition;
        standalone::motion_writes::stockMatrix=&Matrix;
    }
    ~Fixture(){if(world==this)VirtualFree(reinterpret_cast<void*>(base),0,MEM_RELEASE);}
    void Link(bool host,std::span<Fixture*> group={}){
        Fixture* single=this;if(group.empty())group={&single,1};
        host_hit_fixture::Roster scene;const auto now=GetTickCount64();
        static U rosterClock=now-12*(ej::EnemyPollMs+2);
        scene.now=rosterClock+=ej::EnemyPollMs+2;
        const unsigned run=host?71u:72u;
        auto peer=std::make_unique<ej::EnemyBook>();
        const auto setup=[&](ej::EnemyBook& book,bool isHost,U id){
            book.Link(0,false);book.Configure(isHost?ej::Role::Host:ej::Role::Join,true,ej::EnemyFollow::Off);
            book.HostAuthority(true);book.Link(run,true);book.EnterStandaloneEncounter();
            for(const auto* f:group)book.Spawned(f->Spawner(),29,id+2*f->index,scene.now-10);
            book.AfterStandaloneFrame(scene,ej::VmCallSite,1);
        };
        setup(en::book,host,HumanId);setup(*peer,!host,PeerId);
        ej::EnemyPage page;const U mine=host?901:902,theirs=host?902:901;
        Check(en::book.Build(scene.now,true,mine,theirs,page)&&peer->Build(scene.now,true,theirs,mine,page),"build paired rosters");
        en::book.Receive(page,scene.now);scene.now=rosterClock+=ej::EnemyPollMs+2;en::book.AfterStandaloneFrame(scene,ej::VmCallSite,1);
        const auto v=en::book.TrialView(Spawn,0);
        if(!(v.paired&&v.peerAlive&&v.alive&&!v.friendly)){
            std::cerr<<"fixture roster host="<<host<<" run="<<v.key.run<<" encounter="<<v.key.encounter<<" id="<<v.key.id
                     <<" peer="<<v.peerId<<" paired="<<v.paired<<" localAlive="<<v.alive<<" peerAlive="<<v.peerAlive<<" friendly="<<v.friendly<<"\n";
            throw std::runtime_error("mapped live human");
        }
        en::Sources sources{};unsigned count=0;
        for(auto* f:group){
            const auto live=en::book.TrialView(f->Spawner(),0);
            Check(live.paired&&live.peerAlive&&live.alive&&!live.friendly&&live.key.id==f->LocalId(),"each job owns a paired life");
            f->rosterSlot=live.slot;sources[count++]={live.key,f->human.Address(),f->human.handle.generation};
        }
        en::PublishSources(sources,count,host,en::scopeVersion.load(),now);
        nr_enemy::Link link{901,902,run,v.key.encounter,now,true,host,true};
        en::channel.Reset();en::channel.LinkState(link);
        nr_enemy::Packet offer{nr_enemy::Kind::Offer,!host,901,902,1,run,v.key.encounter};
        offer.capabilities=nr_enemy::CapAuthority;Check(en::channel.Receive(offer,now),"verified peer capability for the fixture link");
        en::worldActive=true;native_join::shared.actorAllowed=true;standalone::enemy_animation::host=host;
        if(!en::scopeVersion.load())en::scopeVersion=1;
        em::journal.SetRoom({901,902,run,v.key.encounter});
    }
    void Cast(unsigned role,unsigned slot){
        playerRole=role;seat=slot;auto& player=slot?world->copy:world->physical;
        const U playable=player.Address();Put(playable+0x3108,ctl[0].at());Put(playable+0x1b0,model.at());
        bodies[role]=playable;bodies[1-role]=human.Address();actors[role]=player.handle;actors[1-role]=human.handle;
        Put(ctl[0].at()+0x118,playable);Put(descriptor.at()+8,actors);Put(action.Address()+0x1108,actors);
        for(unsigned i=0;i<2;++i){Put(bodies[i]+0x1c0,rig[i].at());Frame(bodies[i]+0x100,float(i));}
        Put(hitEvent.at()+8,actors[0]);Put(hitCtl.at()+8,bodies[1]);
    }
    static void* __fastcall Exact(void* out,unsigned,U clip){
        auto& f=*active;++f.lookups;const unsigned i=unsigned(clip-Move-1-(f.alias?0x100:0));
        Put(reinterpret_cast<U>(out)+16,i<2&&!(i==1&&f.missing)?f.art[i].at():0);return out;
    }
    static U __fastcall Table(U,void* out,U clip){return reinterpret_cast<U>(Exact(out,0,clip));}
    static void* __fastcall RoleAsset(U,void* output,U clip){
        const U resolved=clip+(active->alias?0x100:0);
        if(clip==Move+1&&!active->alias)return mt::ExactLookupHook(output,64,resolved);
        return reinterpret_cast<void*>(mt::TableLookupHook(19,output,resolved));
    }
    static U __fastcall GetDefinition(U action){
        Check(action==active->action.Address(),"definition of published action");
        SetLastError(479);return active->definition.at();
    }
    static U __fastcall Begin(U process,U token,U actor,U definition,U track,U layer,U,float,U,U){
        auto& f=*active;++f.begins;std::array<U,3> output{};
        U action{},clip{};Put(token,DWORD{77});
        Check(native::Read(process+0x10,action)&&action==f.action.Address()&&native::Read(track+0x20,clip)&&
              definition==f.definition.at()&&layer!=clip&&actor==f.bodies[clip-Move-1],"retail role process and track inputs");
        mt::RoleLookupHook(19,output.data(),clip);
        return token;
    }
    static U __fastcall Start(U ctl,U action,U){
        auto& f=*active;Check(ctl==f.ctl[1].at()&&action==f.action.Address(),"stock NPC controller start");
        Put(ctl+0x18,f.action.handle);SetLastError(396);return 71;
    }
    static U* __fastcall Channel(U* out,U,const U* args,void*){
        auto& f=*active;++f.alignments;out[0]=f.alignment[args[1]-Move-1].at();return out;
    }
    static unsigned char __fastcall Hit(U,U,U,U){++active->hits;return 1;}
    static U __fastcall PlayerHit(U,U,U,U){++active->hits;return 83;}
    static void __fastcall Tick(U,U,float,float,float,unsigned char){
        auto& f=*active;
        if(f.playerRole==1)fb::Hit(f.bodies[1],f.bodies[0],f.hitEvent.at(),0);
        else mt::HitHook(f.hitCtl.at(),f.hitEvent.at(),0,0);
    }
    static U __fastcall End(U,unsigned char){
        auto& f=*active;++f.ends;Put(f.ctl[0].at()+0x130,native::Handle{});Put(f.ctl[1].at()+0x18,native::Handle{});
        if(f.retireOnRelease)Put(f.human.Address()+0x94,f.human.handle.generation+1);
        return 61;
    }
    static U __fastcall Stock(void* args){
        auto& f=*active;++f.stocks;Check(reinterpret_cast<U>(args)==f.descriptor.at(),"unchanged selected descriptor");
        if(f.reject){++f.rejections;SetLastError(472);return 0;}
        Put(f.ctl[0].at()+0x130,f.playerLate?native::Handle{}:f.action.handle);
        Put(f.ctl[1].at()+0x18,(f.half||f.lateBinding)?native::Handle{}:f.action.handle);
        for(unsigned i=0;i<2;++i){
            const U body=f.bodies[i],clip=Move+1+i;
            Put(f.roleProcess[i].at()+0x10,f.action.Address());
            Put(f.roleProcess[i].at()+0x20,i);
            DWORD token{};
            Block<96> roleReference{};
            f.Frame(roleReference.at(),0);
            Put(roleReference.at()+0x40,std::array<float,4>{0,1,0,0});
            Check(mt::BeginHook(f.roleProcess[i].at(),Addr(token),body,f.definition.at(),f.Track(i),
                0x3741217aca69b635ULL,i?roleReference.at():0,1,0,f.action.Address())==Addr(token)&&token==77,"stock layer token preserved");
            U id{};native::Read(body+0xc0,id);
            const U argv[]{id,clip,f.reference.at(),0,0x509903bb65ac341eULL,0x05fed8d7a1d8cf89ULL};
            U out[2]{};mt::HumanChannelHook(out,6,argv,nullptr);
        }
        SetLastError(472);return f.action.Address();
    }
    static void __fastcall Matrix(U dest,U source,bool){std::memcpy(reinterpret_cast<void*>(dest),reinterpret_cast<const void*>(source),64);}
    void WriterAndDraw(){
        namespace writes=standalone::motion_writes;
        const unsigned npc=1-playerRole;
        std::array<float,16> updated{};std::memcpy(updated.data(),reinterpret_cast<void*>(rig[npc].at()+0x40),64);
        updated[12]+=.25f;
        enemy_motion_tests::ReplayRead::frame=frame;enemy_motion_tests::ReplayRead::us=hm::native::Now();
        const auto setter=[&]{Put(human.Address()+0x130,updated[12]);return U{19};};
        const auto result=writes::AroundBody<enemy_motion_tests::ReplayRead>(human.Address(),writes::Input::World,
            "world position",base+standalone::retail::motion_writer::RootLocalPoseReturn,Addr(updated)+0x30,setter);
        Check(result==19,"the body setter returns its native result");
        writes::Publish(rig[npc].at()+0x40,Addr(updated),false);
        ++frame;Put(manager.at()+0x48,frame);Put(model.at()+0x50,frame);
        standalone::rendered_native::AfterJob(reinterpret_cast<void*>(job.at()));
        // Each fixture selection begins from the declared ground truth again.
        updated[12]=float(npc);Put(rig[npc].at()+0x40,updated);Frame(human.Address()+0x100,float(npc));
    }
    void Execute(unsigned route){
        constexpr std::array<vr::Commit,4> hooks{&pd::Commit,&vr::Natural,&vr::NaturalPhase,&vr::FromScript};
        const auto value=hooks[route](reinterpret_cast<void*>(descriptor.at()));
        Check(value==(reject?0:action.Address())&&GetLastError()==472,"stock return and last error on both settings");
        if(value&&drawEvidence){
            if(!seat&&!playerRole&&!half){
                namespace melee=standalone::r97_melee;
                const auto link=en::CurrentLink();const auto target=en::FindLocal(LocalId());
                const melee::ActorPair pair{standalone::guest_combat::Identify(bodies[0]),standalone::guest_combat::Identify(bodies[1]),bodies[0],bodies[1]};
                auto move=melee::ActionOf(target,link,Move,false,false);move.witnessedPair=true;
                melee::Published sent{};
                melee::Publish(sent,move,pair,0,link,en::scopeVersion.load(),GetTickCount64());
                Check(sent.move.episode!=0,"stock observation reached the production signed owner queue");
            }
            ++frame;Put(manager.at()+0x48,frame);Put(model.at()+0x50,frame);
            standalone::rendered_native::AfterJob(reinterpret_cast<void*>(job.at()));
            standalone::rendered_native::AfterSeat(bodies[playerRole],!seat);
            WriterAndDraw();
        }
        if(value){fb::Tick(value,0,.5f,0,1,0);mt::EndHook(ctl[1].at(),0);}
    }
};
inline void CorpseDriftStores(){
    auto journal=std::make_unique<hm::Journal>();
    const hm::Binding bound{{1,2,1,1,10,0,20,30},100,1,200};
    journal->Draw(bound,false,1,100,true,false,hm::Position{});
    journal->Draw(bound,false,2,200,false,false,hm::Position{});
    hm::Store store{};
    store.life=bound.life;store.handle=bound.handle;store.generation=bound.generation;store.rig=bound.rig;
    for(unsigned i=0;i<12;++i){
        store.first=store.last=i+3;store.begin=(i+2)*100+10;store.end=store.begin+5;
        journal->Writer(store);
        journal->Draw(bound,false,i+3,(i+3)*100,false,false,hm::Position{.02f*i,0,0});
    }
    hm::Batch seen;journal->Take(seen);
    Check(seen.stores.size()==8&&seen.stores.front().last==4&&seen.stores.back().last==11,
          "retain the first eight moving corpse frames with stores, skip the stationary frame");
    std::puts("PASS human corpse drift retains bounded writer evidence for small steps");
}
inline void Run(const char* dest){

    auto f=std::make_unique<Fixture>();
    f->Cast(1,0);
    const auto actor=standalone::guest_combat::Identify(f->human.Address());
    Put(f->ctl[1].at()+0x18,f->action.handle);
    const auto current=vr::HumanController(actor,f->human.Address());
    Check(current&&current->instance==f->action.Address()&&current->generation==f->action.handle.generation&&
        current->name==Move,"production human poll follows the committed actor controller");
    auto stale=f->action.handle;++stale.generation;Put(f->ctl[1].at()+0x18,stale);
    Check(!vr::HumanController(actor,f->human.Address()),"recycled human action handle cannot continue a stage");
    Put(f->ctl[1].at()+0x18,native::Handle{});
    Check(vr::HumanController(actor,f->human.Address())==vr::Action{},"empty and unreadable human controllers stay distinct");
    std::ofstream output(dest,std::ios::binary);
    const auto drain=[&](bool retain){em::journal.Drain([&](const std::string& line){if(retain)output<<line;return true;});};
    for(bool on:{false,true}){
        hm::native::Configure(on);const auto calls=f->stocks,hit=f->hits;
        if(on)CorpseDriftStores();
        for(bool host:{false,true}){
            f->Link(host);
            for(unsigned role=0;role<2;++role)for(unsigned seat=0;seat<2;++seat){
                f->Cast(role,seat);f->Execute(2*role+seat);
            }
            drain(on);
        }
        Check(f->stocks==calls+8&&f->hits==hit+8,"same eight selections and contacts on both settings");
    }
    f->Cast(0,0);f->half=true;f->missing=true;f->Execute(0);drain(true);
    f->half=false;f->missing=false;f->reject=true;f->Execute(0);drain(true);f->reject=false;
    Put(f->human.Address()+0x94,f->human.handle.generation+1);f->Execute(0);drain(true);
    Put(f->human.Address()+0x94,f->human.handle.generation);
    f->drawEvidence=false;f->reject=true;
    const auto pressure=[&](const char* suffix){
        std::ofstream log(std::string(dest)+suffix,std::ios::binary);
        em::journal.Drain([&](const std::string& line){log<<line;return true;});
        Check(log.good(),"saved protected lane fixture");
    };
    f->Execute(0);
    Put(f->human.Address(),f->base+0x2b9e658);
    for(unsigned i=0;i<hm::ActionLimit+32;++i){f->Execute(0);standalone::rendered_native::AfterSeat(f->physical.Address(),true);}
    Put(f->human.Address(),f->base+0x2b9c020);pressure(".background");
    for(unsigned i=0;i<hm::ActionLimit/2+8;++i)f->Execute(0);
    pressure(".overflow");
    const auto lossBegin=hm::native::Now();
    for(unsigned i=0;i<hm::ActionLimit/2+600;++i)f->Execute(0);
    const auto lossEnd=hm::native::Now();
    pressure(".ledger");
    std::ofstream bounds(std::string(dest)+".ledger-us");bounds<<lossBegin<<' '<<lossEnd;
    f->reject=false;
    constexpr unsigned groups=12,perGroup=16;
    const auto micros=[&](auto operation){
        double total{};
        for(unsigned k=0;k<groups;++k){
            drain(false);
            const auto start=std::chrono::steady_clock::now();
            for(unsigned i=0;i<perGroup;++i)operation();
            total+=std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-start).count();
        }
        drain(false);return total/(groups*perGroup);
    };
    for(bool on:{false,true}){
        hm::native::Configure(on);
        const double entry=micros([&]{f->Execute(0);});
        const auto frame=[&]{
            ++f->frame;Put(f->manager.at()+0x48,f->frame);Put(f->model.at()+0x50,f->frame);
            standalone::rendered_native::AfterJob(reinterpret_cast<void*>(f->job.at()));
            standalone::rendered_native::AfterSeat(f->physical.Address(),true);
            standalone::rendered_native::AfterSeat(f->copy.Address(),false);
        };
        const double ordinary=micros(frame);
        const auto result=pd::Commit(reinterpret_cast<void*>(f->descriptor.at()));
        Check(result==f->action.Address(),"protected frame fixture has a returned allocation");
        const double activeFrame=micros(frame);
        mt::EndHook(f->ctl[1].at(),0);
        std::cout<<"r365 timing trace="<<on<<" iterations="<<groups*perGroup<<" us/full-entry="<<entry
                 <<" us/ordinary-frame="<<ordinary<<" us/active-frame="<<activeFrame<<"\n";
    }
    Check(output.good()&&f->begins==2*(f->stocks-f->rejections)&&f->lookups==f->begins&&f->alignments==f->begins,
          "no extra stock lookups, animation starts, alignment queries or damage decisions");
    std::cout<<"PASS r365 human melee trace reaches stock native selections and both role lookups\n";
    hm::native::Configure(true);f->Link(true);f->Cast(0,0);f->lateBinding=true;
    drain(false);
    const auto scoped=[](hm::Probe hook,hm::Verdict why){
        return hm::humanProbes[static_cast<unsigned>(hook)][static_cast<unsigned>(why)].load();
    };
    const auto beginBefore=scoped(hm::Probe::Begin,hm::Verdict::Recorded);
    const auto alignmentBefore=scoped(hm::Probe::Channel,hm::Verdict::Recorded);
    const auto stockBefore=f->stocks;
    const auto action=pd::Commit(reinterpret_cast<void*>(f->descriptor.at()));
    Check(action==f->action.Address()&&f->stocks==stockBefore+1&&GetLastError()==472,"stock selection returned once before binding");
    Check(scoped(hm::Probe::Begin,hm::Verdict::Recorded)==beginBefore+2&&
          scoped(hm::Probe::Channel,hm::Verdict::Recorded)==alignmentBefore+2,
          "both ordered participants attributed during the stock constructor");
    std::cout<<"PASS r376 watched begin and alignment on both human melee roles before second controller publication\n";
    hm::Batch before;hm::journal.Take(before);
    const auto returned=std::find_if(before.actions.begin(),before.actions.end(),[](const auto& r){return r.event==hm::Event::Returned;});
    Check(returned!=before.actions.end()&&returned->roles[0].allocation==action&&!returned->roles[1].allocation,"second role still empty at return");
    Check(returned->constructorYaw&&(*returned->constructorYaw)[0]==0.f&&(*returned->constructorYaw)[1]==0.f,
          "observed both forwarded descriptor headings");
    unsigned clips{};
    for(const auto& r:before.actions)if(r.event==hm::Event::Clip){
        const unsigned i=r.actor==f->bodies[0]?0:1;
        Check(r.result==action&&r.resultGeneration==returned->resultGeneration&&r.clip==Move+1+i&&r.roles[i].resource==2,
              "retail role-process action, authored track clip and stock resource");
        Check(r.begin.hasReference==(i!=0)&&(i ? r.beginReferenceYaw&&std::abs(*r.beginReferenceYaw-180.f)<.001f : !r.beginReferenceYaw),"stock role reference distinguishes a half turn from missing");
        ++clips;
    }
    Check(clips==2,"two independent performer starts");
    f->WriterAndDraw();
    hm::Batch waiting;hm::journal.Take(waiting);
    Check(!waiting.drops[hm::BindingLost]&&std::none_of(waiting.actions.begin(),waiting.actions.end(),
        [](const auto& r){return r.event==hm::Event::FirstDraw||r.event==hm::Event::Bound;}),"readable empty controller awaits stock binding");
    Check(mt::StartHook(f->ctl[1].at(),action,0)==71&&GetLastError()==396,"stock controller result and error preserved");
    f->WriterAndDraw();
    hm::Batch after;hm::journal.Take(after);
    Check(std::count_if(after.actions.begin(),after.actions.end(),[&](const auto& r){
        return r.event==hm::Event::Bound&&r.call==returned->call&&hm::BothBound(r);})==1&&
        std::any_of(after.actions.begin(),after.actions.end(),[&](const auto& r){
        return r.event==hm::Event::FirstDraw&&r.call==returned->call&&hm::BothBound(r);}),"late binding and first bound draw witnessed once");
    std::cout<<"PASS r367 retail role process, track, layer token and deferred second controller binding\n";
    mt::EndHook(f->ctl[1].at(),0);drain(false);
    f->lateBinding=false;f->playerLate=f->inlineTracks=f->alias=true;f->Cast(1,0);
    Put(f->definition.at()+0x120,f->trackTable.at());Put(f->trackTable.at()+8,f->inlineRows.at());
    for(unsigned i=0;i<2;++i){
        Put(f->Track(i)+0x20,Move+1+i);Put(f->art[i].at()+0x18,Move+1+i+0x100);
    }
    U selectedClip{};
    Put(f->track[0].at()+0x20,Move+99);
    Check(vr::HumanRoleClip(f->definition.at(),0,selectedClip)&&selectedClip==Move+1,
          "human playback and capture select the same inline authored role");
    Put(f->track[0].at()+0x20,Move+1);
    Check(pd::Commit(reinterpret_cast<void*>(f->descriptor.at()))==action,"stock inline-track selection");
    hm::Batch inlineEvents;hm::journal.Take(inlineEvents);
    Check(std::count_if(inlineEvents.actions.begin(),inlineEvents.actions.end(),[&](const auto& r){
        return r.event==hm::Event::Clip&&r.begin.track==f->Track(r.begin.role)&&r.begin.resolved==r.clip+0x100&&
               r.roles[r.begin.role].resource==2;})==2,"actor table resolved each authored role on its rig");
    Put(f->ctl[0].at()+0x130,f->action.handle);
    Check(mt::PlayerBoundDefinitionHook(action)==f->definition.at()&&GetLastError()==479,"stock player definition result and last error");
    hm::Batch playerEvidence;hm::journal.Take(playerEvidence);
    Check(std::count_if(playerEvidence.actions.begin(),playerEvidence.actions.end(),[&](const auto& r){
        return r.event==hm::Event::RoleBound&&r.actor==f->bodies[1]&&hm::BothBound(r);})==1&&
        std::count_if(playerEvidence.actions.begin(),playerEvidence.actions.end(),[](const auto& r){
        return r.event==hm::Event::Bound;})==1,"player role becomes bound at stock publication");
    std::cout<<"PASS r367 inline role tracks, resolved actor-table SIDs and delayed player publication\n";
    const auto count=[](hm::Probe hook,hm::Verdict reason){
        return hm::probes[static_cast<unsigned>(hook)][static_cast<unsigned>(reason)].load();
    };
    const auto arity=count(hm::Probe::Channel,hm::Verdict::Arity),outside=count(hm::Probe::TakeHit,hm::Verdict::NoDispatch);
    U outputSlot[2]{},args[]{f->LocalId(),Move+1,0,0,0,0};
    SetLastError(457);
    Check(mt::HumanChannelHook(outputSlot,5,args,nullptr)==outputSlot&&GetLastError()==457&&
        count(hm::Probe::Channel,hm::Verdict::Arity)==arity+1,"wrong arity counted after preserving stock call");
    Check(mt::HitHook(f->hitCtl.at(),f->hitEvent.at(),0,0)==1&&count(hm::Probe::TakeHit,hm::Verdict::NoDispatch)==outside+1,
          "hit receiver outside selected dispatch counted");
    const auto unread=count(hm::Probe::PlayerBind,hm::Verdict::Unreadable);
    Put(f->ctl[0].at()+0x130,native::Handle{1,f->action.handle.generation,0});
    Check(mt::PlayerBoundDefinitionHook(action)==f->definition.at()&&GetLastError()==479,"unreadable slot preserves stock evidence");
    hm::Batch damaged;hm::journal.Take(damaged);
    Check(count(hm::Probe::PlayerBind,hm::Verdict::Unreadable)==unread+1&&damaged.drops[hm::BindingLost]==1&&
        std::none_of(damaged.actions.begin(),damaged.actions.end(),[](const auto& row){return row.event==hm::Event::Bound;}),
        "unreadable published handle charges one scoped loss");
    Put(f->ctl[0].at()+0x130,f->action.handle);
    std::cout<<"PASS r367 native rejection counters and scoped unreadable binding preserve stock results\n";
}
}
