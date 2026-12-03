#pragma once
#include "tests_r209_pair_reference.hpp"
#include "src/paired_phase_evidence.hpp"
#include "src/ordinary_transition.hpp"
#include "src/bystander_combat.hpp"

namespace r210_tests {
using namespace standalone::bystander;
namespace ev=standalone::bystander::evidence;
namespace ot=standalone::ordinary_transition;
namespace ob=standalone::ordinary_binding;
using r207_tests::Root;
inline constexpr char Marker[]="PASS r210 inverse single-body placement, retained signed phases, combat bits and lease streaks";

inline void Reference(){
    auto query=[](float p,Pose& out){
        const Pose motion=Root(.7f*p,0,-.1f*p,165.f*p);
        out=Compose(Root(.1f,0,.7f,-151),Compose(motion,motion));return true;
    };
    auto victim=Root(5,1,3,71);
    MoveReference ref;MoveReference::Action a{1,2,{3,0,4},5},b=a;ref.Select(a,b);
    float used=-1;unsigned calls{};
    const auto loss=[&](float p,Pose& out){++calls;return calls<4&&query(p,out);};
    Check(!SamplePlacedReference(ref,victim,.85f,2,used,loss)&&!ref.world&&used<0,"partial yaw walk cannot commit a reference");
    Check(SamplePlacedReference(ref,victim,.85f,2,used,query)&&used==.85f,"late placement inverse");
    const Pose single=Compose(Root(.1f,0,.7f,-151),Root(.7f*.85f,0,-.1f*.85f,165.f*.85f));
    const auto landed=Compose(*ref.world,single);
    Check(r207_tests::Distance(landed,victim)<.0001f&&Degrees(Yaw(landed)-Yaw(victim))<.001f,"late walk takes the continuous half-yaw branch");
    const auto stored=*ref.world;
    ++a.name;ref.Select(a,b);Check(SamplePlacedReference(ref,{},.1f,2,used,loss)&&ref.world==stored&&calls==4,"segment reuses exact solve");
    for(unsigned kind=0;kind<3;++kind){
        if(kind==0)++a.instance;
        if(kind==1)++b.generation;
        if(kind==2)++a.lineage.step;
        ref.Select(a,b);Check(!ref.world&&SamplePlacedReference(ref,victim,0,2,used,query)&&used==0,"new allocation, generation or lineage solves afresh");
    }
}
inline std::string Lease(){
    auto log=std::make_unique<ot::Journal>();
    using Map=standalone::enemy_animation::Map;
    constexpr Id waveGroup=8410816843716098218ULL,shopGroup=5454861603677196160ULL,shopActor=14514635994184636453ULL;
    Map m{111,shopActor,28,shopGroup,19,29,0,shopActor,414};
    const nr_enemy::Link link{81,82,1,1,100,true,true,true};
    constexpr std::array<Id,7> others{8419393087952807791ULL,8419391988441179580ULL,8419395286976064213ULL,
        8419394187464436002ULL,8419388689906294947ULL,8419387590394666736ULL,8419390888929551369ULL};
    for(unsigned i=0;i<others.size();++i)log->Member(19,link,waveGroup,i,others[i],others[i]);
    log->Member(19,link,8646814886783720135ULL,0,17821508523882670250ULL,17821508523882670250ULL);
    unsigned rig=0;
    const auto step=[&](Id pass,ob::Probe a,ob::Probe b,bool verified){
        unsigned reads{};
        const auto d=ob::Admit(rig,[&]{return verified;},[&]{return ++reads==1?a:b;},rig);
        log->Admission(link,m,pass,17,d);
        return d;
    };
    const ob::Probe good{ob::Read::Infected,77},family{ob::Read::MissingFamily},lostRig{ob::Read::MissingRig};
    step(1,good,good,true);step(2,good,good,true);step(3,family,good,true);
    namespace en=standalone::enemies;
    ob::Gate gate;gate.Open(17);en::RootHistory history;history.admission={&gate,17};
    const en::RootPose target{{1,1,2,1},{0,0,0,1}};history.Committed(target,73);
    std::array<std::uint8_t,0x2000> body{};std::array<std::uint8_t,0xe0> skin{};
    const auto address=reinterpret_cast<std::uintptr_t>(body.data()),model=reinterpret_cast<std::uintptr_t>(skin.data());
    std::memcpy(body.data()+0x1c0,&model,8);std::memcpy(skin.data()+0x28,&address,8);
    unsigned heldFrames{};float maxError{};
    for(Id i=4;i<=10;++i){
        const auto input=i%2?family:lostRig;
        gate.Publish(ob::Held(step(i,input,input,true)));
        en::RootPose chosen{{7,1,2,1},{0,0,0,1}},secondary=chosen;
        Check(en::CommitHeldNavigation(history,history.admission,&chosen,&secondary,address)&&en::RootMatches(chosen,secondary),
              "every held pass takes the last committed navigation root");
        auto matrix=standalone::player_math::IdentityMatrix;
        std::copy_n(chosen.position.begin(),3,matrix.begin()+12);std::memcpy(skin.data()+0x40,&matrix,sizeof matrix);
        standalone::tw_trace::Pose post;
        Check(standalone::animation::TraceSkeleton(address,post),"read held fixture through the post-pose reader");
        maxError=(std::max)(maxError,ot::Distance(post.position,ot::Position(target.position)));++heldFrames;
    }
    Check(heldFrames==7&&maxError<=.3f,"seven held fixture rigs matched the committed target");
    step(11,{ob::Read::Other},{},true);
    step(12,{ob::Read::Infected,88},{},true);step(13,good,good,false);
    step(15,lostRig,lostRig,true);++m.generation;step(16,lostRig,lostRig,true);
    standalone::r97_commands::Actor actor{{19,shopGroup,0},111,shopActor,28,29,false,false,shopActor,{81,82,1,1,1},0,true,false,414};
    log->Publish(std::span(&actor,1),19,{},nullptr);
    Map original=m;original.generation=29;
    const auto frame=[&](Id n,float x,const char* writer){
        log->Root(original,n,writer,n,{x,1,2},ot::XYZ{7,1,2},ot::XYZ{1,1,2});
        log->Post(19,111,shopActor,29,n,ot::XYZ{x,1,2},ot::XYZ{x,1,2});
    };
    frame(800,1,"wire navigation");frame(801,2.25f,"stock navigation");frame(803,22,"stock navigation");
    log->Publish({},19,{},nullptr);
    auto json=log->Json();
    for(const char* field:{"\"longestHoldStreak\":7","\"rig unreadable twice\":6","\"family unreadable twice\":3",
        "\"metres\":1.25,\"writer\":\"stock navigation\"","\"maxStockToHostMetres\":6"})
        Check(json.find(field)!=std::string::npos,"hold counter, drift and consecutive-rig step survive omission");
    json.pop_back();
    return json+",\"heldFixtureFrames\":"+std::to_string(heldFrames)+",\"maxHeldRigErrorM\":"+std::to_string(maxError)+"}";
}
inline void Prechecks(){
    auto* allocation=static_cast<unsigned char*>(VirtualAlloc(nullptr,8192,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE));
    Check(allocation!=nullptr,"owned precheck pages");
    const auto page=reinterpret_cast<Id>(allocation);
    DWORD old{};Check(bool(VirtualProtect(allocation+4096,4096,PAGE_NOACCESS,&old)),"set second fixture page inaccessible");
    standalone::readable_pages::Forget(page,8192);
    Check(standalone::readable_pages::Check(page,4096)&&!standalone::readable_pages::Check(page+4092,8),"full source span checked");
    std::array<std::uintptr_t,3> table{};*reinterpret_cast<std::uint32_t*>(allocation+0x108)=1;
    Check(standalone::enemy_animation::RootParentReadable(page,reinterpret_cast<Id>(table.data())),"null native parent is a valid cached frame");
    *reinterpret_cast<std::uint32_t*>(allocation+0x108)=0xffffffffu;
    Check(!standalone::enemy_animation::RootParentReadable(page,reinterpret_cast<Id>(table.data())),"malformed parent index never calls stock getter");
    standalone::readable_pages::Forget(page,8192);VirtualFree(allocation,0,MEM_RELEASE);
    namespace fx=standalone::freeze;
    Check(fx::Origin(53,123,123)==fx::FaultOrigin::EngineCall&&fx::Origin(9,50,123)==fx::FaultOrigin::GuardedRead&&
          fx::Origin(26,50,123)==fx::FaultOrigin::GuardedRead&&fx::Origin(87,50,123)==fx::FaultOrigin::GuardedRead,"archive SEH origins");
}
inline void Post(ev::Journal& log,Id scope,Id tick,Id frame,const ev::Bodies& bodies){
    for(unsigned i=0;i<2;++i){
        log.After(scope,tick,frame,i,bodies[i].actor+99,[](const ev::Body&,standalone::tw_trace::Pose&){return true;});
        log.After(scope,tick,frame,i,bodies[i].actor,[&](const ev::Body& body,standalone::tw_trace::Pose& out){
            if(body!=bodies[i])return false;
            out.position={float(i),1,2};return true;
        });
    }
}
inline void WriterFixture(ev::Journal& log,Frame f,bool owner,Id scope,Id& now){
    const ev::Bodies bodies{{{101,999,301,8},{102,owner?f.move.target.guest:f.move.target.host,302,9}}};
    const auto emit=[&](float weight,const char* writer,const char* reason){
        log.Writer(scope,++now,f,owner,bodies,writer,reason,weight);Post(log,scope,now,now,bodies);
    };
    emit(owner?-1.f:f.released?1.f:0.f,owner?"native owner":"authored-pair",f.released?"signed release":"paired clips");
    if(!f.released){
        ++f.sequence;emit(owner?-1.f:1.f,owner?"native owner":"authored-pair","paired clips");
    }
}
inline int PhaseFile(const char* input,const char* output){
    std::ifstream in(input);std::ofstream out(output);Check(bool(in)&&bool(out),"phase fixture files");
    ev::Journal owners,observers;Id tick=1000,wire=10,spawner,occ,host,guest,episode,phase,signedWire,scope;unsigned player,release;
    while(in>>scope>>spawner>>occ>>host>>guest>>episode>>phase>>signedWire>>player>>release){
        auto f=r207_tests::Example();f.sequence=wire;wire+=3;
        f.move.target={spawner,host,guest,static_cast<std::uint16_t>(occ)};
        f.move.action=episode;f.move.stage=phase+1;f.move.ticket.allocation=f.sequence;
        f.move.ticket.playerWire=player?signedWire:0;f.move.ticket.infectedWire=player?0:signedWire;f.released=release!=0;
        WriterFixture(owners,f,true,scope,tick);WriterFixture(observers,f,false,scope,tick);
    }
    Check(in.eof(),"phase fixture read complete");
    auto f=r207_tests::Example();const ev::Bodies bodies{{{101,999,301,8},{102,44,302,9}}};
    for(Id i=0;i<700;++i){f.move.action=80000+i;f.sequence=wire++;observers.Writer(9001,++tick,f,false,{},"P2-stream","owner clip missing",-1,true);}
    for(unsigned condition=0;condition<3;++condition){
        PerformerControls control{};std::array<BodyFlags,2> flags{{{true,true},{true,true}}};
        const auto apply=[&](unsigned role,BodyFlags desired,bool restore){
            const char* skip=restore&&role==1?combat::RunnerRestoreSkip(condition==1?standalone::enemy_death::Life::Dead:
                            standalone::enemy_death::Life::Alive,true,static_cast<std::uint8_t>(condition==2)):nullptr;
            if(!skip)flags[role]=desired;
            observers.Control({9001,++tick,wire,f.move,bodies[role],role,control.before[role],desired,
                skip?std::nullopt:std::optional{flags[role]},restore?"restore":"take",skip?skip:"applied"});
            return !skip;
        };
        Check(control.Take(0,flags,apply)&&flags[1].collider&&!flags[1].reactions&&!flags[0].collider,
              "grabber stays punchable while the victim collider is suppressed");
        control.Release(apply);
        Check(flags[0].reactions&&flags[1].reactions==(condition==0),"restore applied only to standing live fixture");
    }
    out<<"{\"owner\":"<<owners.Json()<<",\"observer\":"<<observers.Json()<<",\"leases\":"<<Lease()<<'}';return 0;
}
inline int Archive(const char* input,const char* output){
    std::ifstream in(input);std::ofstream out(output);Check(bool(in)&&bool(out),"r210 retail track fixture paths");
    out<<std::setprecision(10);
    const auto read=[&]{
        Pose p{};for(unsigned i=0;i<3;++i)in>>p.position[i];for(float& q:p.rotation)in>>q;
        Check(bool(in)&&ValidPose(p),"valid archived or reconstructed track pose");return p;
    };
    const auto write=[&](const Pose& p){for(unsigned i=0;i<3;++i)out<<' '<<p.position[i];for(float q:p.rotation)out<<' '<<q;};
    std::array<std::array<Pose,104>,2> raw{};
    for(auto& track:raw)for(auto& p:track)p=read();
    std::string name;float start,at;
    while(in>>name>>start>>at){
        const auto anchor=read();float solved=-1;MoveReference ref;
        const auto query=[&](unsigned i,float ph,Pose& p){
            const auto idx=std::clamp(std::lround(ph*103.f),0L,103L);p=raw[i][static_cast<size_t>(idx)];return true;
        };
        Check(SamplePlacedReference(ref,anchor,Phase(start,103.f/30),103.f/30,solved,
              [&](float ph,Pose& p){return query(0,ph,p);}),"r210 owner production placement inverse");
        out<<name<<' '<<solved;write(*ref.world);
        for(unsigned i:{1u,0u}){
            ClipRoot root;Pose placed{};
            Check(root.World(*ref.world,Phase(at,103.f/30),[&](float ph,Pose& p){return query(i,ph,p);},placed),"r210 observer production placement");
            write(placed);
        }
        out<<'\n';
    }
    Check(in.eof(),"all replay input read");return 0;
}
inline void Run(){
    Reference();Lease();Prechecks();
    ev::Journal journal;auto f=r207_tests::Example();Id now=100;
    WriterFixture(journal,f,false,1,now);
    f.released=true;f.sequence=9;WriterFixture(journal,f,false,1,now);f.released=false;
    for(Id i=0;i<600;++i){f.move.stage=100+i;journal.Writer(1,++now,f,false,{},"P2-stream","owner clip missing",-1,true);}
    const auto json=journal.Json();
    for(const char* needle:{"\"firstFull\":{\"tick\":102","\"release\":{\"tick\":103","\"postTick\":101","\"postTick\":102","\"postTick\":103","\"firstRefusal\":{\"tick\":"})
        Check(json.find(needle)!=std::string::npos,"first grab writer, full blend, release and later refusals survive wrap");
    std::cout<<Marker<<'\n';
}
}
