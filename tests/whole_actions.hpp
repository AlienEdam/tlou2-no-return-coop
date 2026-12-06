#pragma once
#include "../src/rendered_stage.hpp"
#include "../src/enemies.hpp"
#include <fstream>
namespace r208_tests {
namespace rs=standalone::rendered_stage;
namespace cmd=standalone::r97_commands;
namespace roots=standalone::r97_roots;
namespace en=standalone::enemies;
namespace ot=standalone::ordinary_transition;
using Id=std::uint64_t;
inline constexpr char Pass[]="PASS r208 whole paired actions, fenced ordinary root and pose hold, live-only runner restore";
void Native();
inline std::ostream* evidence{};
inline bool firstSpatial{};
inline std::string commandStatus;
void EvidenceCommands(std::string status){commandStatus=std::move(status);}
inline void SpatialRow(unsigned frame,const roots::Draw& draw,const ot::XYZ& rig,float error,bool pinned){
    if(evidence){
        if(!firstSpatial)*evidence<<',';
        *evidence<<"{\"frame\":"<<frame<<",\"displayUs\":"<<draw.time<<",\"binding\":"<<draw.binding
            <<",\"held\":"<<(pinned?"true":"false")<<",\"rig\":["<<rig[0]<<','<<rig[1]<<','<<rig[2]
            <<"],\"hostRootErrorM\":"<<error<<'}';firstSpatial=false;
    }
}
void Spatial(const cmd::Actor& a,unsigned frame,const roots::Draw& draw,const roots::Pose& host,bool pinned){
    static en::RootHistory history;static en::RootPose committed;
    en::Track track{};track.key.id=a.id;track.key.spawner=a.key.spawner;track.ownership=a.admission.lease;
    track.admission=a.admission;
    standalone::enemy_animation::Map map{a.actor,a.id,a.look,a.key.spawner,a.key.scope,a.generation,a.key.occurrence,a.peerId,a.nativeHandle};
    history.Select(track,map,frame);
    const en::RootPose stock{{418.715f,1.72338f,222.357f,1},{0,0,0,1}};
    auto chosen=stock,secondary=stock;
    if(!draw.binding){
        Check(!history.HeldFor(a.admission)&&!history.committed,"local action and changed generation cannot inherit a root");
        return;
    }
    const en::RootPose target{host.position,host.rotation};
    if(pinned)Check(history.HeldFor(a.admission)&&en::RootMatches(history.lastCommitted,committed),"two failed reads freeze the last committed root");
    else{committed=history.navigation.Advance(target,frame,static_cast<std::uint32_t>(draw.time));history.Committed(committed,static_cast<std::uint32_t>(draw.time));}
    static std::array<std::uint8_t,0x2000> body{};static std::array<std::uint8_t,0xe0> skin{};
    const auto address=reinterpret_cast<std::uintptr_t>(body.data()),instance=reinterpret_cast<std::uintptr_t>(skin.data());
    if(pinned)Check(en::CommitHeldNavigation(history,a.admission,&chosen,&secondary,address),"production hold commits both navigation outputs");
    else en::CommitNavigation(&chosen,&secondary,address,history.lastCommitted);
    Check(en::RootMatches(chosen,secondary),"both native navigation outputs selected the same root");
    // The offline pose evaluator consumes the returned locator and exposes its matrix to the shipping post-pass reader.
    auto matrix=standalone::player_math::IdentityMatrix;
    std::copy_n(chosen.position.begin(),3,matrix.begin()+12);
    std::memcpy(body.data()+0x1c0,&instance,8);std::memcpy(skin.data()+0x28,&address,8);std::memcpy(skin.data()+0x40,&matrix,sizeof matrix);
    standalone::tw_trace::Pose rig{};
    Check(standalone::animation::TraceSkeleton(address,rig),"read back the evaluated fixture matrix");
    const auto error=ot::Distance(rig.position,ot::Position(host.position));
    Check(error<=.3f&&ot::Distance(rig.position,ot::Position(stock.position))>8.f,"evaluated guest rig remains within 0.3 m of selected host source");
    SpatialRow(frame,draw,rig.position,error,pinned);
}
inline std::string Whole(bool owner){
    auto journal=std::make_unique<rs::Journal>();
    constexpr Id hostBoot=9124719931515119762ull,guestBoot=10503460023329073273ull;
    journal->Route(19,hostBoot,guestBoot,1,1);
    struct Recorded {unsigned episode,ordinal,phase;Id actor,spawner,move,opening{};};
    constexpr Id group=8410816843716098218ull;
    constexpr Recorded recorded[]{
        {22,1,7,8419391988441179580ull,group,198920583242150330ull,5450999780754023009ull},
        {48,0,0,8419393087952807791ull,group,5457332059365917431ull},
        {51,0,0,8419393087952807791ull,group,5457332059365917431ull},
        {54,0,0,8419393087952807791ull,group,5457332059365917431ull},
        {56,0,0,8419393087952807791ull,group,5457332059365917431ull},
        {58,0,0,8419393087952807791ull,group,5457332059365917431ull},
        {60,0,0,8419393087952807791ull,group,5457332059365917431ull},
        {62,0,0,8419393087952807791ull,group,5996787383996192422ull},
        {91,0,0,8419393087952807791ull,group,8634829822984110772ull},
        {165,0,1,8419393087952807791ull,group,397205379711215632ull,5450999780754023009ull},
        {168,2,9,8419395286976064213ull,group,3015776262441000751ull,12635526609475279923ull},
        {251,3,0,8419394187464436002ull,group,8444789596249382189ull},
        {402,0,16,14514635994184636453ull,5454861603677196160ull,3173401631547541929ull}};
    Id wire=0,now=100;
    for(const auto& r:recorded){
        const auto episode=r.episode;const bool player=episode<48||episode>91;
        rs::Stage s{19,++wire,episode,r.opening?r.opening:r.move,r.spawner,r.actor,r.actor,0,r.ordinal,player,owner,false};
        const auto observe=[&]{
            journal->Observe(19,now+1,rs::Pass::Infected,[&](const auto& row){return row.wire==s.wire;},
                [&](const auto&,rs::Sample& out){
                    out.nativePair=s.contactStage;
                    unsigned i=0;for(auto* p:{&out.infected,&out.physical,&out.partner}){
                        p->id=++i;p->binding={100+i,200+i,42};p->pose.hasBody=p->pose.hasRig=true;
                        p->pose.rig.position={float(i),1,0};p->visibility=rs::ObjectVisibility(1,1,1,1);
                    }
                    return true;
                });
        };
        const auto first=journal->Watch(s,now);Check(first==journal->Watch(s,now),"duplicate first wire has one observation lane");observe();
        s.phase=r.phase;s.move=r.move;s.wire=++wire;s.contactStage=true;now+=70;journal->Watch(s,now);observe();
        if(player&&!owner){
            standalone::r97_melee::Move m{};m.serial=s.wire;m.episode=episode;m.name=s.move;m.spawner=s.spawner;
            m.hostId=s.host;m.guestId=s.guest;m.phase.index=static_cast<std::uint16_t>(s.phase);m.ordinal=static_cast<std::uint16_t>(s.occurrence);
            struct Link {Id hostBoot,joinBoot,run,encounter;};const Link link{hostBoot,guestBoot,1,1};
            journal->Decision(link,m,now,"started","fixture native start");journal->Decision(link,m,now,"started","fixture duplicate");
        }
        if(episode!=402){s.ended=true;s.wire=++wire;now+=70;journal->Watch(s,now);observe();}
        if(episode==22){
            const standalone::hits::Scope room{hostBoot,guestBoot,1,1};const standalone::hits::Target victim{s.spawner,static_cast<std::uint16_t>(s.occurrence),s.guest,s.host};
            namespace hits=standalone::hits;
            hits::Channel guest,host;ej::Digest pairing{};pairing[0]=208;
            guest.Pair(pairing);host.Pair(pairing);guest.Link(room,false,now);host.Link(room,true,now);
            const auto hit=guest.QueueMeasured(room,victim,hits::Cause::MeasuredMelee,{35.f,0.f},now);
            Check(hit!=0,"signed measured hit queued");
            if(owner)journal->Debit(room,victim,hit,episode,r.phase,s.wire-1,now,false);
            else{
                guest.Flush(now,[&](hits::Bytes packet){host.Receive(packet,now);host.Receive(packet,now);});
                unsigned writes=0;const auto apply=[&](const hits::Event& e,hits::Progress&){
                    Check(e.serial==hit&&e.scope==room&&e.target==victim,"debit uses original signed hit and both actor IDs");
                    ++writes;journal->Debit(e.scope,e.target,e.serial,0,0,0,now,true);return hits::Result::Applied;
                };
                host.Drain(now,apply);host.Drain(now,apply);Check(writes==1,"duplicate hit submitted one authoritative debit");
            }
        }
        now+=150;
    }
    rs::Stage noise{19,0,600,700,891,321,654,0,30,true,owner,false};
    for(unsigned i=0;i<300;++i){noise.wire=++wire;noise.phase=i;journal->Watch(noise,++now);}
    Check(journal->Json().find("\"episode\":48,")==std::string::npos,"first grab wrapped out of the stage ring");
    const auto json=journal->WholeJson();Check(json.find("\"episode\":48,")!=std::string::npos&&json.find("\"release\":null")!=std::string::npos,"first grab and unfinished ending retained");
    return json;
}
inline std::string Transition(){
    auto journal=std::make_unique<ot::Journal>();
    cmd::Actor a{{19,811,0},111,6453,28,99297,false,false,6453,{81,82,1,1,1},0,true,false,414};
    standalone::ordinary_animation::Slot row{811,0,{standalone::ordinary_animation::Life::Bound,"family verified"}};
    journal->Publish(std::span(&a,1),19,std::span(&row,1),nullptr);
    auto measure=[&](unsigned frame,float x){journal->Post(a.key.scope,a.actor,a.id,a.generation,frame,ot::XYZ{x,1,0},ot::XYZ{x,1,0});};
    measure(35660,411);
    journal->Job(a.key.scope,a.actor,a.id,a.generation,35660,7,10661,1233892760,"host command");
    const standalone::enemy_animation::Map map{a.actor,a.id,a.look,a.key.spawner,a.key.scope,a.generation,a.key.occurrence,a.peerId,a.nativeHandle};
    journal->Root(map,35660,"wire navigation",1233892760,{411,1,0},ot::XYZ{420,1,0},ot::XYZ{411,1,0});
    row.state={standalone::ordinary_animation::Life::Local,"Group::Tick guest AI handoff"};journal->Publish({},19,std::span(&row,1),nullptr);
    Check(journal->Watching(19,a.actor,a.nativeHandle,a.generation,a.id)&&!journal->Watching(19,a.actor,a.nativeHandle,a.generation+1,a.id),"independent observation survives ordinary-map omission for this identity only");
    const auto remembered=journal->Retained(a.key.scope,a.actor);
    Check(remembered.nativeHandle==a.nativeHandle&&!journal->Retained(a.key.scope+1,a.actor).actor,"unmapped navigation uses the same retained encounter");
    measure(35661,420);
    journal->Root(map,35661,"stock navigation",0,{420,1,0},ot::XYZ{420,1,0},ot::XYZ{411,1,0},false,1233908760);
    journal->Root(map,35662,"stock navigation",0,{419,1,0},ot::XYZ{419,1,0},ot::XYZ{411,1,0},false,1233924760);
    measure(35662,419);
    // Exercise both the buffered status snapshot and final sealing after the window advances.
    const auto buffered=journal->Json();
    measure(35670,419);
    auto json=journal->Json();Check(buffered==json,"late on-frame joins survive bounded frame retirement");
    for(const auto* text:{"\"before\":{\"frame\":35660","\"divergent\":{\"frame\":35661","\"after\":{\"frame\":35662","no ordinary job observed","\"maxStockToHostMetres\":9"})Check(json.find(text)!=std::string::npos,"joined producer, draw, root and post-pose evidence");
    return json;
}
inline void Run(const char* path=nullptr){
    std::ofstream file;if(path){file.open(path);file.precision(9);evidence=&file;file<<"{\"frames\":[";}
    firstSpatial=true;Native();
    // A receiver interrupted before publishing its watermark cannot fence a new lease.
    standalone::ordinary_binding::Gate race;race.Open(1);race.Publish(true);race.Publish(false);
    const auto old=race.word.load();race.Close();race.Open(2);
    Check(!race.Fresh(old,900)&&!race.Floor(2),"withdrawing a lease invalidates its in-flight sequence floor");
    using standalone::bystander::MayRestoreRunner;
    Check(MayRestoreRunner(true,true,0)&&!MayRestoreRunner(false,true,0)&&!MayRestoreRunner(true,true,1)&&!MayRestoreRunner(true,false,0),"live and standing restore only");
    auto owner=Whole(true),observer=Whole(false),trace=Transition();
    if(path){file<<"],\"owner\":"<<owner<<",\"observer\":"<<observer<<",\"trace\":"<<trace<<",\"commands\":"<<commandStatus<<'}';Check(bool(file),"r208 replay evidence written");}
    evidence=nullptr;std::cout<<Pass<<'\n';
}
}
