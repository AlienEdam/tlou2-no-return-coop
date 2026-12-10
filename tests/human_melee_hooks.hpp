#pragma once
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
inline constexpr U HumanId=37001,PeerId=37002,Spawn=37003,Move=0xe8abce0411ULL;
struct Fixture {
    NavigationActor physical{0,31},copy{1,32},human{2,33},action{3,34};
    Block<256> descriptor,definition,cacheOwner,agent,data,humanMethods,track[2],art[2],clipData[2],hitEvent,hitCtl;
    Block<512> ctl[2],rig[2],resource[2],hierarchy[2];
    Block<96> reference,alignment[2];
    Block<512> job,model,manager;
    U frame=20;bool drawEvidence=true;
    native::Handle actors[2]{};U bodies[2]{};
    bool half{},missing{},reject{};
    unsigned stocks{},begins{},lookups{},alignments{},hits{},ends{},playerRole{},seat{};
    U base{};std::uint64_t sum{};
    static inline Fixture* active{};
    void Frame(U ptr,float x){
        Put(ptr,std::array<unsigned,2>{0x7fcccccc,0x7fcccccc});
        Put(ptr+0x10,std::array<float,8>{0,0,0,0,0,0,0,1});
        Put(ptr+0x30,std::array<float,4>{x,0,0,1});Put(ptr+0x40,std::array<float,4>{0,0,0,1});
    }
    Fixture(){
        active=this;base=reinterpret_cast<U>(VirtualAlloc(nullptr,0x4270000,MEM_RESERVE,PAGE_NOACCESS));
        Check(base!=0,"reserve sparse fixture image");
        for(const auto rva:{0x2b9c020u+0xe90,0x41227b0u,0x4250bb8u})
            Check(VirtualAlloc(reinterpret_cast<void*>((base+rva)&~U{4095}),4096,MEM_COMMIT,PAGE_READWRITE)!=nullptr,"commit fixture data page");
        native::game=base;standalone::enemy_animation::game=base;
        Put(base+0x4250bb8,manager.at());Put(manager.at()+0x48,frame);
        Put(human.Address()+0x1b0,model.at());Put(model.at()+0x48,static_cast<unsigned short>(0x0101));
        Put(job.at()+0x1b8,human.handle);Put(model.at()+0x50,frame);
        Put(base+0x41227b0,physical.handle);Put(base+0x41227c0,copy.handle);
        Put(human.Address(),base+0x2b9c020);Put(base+0x2b9c020+0xe90,base+0x4d1c90);
        Put(human.Address()+0x1bc8,agent.at());Put(agent.at()+8,data.at());Put(data.at()+0x28,ctl[1].at());
        Put(ctl[1].at(),humanMethods.at());Put(humanMethods.at()+0xe8,base+0x623810);
        Put(human.Address()+0xc0,HumanId);
        for(auto* p:{&physical,&copy}){
            Put(p->Address(),base+standalone::tw_player_locator::PlayerVtable);Put(p->Address()+0x3108,ctl[0].at());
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
        mt::exactLookup=&Exact;mt::tableLookup=&Table;fb::stockTick=&Tick;
    }
    ~Fixture(){VirtualFree(reinterpret_cast<void*>(base),0,MEM_RELEASE);}
    void Link(bool host){
        host_hit_fixture::Roster scene;const auto now=GetTickCount64();scene.now=now-ej::EnemyPollMs-2;
        const unsigned run=host?71u:72u;
        auto peer=std::make_unique<ej::EnemyBook>();
        const auto setup=[&](ej::EnemyBook& book,bool isHost,U id){
            book.Link(0,false);book.Configure(isHost?ej::Role::Host:ej::Role::Join,true,ej::EnemyFollow::Off);
            book.HostAuthority(true);book.Link(run,true);book.EnterStandaloneEncounter();
            book.Spawned(Spawn,29,id,scene.now-10);book.AfterStandaloneFrame(scene,ej::VmCallSite,1);
        };
        setup(en::book,host,HumanId);setup(*peer,!host,PeerId);
        ej::EnemyPage page;const U mine=host?901:902,theirs=host?902:901;
        Check(en::book.Build(scene.now,true,mine,theirs,page)&&peer->Build(scene.now,true,theirs,mine,page),"build paired rosters");
        en::book.Receive(page,scene.now);scene.now=now;en::book.AfterStandaloneFrame(scene,ej::VmCallSite,1);
        const auto v=en::book.TrialView(Spawn,0);
        Check(v.paired&&v.peerAlive&&v.alive&&!v.friendly,"mapped live human");
        en::Sources sources{};sources[0]={v.key,human.Address(),human.handle.generation};
        en::PublishSources(sources,1,host,en::scopeVersion.load(),now);
        nr_enemy::Link link{901,902,run,v.key.encounter,now,true,host,true};
        en::channel.Reset();en::channel.LinkState(link);en::worldActive=true;native_join::shared.actorAllowed=true;standalone::enemy_animation::host=host;
        if(!en::scopeVersion.load())en::scopeVersion=1;
        em::journal.SetRoom({901,902,run,v.key.encounter});
    }
    void Cast(unsigned role,unsigned slot){
        playerRole=role;seat=slot;auto& player=slot?copy:physical;
        const U playable=player.Address();
        bodies[role]=playable;bodies[1-role]=human.Address();actors[role]=player.handle;actors[1-role]=human.handle;
        Put(ctl[0].at()+0x118,playable);Put(descriptor.at()+8,actors);Put(action.Address()+0x1108,actors);
        for(unsigned i=0;i<2;++i){Put(bodies[i]+0x1c0,rig[i].at());Frame(bodies[i]+0x100,float(i));}
        Put(hitEvent.at()+8,actors[0]);Put(hitCtl.at()+8,bodies[1]);
    }
    static void* __fastcall Exact(void* out,unsigned,U clip){
        auto& f=*active;++f.lookups;const unsigned i=unsigned(clip-Move-1);
        Put(reinterpret_cast<U>(out)+16,i<2&&!(i==1&&f.missing)?f.art[i].at():0);return out;
    }
    static U __fastcall Table(U,void* out,U clip){return reinterpret_cast<U>(Exact(out,0,clip));}
    static U __fastcall Begin(U,U,U,U,U,U clip,U,float,U,U){
        auto& f=*active;++f.begins;std::array<U,3> output{};
        if(clip==Move+1)mt::ExactLookupHook(output.data(),64,clip);else mt::TableLookupHook(19,output.data(),clip);
        return 77;
    }
    static U* __fastcall Channel(U* out,U,const U* args,void*){
        auto& f=*active;++f.alignments;out[0]=f.alignment[args[1]-Move-1].at();return out;
    }
    static unsigned char __fastcall Hit(U,U,U,U){++active->hits;return 1;}
    static void __fastcall Tick(U,U,float,float,float,unsigned char){
        auto& f=*active;mt::HitHook(f.hitCtl.at(),f.hitEvent.at(),0,0);
    }
    static U __fastcall End(U,unsigned char){
        auto& f=*active;++f.ends;Put(f.ctl[0].at()+0x130,native::Handle{});Put(f.ctl[1].at()+0x18,native::Handle{});return 61;
    }
    static U __fastcall Stock(void* args){
        auto& f=*active;++f.stocks;Check(reinterpret_cast<U>(args)==f.descriptor.at(),"unchanged selected descriptor");
        if(f.reject){SetLastError(472);return 0;}
        Put(f.ctl[0].at()+0x130,f.action.handle);Put(f.ctl[1].at()+0x18,f.half?native::Handle{}:f.action.handle);
        for(unsigned i=0;i<2;++i){
            const U body=f.bodies[i],clip=Move+1+i;
            mt::BeginHook(0,0,body,f.definition.at(),f.action.Address(),clip,0,1,0,0);
            U id{};native::Read(body+0xc0,id);
            const U argv[]{id,clip,f.reference.at(),0,0x509903bb65ac341eULL,0x05fed8d7a1d8cf89ULL};
            U out[2]{};mt::HumanChannelHook(out,6,argv,nullptr);
        }
        SetLastError(472);return f.action.Address();
    }
    void Execute(unsigned route){
        constexpr std::array<vr::Commit,4> hooks{&pd::Commit,&vr::Natural,&vr::NaturalPhase,&vr::FromScript};
        const auto value=hooks[route](reinterpret_cast<void*>(descriptor.at()));
        Check(value==(reject?0:action.Address())&&GetLastError()==472,"stock return and last error on both settings");
        if(value&&drawEvidence){
            ++frame;Put(manager.at()+0x48,frame);Put(model.at()+0x50,frame);
            standalone::rendered_native::AfterJob(reinterpret_cast<void*>(job.at()));
            standalone::rendered_native::AfterSeat(bodies[playerRole],!seat);
        }
        if(value){fb::Tick(value,0,.5f,0,1,0);mt::EndHook(ctl[1].at(),0);}
    }
};
inline void Run(const char* dest){
    auto f=std::make_unique<Fixture>();
    std::ofstream output(dest,std::ios::binary);
    const auto drain=[&](bool retain){em::journal.Drain([&](const std::string& line){if(retain)output<<line;return true;});};
    for(bool on:{false,true}){
        hm::native::Configure(on);const auto calls=f->stocks,hit=f->hits;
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
    f->drawEvidence=false;
    const auto count=128u;
    const auto micros=[&](auto operation){
        const auto start=std::chrono::steady_clock::now();
        for(unsigned i=0;i<count;++i)operation();
        return std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-start).count()/count;
    };
    for(bool on:{false,true}){
        hm::native::Configure(on);unsigned n{};
        const double entry=micros([&]{f->Execute(0);if(++n%16==0)drain(false);});
        const double idleFrame=micros([&]{standalone::rendered_native::AfterSeat(f->physical.Address(),true);});
        std::cout<<"r365 timing trace="<<on<<" iterations="<<count<<" us/full-entry="<<entry<<" us/physical-frame="<<idleFrame<<"\n";
    }
    Check(output.good()&&f->begins==2*(f->stocks-1)&&f->lookups==f->begins&&f->alignments==f->begins,
          "no extra stock lookups, animation starts, alignment queries or damage decisions");
    std::cout<<"PASS r365 human melee trace reaches stock native selections and both role lookups\n";
}
}
