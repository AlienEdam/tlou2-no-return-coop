#pragma once
#include "../src/boss_schedule.hpp"

namespace boss_schedule_tests {
namespace bs=standalone::boss_schedule;
namespace br=standalone::boss_rooms;
namespace bi=standalone::boss_infected;
namespace saved=boss_infected_tests;
using br::Id;
using br::Sid;
constexpr bi::Room Here(Id sub,bool host){
    return {host?19u:39u,76101,76103,sub,6,1,host,br::Boss,host?12u:42u};
}
inline void Protocol(){
    ej::Digest key{};key[0]=37;ej::Signer signer(key);
    for(auto sub:{br::Court,br::Duo,br::Rat}){
        bs::Channel h,g;
        const auto a=Here(sub,true),b=Here(sub,false);
        h.Link(a,20000);g.Link(b,20000);
        auto deliver=[&](bs::Channel& from,bs::Channel& to,Id scope,Id time){
            bool sent=false;
            from.SendDue(signer,time,[&](const auto& bytes){
                bs::Update u{};
                Check(bs::Decode(signer,bytes,u)&&u.sub==sub,"signed room and attempt");
                for(unsigned i:{0u,5u,6u,8u,40u,48u,56u,72u,88u,96u,104u}){
                    auto bad=bytes;bad[i]^=1;
                    Check(!bs::Decode(signer,bad,u),"altered schedule denied");
                }
                Check(to.Receive(signer,bytes,time,time,scope),"recognized boss capability");sent=true;
                Check(to.With([&](auto& s){return !s.Receive(u,time,time);}),"repeated or unaddressed message");
            });
            Check(sent,"schedule retransmission");
        };
        deliver(h,g,b.scope,100);deliver(g,h,a.scope,101);deliver(h,g,b.scope,200);
        Check(g.With([&](auto& s){return s.Ready(201);}),"negotiated scope");
        if(sub==br::Court){
            h.With([](auto& s){
                s.Select(Sid("grounded"),210);
                for(unsigned i=0;i<2;++i)Check(s.local.Record(br::Court,i,bs::Member(br::Court,i),bs::Member(br::Court,i)),"opening");
            });
            deliver(h,g,b.scope,260);
            g.With([](auto& s){Check(s.Select(Sid("easy"),270)==Sid("grounded"),"host difficulty");});
            for(unsigned wave=0;wave<5;++wave){
                const Id now=400+wave*100;
                g.With([&](auto& s){Check(!s.Decide(bs::Wave,wave,1,now),"local threshold cannot release a group");});
                h.With([&](auto& s){
                    for(unsigned i=bs::waves[wave];i<bs::waves[wave+1];++i)
                        Check(s.local.Record(sub,i,br::court[bs::sources[i]].source,bs::Member(sub,i)),"exact consumed return");
                });
                deliver(h,g,b.scope,now+10);
                g.With([&](auto& s){Check(s.Decide(bs::Wave,wave,0,now+11)==1,"host release with guest still above threshold");});
            }
            for(unsigned phase:{1u,2u}){
                const Id now=900+phase*100;
                g.With([&](auto& s){Check(!s.Decide(bs::Phase,phase,1,now),"no early clamp");});
                h.With([&](auto& s){Check(s.Decide(bs::Phase,phase,1,now)==1,"stock clamp");});
                deliver(h,g,b.scope,now+10);
                g.With([&](auto& s){Check(s.Decide(bs::Phase,phase,0,now+20)==1&&
                    !s.Decide(bs::Phase,phase,1,now+21),"one phase even across overshoot");});
            }
        }else if(sub==br::Duo){
            h.With([](auto& s){
                Check(s.Select(1,210)&&s.Decide(bs::Combat,1,1,211),"host search release");
                for(unsigned i:{0u,2u,1u})Check(s.local.Record(br::Duo,i,bs::Member(br::Duo,i),bs::Member(br::Duo,i)),"independent returns");
            });
            g.With([](auto& s){Check(!s.Decide(bs::Reserve,1,1,220)&&!s.Decide(bs::Combat,1,1,220),"no guest kill release");});
            deliver(h,g,b.scope,260);
            g.With([](auto& s){Check(s.Select(0,270)&&s.Decide(bs::Combat,1,0,271)&&s.Decide(bs::Reserve,1,0,272)
                &&s.Decide(bs::Reserve,2,0,273),"host rifle, combat, both reserves");});
        }else{
            g.With([](auto& s){Check(s.Decide(bs::SplitComplete,1,1,225)==bs::Wait,"guest camera ready before host");});
            h.With([](auto& s){Check(s.Decide(bs::SplitComplete,1,1,230)==1,"host handover");});
            deliver(h,g,b.scope,260);
            g.With([](auto& s){Check(s.Decide(bs::SplitComplete,1,1,270)==1&&s.Decide(bs::Share,0,1,271)==2,"handover without second loss");});
            h.With([](auto& s){Check(!s.Decide(bs::Share,0,0,320),"host ended damage sharing");});
            deliver(h,g,b.scope,325);
            g.With([](auto& s){Check(!s.Decide(bs::Share,0,1,330),"host sharing phase ended");});
        }
        auto retry=b;++retry.attempt;
        g.Link(retry,20000);deliver(h,g,b.scope,1400);
        Check(g.With([](auto& s){return !s.peerAt&&s.local==bs::Plan{}&&s.hostPlan==bs::Plan{};}),"retry rejects old attempt");
    }
    std::puts("PASS r807 signed boss decisions, five consumed groups, two clamps, independent reserves, handover and retry");
}
inline void Controls(){
    bi::Census one;
    const auto guest=Here(br::Duo,false);
    one.Activate(guest);one.Draw(guest.scope,{br::duo[4].source,0x8000,16964},1100,2);
    Check(one.Copy().count==1&&!one.Copy().rows[0].registered,"play1 launch 1 guest rifle has no host proof");
    for(const auto delta:{2499u,2500u,2501u}){
        bs::State s{};s.Link(Here(br::Duo,false),20000,false);
        Check(s.Select(0,1000)==bs::Wait&&s.Select(0,3600)==bs::Wait,"queued reads keep inclusive deadline open");
        bs::Update u{s.room,s.sub,1,{19,12},{39,42},true,false,{2}};
        Check(s.Receive(u,3601,1000+delta),"valid delayed echo");
        s.through=3500;
        Check(s.Select(0,3602)==Id(delta<=2500)&&s.fallback==(delta>2500),"original read time");
        auto reconnect=Here(br::Duo,false);++reconnect.scope;
        s.Link(reconnect,20000,false);
        Check(!s.Receive(u,3603,3603)&&s.Select(1,3604)==Id(delta<=2500),"sticky choice after reconnect");
    }
    bs::State stalled{};stalled.Link(Here(br::Court,false),20000,false);
    Check(stalled.Select(Sid("easy"),100)==bs::Wait&&stalled.Select(Sid("easy"),7599)==bs::Wait&&
          stalled.Select(Sid("easy"),7600)==Sid("easy")&&stalled.fallback,"worker grace cap");
    bs::Plan p{1};
    for(unsigned i=2;i<bs::Slots;++i){
        const auto id=bs::Member(br::Court,i);
        Check(p.Record(br::Court,i,br::court[bs::sources[i]].source,i==2||i==8?0:id),"record failed call");
        Check(p.Permits(br::Court,id)==(i!=2&&i!=4&&i!=8&&i!=9&&i!=11),"refuse shifted occurrences only");
    }
    Check(!p.Record(br::Court,12,br::court[9].source,bs::Member(br::Court,12)),"no result replay");
    Check(!bi::EligibleId(br::Court,bi::ScriptId(br::court[7].source,3))&&
        !bi::EligibleId(br::Court,Sid("npc-infected-clicker-courthouse-carpark-2-0"))&&
        !bi::EligibleId(br::Duo,br::Captain)&&!bi::EligibleId(br::Rat,br::Special)&&
        !bi::NamedKey(br::Duo,br::Captain,Sid("scar"),0x2b9c020,1)&&
        !bi::NamedKey(br::Court,br::court[1].source,saved::Runner,0x2b9e658,2)&&
        bs::ScriptPlacement(br::Carried,{br::Boss,br::Rat,12,6})&&
        !bs::ScriptPlacement(br::Carried,{br::Boss,br::Theater,12,6}),"no room leakage, wrong species or carried correction");
    namespace hp=standalone::boss_setup;
    for(unsigned factor:{1u,2u,8u}){
        standalone::encounter_scaling::EncounterHistory history;
        hp::Key k{11,12,6,9,br::Duo};hp::Agreement a{k,1000,factor,8,false};
        for(unsigned i:{0u,1u}){
            hp::Sample v{k,100,br::Duo,4,br::duo[i].source,500,500};v.alive=true;
            Check(history.Setup(v,a,true)==factor,"both duo setters");
            Check(!history.Setup(v,a,true),"duplicate setter");
        }
        hp::Sample again{k,101,br::Duo,4,br::duo[0].source,500,500};again.alive=true;
        Check(!history.Setup(again,a,true),"Archer after Brute does not heal");
    }
    std::puts("PASS r807 deadlines, queued reads, failure quarantine, exact roles, scaled duo and no replay heal");
}

// The archived wave journals provide IDs and local generations, not live handles.
// Unknown rig, faction, health, native returns and terminal calls are simulated.
struct Draw {
    Id sub,id;
    unsigned pc1,pc3,redraw1{},redraw3{};
};
constexpr Draw observed[]{
    // play1 launch 1 (PC1 host) stopped before the host's rifle was observed.
    {br::Duo,br::duo[0].source,19927,13053},{br::Duo,br::duo[1].source,20055,13184},
    {br::Duo,br::duo[2].source,16663,9761},{br::Duo,br::duo[3].source,16680,9770},
    // play1 launch 3 (PC3 host).
    {br::Duo,br::duo[0].source,20389,19762},{br::Duo,br::duo[1].source,20518,19894},
    {br::Duo,br::duo[2].source,17127,16475,33983},{br::Duo,br::duo[3].source,17146,16492},
    {br::Duo,br::duo[4].source,22210,20654,0,26786},{br::Duo,br::duo[5].source,32357,26181},
    // play2 and play5.
    {br::Rat,br::Main,16786,9234},{br::Rat,br::Carried,20350,12484},
    {br::Rat,br::Main,15669,13914},{br::Rat,br::Carried,19121,17312},{br::Rat,br::Detached,19326,17520},
    // play3 in original call order (PC3 drew the second Runner before the first).
    {br::Court,br::King,17217,9044},
    {br::Court,bs::Member(br::Court,0),20163,11992,124507,62018},
    {br::Court,bs::Member(br::Court,1),20166,11995,148982,29283},
    {br::Court,bs::Member(br::Court,2),59546,28606,91250,42780},
    {br::Court,bs::Member(br::Court,3),59548,28608,101782,55363},
    {br::Court,bs::Member(br::Court,4),153811,83893,173324,105357},
    {br::Court,bs::Member(br::Court,5),153813,83895,171760,95739},
    {br::Court,bs::Member(br::Court,6),153815,83897,164910,108447},
    {br::Court,bs::Member(br::Court,7),204722,124808,224953,135247},
    {br::Court,bs::Member(br::Court,8),204724,124810}
};
struct Scene : saved::Scene {
    unsigned writes{};
    static bool ScriptedHealth(Id){return true;}
    void SetHealth(Id,float hp){reading.health=hp;++writes;}
    void Poll(Id at){now=at;roster->AfterStandaloneFrame(*this,ej::VmCallSite,1);}
};
inline void SetSeat(const bi::Room& room){
    bs::channel.With([&](auto& s){
        s={};s.Link(room,15000,false);s.peerAt=1000;
        if(room.sub==br::Court)s.local={6,2,8191,8191};
        if(room.sub==br::Duo)s.local={2,1,7,7};
        if(room.sub==br::Rat)s.local.phase=1;
        s.hostPlan=s.local;
    });
}
inline void Replay(Draw data,bool reverse){
    const auto id=data.id;
    const auto* role=bi::ExactRole(data.sub,id);
    Check(role&&bi::EligibleId(data.sub,id),"recorded actor role");
    constexpr Id types[]{Sid("scar"),saved::Runner,saved::Stalker,saved::Clicker,Sid("infected-shambler"),
        Sid("named-bloater"),bi::SpecialType};
    const auto host=Here(data.sub,true),guest=Here(data.sub,false);
    auto h=std::make_unique<bi::Book>(),g=std::make_unique<bi::Book>();
    saved::Start(*h,true);saved::Start(*g);
    Scene a,b;a.roster=h.get();b.roster=g.get();
    auto enroll=[&](Scene& scene,const bi::Room& room,unsigned generation){
        auto r=saved::Draw(id,generation,types[unsigned(role->kind)],false);
        if(data.sub==br::Duo)r.signature.npcClass=0x2b9c020;
        r.skeleton=41;r.faction=5;r.playerFaction=3;scene.generation=generation;
        bs::channel.With([](auto& s){s={};});
        bi::Admit(*scene.roster,room,r,1000);
        Check(!r.registered,"draw alone never grants a life");
        SetSeat(room);
        auto bad=r;bad.ambiguous=true;
        bi::Admit(*scene.roster,room,bad,1000);Check(!bad.registered,"two bodies refused");
        bi::Admit(*scene.roster,room,r,1000);
        Check(r.registered&&r.named&&r.spawner&&!standalone::wave_spawns::WaveTemplate(r.spawner),"named domain");
        return r;
    };
    auto x=enroll(a,host,reverse?data.pc3:data.pc1),y=enroll(b,guest,reverse?data.pc1:data.pc3);
    const auto send=[](Scene& from,Scene& to,const bi::Room& room,Id now){
        ej::EnemyPage p{},decoded{};
        Check(from.roster->Build(now,true,room.hosting?room.host:room.guest,room.hosting?room.guest:room.host,p)&&
            ej::DecodeEnemies(ej::EncodeEnemies(p),decoded),"ordinary signed channel payload");
        to.roster->Receive(decoded,now+1);
    };
    a.reading.health=b.reading.health=100;
    a.Poll(1005);send(a,b,host,1010);b.Poll(1020);send(b,a,guest,1025);
    a.Poll(1260);b.Poll(1260);
    bi::Admit(*h,host,x,1265);bi::Admit(*g,guest,y,1265);
    Check(x.paired&&y.paired&&x.spawner==y.spawner&&x.peer==id&&y.peer==id,"both seats paired");
    Id t=1500;
    for(float hp:{70.f,84.f,1.f}){
        a.reading.health=hp;a.Poll(t);send(a,b,host,t+5);b.Poll(t+10);
        Check(b.reading.health==hp&&a.writes==0,"one host health history including clamp");
        t+=260;
    }
    for(unsigned redraw:{data.redraw1,data.redraw3,x.body.generation+1})if(redraw){
        auto next=x;next.registered=0;next.body.generation=redraw;
        SetSeat(host);bi::Admit(*h,host,next,t);
        Check(!next.registered&&h->ScriptFree()==ej::MaxEnemies-1,"no replacement enrollment");
    }
    a.dead=true;a.Poll(t);send(a,b,host,t+5);
    b.holding=true;b.Poll(t+10);b.Poll(t+300);
    Check(!b.issues,"committed move retained");
    b.holding=false;b.Poll(t+550);send(a,b,host,t+570);b.Poll(t+820);b.Poll(t+1600);
    Check(b.issues==1&&g->Local(id).killed&&!g->Local(id).guestDeathReported,"one death per verified life");
}
inline void Run(){
    Protocol();Controls();
    for(bool reverse:{false,true}){
        for(auto d:observed)Replay(d,reverse);
        for(unsigned slot=9;slot<bs::Slots;++slot)Replay({br::Court,bs::Member(br::Court,slot),101,201},reverse);
        Replay({br::Duo,br::duo[6].source,107,207},reverse);
    }
    bs::channel.With([](auto& s){s={};});
    std::puts("PASS r807 play1/2/3/5 both hosts, 25 observed and five synthetic lives, one HP history, replacement and held death");
}
}
