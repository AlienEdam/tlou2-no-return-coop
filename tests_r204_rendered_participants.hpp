#pragma once
#include "src/rendered_stage.hpp"
#include "src/player_pose_math.hpp"
#include "src/tw_player_root_commit.hpp"
#include "tests_r203_assault_members.hpp"

namespace r204_tests {
namespace rs=standalone::rendered_stage;
namespace rc=standalone::tw_player_root_commit;
namespace loc=tw_player_locator_tests;
namespace pb=standalone::paired_body;
namespace ws=standalone::wave_spawns;
namespace ad=standalone::assault_director;
using Id=std::uint64_t;
constexpr char Pass[]="PASS r204 post-evaluation participants, verified copy locator and one first Assault body";
struct PlacementRow {unsigned episode{},phase{};float first{},last{};pb::Correction measured;};
struct MovementRow {unsigned lo{},hi{};native_join::Body target{},immediate{},post{},rig{};};
struct Input {
    std::array<PlacementRow,3> placements{};
    std::array<MovementRow,4> movement{};
    Id actorId{},slot{},oldBody{},newBody{};unsigned generation{};
    r203_tests::Input members;
};
inline bool Near(float a,float b,float tolerance=.002f){return std::abs(a-b)<=tolerance;}
inline float Metres(const native_join::Body& a,const native_join::Body& b){
    return std::hypot(a.v[0]-b.v[0],a.v[1]-b.v[1],a.v[2]-b.v[2]);
}
// Owned rig matrix produced from an unparented locator on a simulated next stock evaluation.
inline native_join::Body FixtureRender(const native_join::Body& local){
    namespace math=standalone::player_math;
    const auto& v=local.v;
    const auto evaluated=math::MatrixFrom({{v[0],v[1],v[2],1},{v[4],v[5],v[6],v[7]}});
    math::Pose rig{};
    Check(math::RigidRoot(evaluated,rig),"independent rig matrix readback");
    return {{{rig.position[0],rig.position[1],rig.position[2],1,rig.rotation[0],rig.rotation[1],rig.rotation[2],rig.rotation[3]}}};
}
inline void Movement(const MovementRow& row,std::ostream& out){
    loc::Fixture f;
    const auto localBefore=f.local.data;
    f.Select(row.target);Check(f.Apply(row.target),"stock-style unparented locator first accepted on copy");
    rc::PassEntry e{};e.actor=f.state.actor;e.generation=f.remote.handle.generation;
    Check(rc::ReadAccepted(e.actor,row.immediate,e.accepted.frame),"recorded immediate locator equals accepted owner root");
    e.accepted.serial=47;e.accepted.lowerSeq=row.lo;e.accepted.upperSeq=row.hi;e.entry=e.accepted.frame;
    auto displaced=e.entry;displaced.local=row.post;
    loc::Store(e.actor+0x100,displaced);
    const auto drift=rc::PassDrift(e,displaced,e.accepted);
    const bool should=Metres(row.target,row.post)>.01f;
    Check((drift==rc::Divergence::InsidePass)==should,"native overwrite distinguished from matched control");
    bool issued=false;
    if(should){
        // In the retail job 0x20 the receiver can be a different handle from the job subject.
        // Exercise the pre-cache observation and the unchanged physical seat in owned memory.
        auto late=e;late.entry=displaced;
        Check(rc::PassDrift(late,displaced,e.accepted)==rc::Divergence::BeforePass,"late witness must not blame the enclosing pass");
        auto bound=displaced;bound.parent.handle=123;
        Check(rc::PassDrift(e,bound,e.accepted)==rc::Divergence::None,"preserve a native attachment");
        auto next=e.accepted;++next.serial;
        Check(rc::PassDrift(e,displaced,next)==rc::Divergence::None,"changed owner sample");
        auto parent=e;parent.entry.parent.handle=9;
        Check(rc::PassDrift(parent,displaced,e.accepted)==rc::Divergence::None,"transition out of an attachment");
        Check(!rc::StillPassFrame(e,displaced,bound,e.accepted)&&!rc::StillPassFrame(e,displaced,displaced,next),"native parent and newer owner sample refuse the setter");
        f.Select(row.target);
        Check(loc::detail::ApplyTo(e.actor,row.target,loc::mock,f.Receiver(f.remote),[&]{
            rc::Frame live{};return rc::mem::Read(e.actor+0x100,live)&&rc::StillPassFrame(e,displaced,live,e.accepted);
        },&issued)&&issued&&f.state.good,"four native locator steps on one verified writable copy");
        Check(!f.Receiver(f.local)(),"physical seat is unwritable");
    }
    const auto after=f.remote.Pose().local;
    if(issued){
        standalone::tw_trace::CopyPassHistory history;
        standalone::tw_trace::NativeCopyWriter writer{};
        writer.tick=105;writer.lower=row.lo;writer.upper=row.hi;writer.receiver=e.actor;
        writer.generation=e.generation;writer.jobHandle=f.local.handle.slot;
        writer.jobGeneration=f.local.handle.generation;writer.jobType=32;writer.callerReturnRva=0xdbe048;
        writer.matchedAfterRefresh=rc::SameOutput(after,row.target);
        history.NoteWriter(writer);
        const auto audit=history.Json();
        Check(audit.find("\"receiverBody\":"+std::to_string(e.actor))!=std::string::npos&&
              audit.find("\"jobHandle\":"+std::to_string(f.local.handle.slot))!=std::string::npos&&
              audit.find("\"matchedAfterRefresh\":true")!=std::string::npos,"journal keeps the writer receiver distinct from its enclosing job subject");
    }
    const auto rig=FixtureRender(after);
    Check(rc::SameOutput(after,row.target)&&rc::SameOutput(rig,row.target)&&f.local.data==localBefore,"copy locator, evaluated fixture rig and physical bytes");
    out<<"{\"lower\":"<<row.lo<<",\"upper\":"<<row.hi<<",\"archivedBodyErrorM\":"<<Metres(row.target,row.post)
       <<",\"archivedRigErrorM\":"<<Metres(row.target,row.rig)<<",\"fixtureWrite\":"<<(issued?"true":"false")
       <<",\"fixtureLocatorErrorM\":"<<Metres(after,row.target)<<",\"fixtureRigErrorM\":"<<Metres(rig,row.target)<<"}";
}
inline void Journal(const Input& in,std::ostream& out){
    auto j=std::make_unique<rs::Journal>();
    rs::Stage stage{12,101,101,16,811,in.actorId,737,1,4,false,true,false};
    const auto t=j->Watch(stage,1010);
    auto observe=[&](Id tick,rs::Pass pass,Id ptr,bool hidden){
        j->Observe(12,tick,pass,[](const auto&){return true;},[&](const rs::Request& r,rs::Sample& sample){
            Check(r.stage.wire==stage.wire,"sample enrolled current phase");
            sample.mappedBody=in.oldBody;
            sample.infected.binding={ptr,in.slot,in.generation};sample.infected.id=in.actorId;
            sample.infected.pose.hasBody=sample.infected.pose.hasRig=true;
            sample.infected.pose.rig={{10,2,15},{0,0,0,1}};
            sample.infected.visibility=rs::ObjectVisibility(hidden?0:1,1,12,13);
            sample.physical.pose=sample.partner.pose=sample.infected.pose;
            sample.physical.id=42;sample.partner.id=45;
            return true;
        });
    };
    observe(1011,rs::Pass::Infected,in.oldBody,false);
    observe(1092,rs::Pass::Physical,in.newBody,true);
    j->Observe(12,1095,rs::Pass::Partner,[](const auto&){return true;},[&](const auto&,rs::Sample& sample){
        sample.infected.binding={in.newBody,in.slot,in.generation+1};return true;
    });
    ++stage.wire;++stage.phase;const auto second=j->Watch(stage,1100);
    Check(second!=t,"distinct receipt for a new signed phase");
    observe(1105,rs::Pass::Partner,in.newBody,false);
    ++stage.wire;stage.ended=true;j->Watch(stage,1120);
    observe(1129,rs::Pass::Infected,in.newBody,false);
    bool touched=false;j->Observe(12,1250,rs::Pass::Physical,[](const auto&){return true;},[&](auto&,auto&){touched=true;return false;});
    Check(!touched,"release observation window bounded");
    Check(rs::ObjectVisibility(0,0,13,13).visible&&!rs::ObjectVisibility(1,2,12,13).visible,"retail visibility includes render frame exemption");
    const auto json=j->Json();
    Check(json.find("\"firstRelocation\"")!=std::string::npos&&json.find("\"firstHidden\"")!=std::string::npos,"relocated hidden body reported with both players");
    Check(json.find("\"samples\":2,\"postPassCounts\":[1,1,0]")!=std::string::npos,"recycled handle cannot contaminate an active phase");
    out<<json;
}
inline void FirstBody(const r203_tests::Input& in,unsigned missing,bool nativeNull,bool repairSucceeds,std::ostream& out,bool overlapControl=false){
    using Seat=r203_tests::Seat;
    auto host=std::make_unique<Seat>(),guest=std::make_unique<Seat>();
    const auto s=in.scope;host->Start(s,true);guest->Start(s,false);
    const auto start=in.rows[0].ctor;ws::Point pt{401,2,240};
    ad::Wave w{s,in.map,16,2,ad::Phase::Active};w.sealed=true;
    std::array<ws::Birth,3> births{};
    for(unsigned i=0;i<3;++i){
        const auto& r=in.rows[i];const auto n=static_cast<std::uint16_t>(4+i);
        ws::Birth previous{r.spawner,41,135+i,static_cast<std::uint16_t>(i+1),static_cast<std::uint16_t>(40+i),pt,true};
        Check(guest->births.Receive({s,previous,3,false,true},start),"seed previous wave");
        births[i]={r.spawner,47+i,r.hostId,n,static_cast<std::uint16_t>(r.occurrence),pt,true};
        w.members.Set(n);w.outstanding.Set(n);
        const auto key=host->book.OrderedKey(s.run,s.encounter,r.spawner,births[i].occurrence);
        Check(host->book.RecordSpawn(key,47+i,r.hostId,ej::WaveSpawnRecipe,false,start,true,0,true,300+i,true),"host sample registered");
    }
    guest->members.Wave(w);
    for(const auto& b:births){
        Check(guest->births.Receive({s,b,6,false,true},start+12),"ordered host birth");
        guest->members.Born(s,b,false,start+12);
    }
    for(unsigned i=0;i<3;++i){
        const auto& b=births[i];const auto& r=in.rows[i];
        const auto pick=guest->members.Next(s,2,w);Check(pick.slot==b.slot,"stock constructor owns next sealed slot");
        if(i==missing){
            if(nativeNull)guest->members.NativeMiss(s,2,pick.slot,start+30);
            else Check(i==2,"exhausted fixture stops after its last VM constructor");
            continue;
        }
        Check(guest->members.Returned(s,2,b.slot,b.spawner,{r.hostId,0x40000+0x100*i,r.generation,r.handle},start+27+i),"retain exact original");
    }
    guest->members.Service(s,guest->book,start+35,&guest->births);
    Check(!guest->members.FirstBodyCandidate(w,guest->book,start+40).slot,"no live host sample");
    host->Poll(start+110);ej::EnemyPage page{};
    Check(host->book.Build(start+120,true,s.host,s.guest,page),"host publishes all live occurrences");
    guest->book.Receive(page,start+125);
    Check(!guest->members.FirstBodyCandidate(w,guest->book,start+130).slot,"wait starts at fresh host sighting");
    Check(!guest->members.FirstBodyCandidate(w,guest->book,start+1100).slot,"no early repair");
    const auto at=start+1350;const auto& b=births[missing];
    const auto pick=guest->members.FirstBodyCandidate(w,guest->book,at);
    Check(pick==b&&guest->births.EmptyForFirstBody(s,b),"only the never-constructed member is eligible");
    auto ended=w;ended.phase=ad::Phase::Recovery;
    Check(!guest->members.BeginFirstBody(ended,b,guest->book,at),"closed host wave cannot spawn a repair");
    ended=w;ended.outstanding.Set(b.slot,false);
    Check(!guest->members.BeginFirstBody(ended,b,guest->book,at),"host no longer owns a living member");
    Check(!guest->members.BeginFirstBody(w,b,guest->book,start+2000),"an expired host row cannot authorize construction");
    if(overlapControl){
        const auto stock=guest->members.Next(s,2,w,true);
        Check(stock.slot==b.slot&&stock.nativeCall&&guest->members.Next(s,2,w).exhausted,"reserve the actual VM constructor against recursion");
        Check(!guest->members.BeginFirstBody(w,b,guest->book,at),"a natural VM call is still capable of returning its original");
        guest->members.EndNative(s,2,stock);
    }
    Check(guest->members.BeginFirstBody(w,b,guest->book,at),"commit one fresh first-body construction");
    Check(guest->members.Next(s,2,w,true).exhausted,"a nested VM request cannot take an armed repair slot");
    if(repairSucceeds){
        const auto& r=in.rows[missing];
        ws::LocalBody body{r.standin,0x81000,r.generation+1,0x87000};
        auto duplicate=body;duplicate.handle=in.rows[0].handle;
        Check(!guest->members.Returned(s,2,b.slot,b.spawner,duplicate,at+1,nullptr,false,true),"reject a handle already owned by another live member");
        Check(guest->members.Returned(s,2,b.slot,b.spawner,body,at+1,nullptr,false,true),"register first repair as sole body");
        guest->members.Service(s,guest->book,at+2,&guest->births);
        const auto key=guest->book.OrderedKey(s.run,s.encounter,b.spawner,b.occurrence);
        Check(guest->book.SpawnRecorded(key,body.id)&&!guest->births.EmptyForFirstBody(s,b),"single combat and birth identity");
        guest->Poll(at+3);ej::EnemyPage guestPage{};
        Check(guest->book.Build(at+4,true,s.guest,s.host,guestPage),"repaired guest publishes its combat identity");
        host->book.Receive(guestPage,at+5);host->Poll(at+6);
        const auto localRow=guest->book.Local(body.id),hostRow=host->book.Local(b.hostId);
        Check(localRow.paired&&localRow.peerId==b.hostId&&hostRow.paired&&hostRow.peerId==body.id,"both combat rosters pair to the sole first body");
        guest->members.Death(s,2,body.id,at+8);guest->members.Service(s,guest->book,at+9,&guest->births);
        Check(!guest->members.Returned(s,3,b.slot,b.spawner,{body.id+1,0x85000,77,0x51000},at+10),"later wave cannot replace this member");
        Check(guest->members.Next(s,2,w).exhausted,"no second VM body after repair");
    }
    Check(!guest->members.BeginFirstBody(w,b,guest->book,at+11)&&!guest->members.FirstBodyCandidate(w,guest->book,at+70).slot,"no second repair even after native refusal or death");
    out<<guest->members.Json();
}
inline void Archive(const char* path,const char* result){
    Input in;std::ifstream f(path);in.members.scope={};
    f>>in.members.scope.host>>in.members.scope.guest>>in.members.scope.run>>in.members.scope.encounter>>in.members.map;
    for(auto& r:in.members.rows)f>>r.spawner>>r.hostId>>r.handle>>r.ctor>>r.recycle>>r.standin>>r.occurrence>>r.generation;
    f>>in.actorId>>in.slot>>in.generation>>in.oldBody>>in.newBody;
    for(auto& p:in.placements){auto& c=p.measured;
        f>>p.episode>>p.phase>>p.first>>p.last>>c.ownerMetres>>c.ownerDegrees>>c.relativeMetres>>c.relativeDegrees>>c.targetOwnerMetres>>c.targetOwnerDegrees;
    }
    for(auto& m:in.movement){
        f>>m.lo>>m.hi;
        for(auto* b:{&m.target,&m.immediate,&m.post,&m.rig})for(auto& x:b->v)f>>x;
    }
    Check(bool(f),"complete r201 replay input");
    std::ofstream out(result);out.precision(9);
    out<<"{\"attribution\":[";
    bool first=true;for(auto& p:in.placements){
        Check(pb::AttributeMeasurements(p.measured,0,0)==pb::Placement::InPlace,"infected discrepancies do not authorize moving an actor");
        if(p.episode==147)Check(p.first>3&&p.last>3,"observer separation persists");
        else Check(p.episode==200&&Near(p.measured.ownerMetres,4.368637f)&&p.first<1&&p.last<1,"clicker close on observer despite owner discrepancy");
        if(!first)out<<',';first=false;
        out<<"{\"episode\":"<<p.episode<<",\"phase\":"<<p.phase<<",\"firstMetres\":"<<p.first
           <<",\"lastMetres\":"<<p.last<<",\"decision\":\""<<p.measured.outcome<<"\"}";
    }
    out<<"],\"movement\":[";first=true;for(const auto& m:in.movement){if(!first)out<<',';first=false;Movement(m,out);}
    out<<"],\"stageReceipts\":";Journal(in,out);
    out<<",\"nullConstructor\":";FirstBody(in.members,1,true,true,out);
    out<<",\"exhaustedWave\":";FirstBody(in.members,2,false,true,out);
    out<<",\"nullRepair\":";FirstBody(in.members,1,true,false,out);
    out<<'}';Check(bool(out),"rendered replay result written");
}
inline void Run(){
    Input in;const auto& r=in.members.rows[1];in.actorId=r.hostId;in.slot=r.handle;in.generation=r.generation;
    in.oldBody=0x30000;in.newBody=0x30200;
    std::ostringstream out;Journal(in,out);FirstBody(in.members,1,true,true,out);
    FirstBody(in.members,2,false,true,out,true);FirstBody(in.members,1,true,false,out);
    MovementRow m{};m.lo=11107;m.hi=11108;m.target.v={400,2,240,1,0,0,0,1};
    m.immediate=m.rig=m.post=m.target;m.post.v[0]-=4.36f;Movement(m,out);
    std::cout<<Pass<<"\n";
}
}
