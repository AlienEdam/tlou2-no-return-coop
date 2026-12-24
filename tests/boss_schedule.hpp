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
            g.With([](auto& s){Check(s.Decide(bs::SplitComplete,1,1,270)==1&&s.healthPairs&&s.Decide(bs::Share,0,1,271)==1,"handover alone cannot suppress local loss");});
            h.With([](auto& s){Check(!s.Decide(bs::Share,0,0,320),"host ended damage sharing");});
            deliver(h,g,b.scope,325);
            g.With([](auto& s){Check(s.hostPlan.phase==2&&s.Decide(bs::Share,0,1,330)==1,"phase alone cannot replace the original setter");});
        }
        auto retry=b;++retry.attempt;
        g.Link(retry,20000);deliver(h,g,b.scope,1400);
        Check(g.With([](auto& s){return !s.peerAt&&s.local==bs::Plan{}&&s.hostPlan==bs::Plan{};}),"retry rejects old attempt");
    }
    std::puts("PASS r807 signed boss decisions, five consumed groups, two clamps, independent reserves, handover and retry");
}
inline void Ordering(){
    for(unsigned host=0;host<6;++host)for(unsigned guest=0;guest<6;++guest)
    for(unsigned count=1;count<=5;++count)for(bool first:{false,true})for(bool fallback:{false,true}){
        bs::State s{};
        s.Link(Here(br::Court,false),20000,false);
        const unsigned opening=host<2?0:host<4?1:3;
        bs::Update u{s.room,s.sub,1,{19,12},{39,42},true,false,{host+1,0,opening,opening}};
        Check(s.Receive(u,1000,1000)&&s.Select(bs::levels[guest],1010)==bs::levels[host],"Court choice");
        for(unsigned i=0;i<count;++i){
            if(!first)Check(s.Decide(bs::Request,i,1,1100)&&!s.Decide(bs::Wave,i,2,1100),"health first waits");
            ++u.serial;u.plan.issued|=bs::Group(i);
            Check(s.Receive(u,1120,1120)&&s.Decide(bs::Wave,i,2,1130)==1,"host release");
            Check(!s.Decide(bs::Wave,i,2,1130),"release cannot repeat");
            Check(s.Decide(bs::Consume,i,1,1131)&&!s.Decide(bs::Consume,i,1,1132),"one table lookup");
            if(fallback&&i+1==count)s.Stop("walk");
            Check(!s.Decide(bs::Request,i,1,1140),"covered request cannot set next flag");
        }
        Check(!s.Decide(bs::Consume,5,1,1149),"reject out-of-bounds member action");
        Check(s.Decide(bs::Wave,count,2,1150)==(fallback&&count<5?2u:0u),"no sixth wait or fallback lookup");
        Check(s.Decide(bs::Request,count,1,1150)==(count<5),"only a new threshold can request");
        auto next=Here(br::Court,false);++next.attempt;s.Link(next,20000,false);
        Check(!s.released&&s.Decide(bs::Request,0,1,1160),"new attempt can request wave zero");
    }
    for(unsigned event:{37u,38u})for(unsigned mode=0;mode<4;++mode){
        bs::State s{};const auto here=Here(br::Duo,false);s.Link(here,20000,false);
        bs::Update u{s.room,s.sub,1,{19,12},{39,42},true,false,{2}};
        Check(s.Receive(u,1000,1000)&&s.Select(0,1010)==1,"rifle settled");
        if(mode==3)s.Stop("already local");
        unsigned count{};Id when{};
        for(Id t=2000;t<=12000;t+=20){
            s.through=t;
            if(mode==1&&t==5100){
                ++u.serial;u.plan.phase=1;Check(s.Receive(u,t,t),"host recovered");
            }
            const bool signal=t==2000||(mode==2&&t==6000);
            if(s.Decide(bs::Combat,1,signal,t)){++count;when=t;}
            if(t==2000&&mode!=3){
                auto copy=s;auto retry=here;++retry.attempt;copy.Link(retry,20000,false);copy.Stop("retry");
                Check(!copy.combatPending&&!copy.Decide(bs::Combat,1,0,t+1),"retry discards old trigger");
            }
        }
        Check(count==1&&!s.combatPending&&when==(mode==3?2000u:mode==1?5100u:5300u),
              event==37?"one death transition":"one tension transition");
    }
    std::puts("PASS r807 Courthouse both orders through fallback and retry, two lost combat triggers and six controls");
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
struct Loss {unsigned maximum{},hp{},hit{},oldMax{};bool currentFirst{},pollFirst{},activeMain{};};
inline void Replay(Draw data,bool reverse,Loss loss={}){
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
    if(loss.maximum){
        bs::State hs{},gs{};
        hs.Link(host,15000,false);gs.Link(guest,15000,false);
        hs.healthPairs=gs.healthPairs=true;hs.peerAt=gs.peerAt=1200;
        const unsigned phase=id==br::Main&&!loss.activeMain?2u:1u;
        hs.local.phase=gs.local.phase=gs.hostPlan.phase=phase;
        Id tick=1500;
        const auto call=[&](bs::State& s,bs::Operation op,Id param,Id value,bool replacement=false){
            auto& scene=s.host?a:b;
            auto key=scene.roster->Local(id).key;
            const std::array<Id,7> args{bs::Command,br::Rat,op,id,0,param,value};
            return bi::ScriptHealth(s,*scene.roster,key,{scene.handle,scene.generation+unsigned(replacement)},args,tick);
        };
        const auto bits=[](unsigned n){return Id(std::bit_cast<std::uint32_t>(float(n)));};
        if(loss.activeMain){
            // Only the main is enrolled. Its first observation was sampled
            // at 1005, sent at 1010 and received at 1011.
            tick=2506;
            Check(call(gs,bs::Share,0,0)==bs::Wait&&
                  call(gs,bs::OfferHealth,bs::LocalEffect,0)==bs::AlreadyApplied&&
                  !gs.main.applied&&!gs.main.serial&&gs.local.phase==1,"paired main defers a local reset at 1500 ms");
            auto gap=gs;
            ++tick;
            Check(!call(gap,bs::Share,0,0)&&!call(gap,bs::OfferHealth,bs::LocalEffect,0)&&
                  !gap.main.applied&&!gap.main.serial,"expired observation permits stock without consuming a step");
            tick=2513;
            Check(call(hs,bs::OfferHealth,bs::FightUpdate,0)&&
                  !call(hs,bs::TakeHealth,bits(loss.maximum),bits(loss.hp)),"host still sharing after guest cutoff");
            send(a,b,host,2520);tick=2522;
            for(auto* seat:{&gs,&gap}){
                const auto priorMax=seat==&gap?loss.oldMax:loss.maximum;
                Check(call(*seat,bs::OfferHealth,bs::FightUpdate,0)==loss.maximum&&
                      call(*seat,bs::TakeHealth,bits(priorMax),bits(500))==loss.hp&&
                      seat->main.applied==1&&!call(*seat,bs::OfferHealth,bs::FightUpdate,0),
                      "first fresh page restores current and maximum once");
            }
            a.reading.health=float(loss.hp-20);a.Poll(2600);
            send(a,b,host,2630);tick=2632;
            Check(call(gap,bs::OfferHealth,bs::LocalEffect,0)==loss.maximum&&
                  call(gap,bs::TakeHealth,bits(loss.maximum),bits(loss.hp))==loss.hp-20&&
                  gap.main.applied==1&&gap.hostPlan.phase==1,"same-step main wound wins during a local reset");
            return;
        }
        const auto source=id==br::Main?0:bits(950-loss.hit);
        Check(!call(hs,bs::OfferHealth,1,source),"host runs original");
        Check(!call(gs,bs::OfferHealth,0,0),"missing delivery stays local");
        auto bounds=hs;
        Check(!call(bounds,bs::PublishHealth,0x1000001,1),"out-of-range maximum refused before conversion");
        Check(!call(hs,bs::PublishHealth,loss.maximum,loss.hp,true),"replacement host refused");
        Check(call(hs,bs::PublishHealth,loss.maximum,loss.hp),"publish paired result");
        ej::EnemyPage page{},read{},scalar{};
        if(loss.currentFirst){
            Check(h->Build(1510,true,host.host,host.guest,scalar),"earlier roster serial");
            scalar.entries[0].parameters={};
        }
        Check(h->Build(1620,true,host.host,host.guest,page)&&page.count==1,"emit parameters");
        ej::Digest secret{};secret[0]=9;ej::Signer signer(secret);
        auto wire=signer.SignEnemies(page);
        Check(signer.Authentic(wire)&&ej::DecodeEnemies(std::span(wire).first(ej::EnemyPayloadBytes),read)&&read==page,
              "signed maximum with same-sample current HP");
        wire[48]^=1;Check(!signer.Authentic(wire),"signed maximum cannot change");
        const auto& e=read.entries[0];
        Check(e.parameters.maximum==loss.maximum&&e.health==float(loss.hp)&&e.parameters.phase==phase&&
              e.parameters.sequence==1&&!e.location&&!e.occurrence&&
              std::bit_cast<std::uint32_t>(e.parameters.sourceHp)==source,"bound named result");
        auto invalid=read;invalid.entries[0].parameters.maximum=loss.hp-1;
        Check(!ej::DecodeEnemies(ej::EncodeEnemies(invalid),invalid),"invalid health fraction");
        invalid=read;invalid.entries[0].parameters.phase=3;
        Check(!ej::DecodeEnemies(ej::EncodeEnemies(invalid),invalid),"unknown phase rejected");
        if(loss.currentFirst){
            g->Receive(scalar,1621);b.Poll(1630);
            Check(b.reading.health==float(loss.hp),"ordinary current HP arrived first");
        }
        g->Receive(read,1640);g->Receive(read,1641);
        if(!loss.currentFirst){b.Poll(1645);Check(!b.writes,"combined result precedes scalar correction");}
        tick=1660;
        const auto check=[&](bs::State& state,bs::Operation op,Id word,Id v,bool replaced=false){
            const std::array<Id,7> args{bs::Command,br::Rat,op,id,0,word,v};
            return bi::ScriptHealth(state,*g,g->Local(id).key,{b.handle,b.generation+unsigned(replaced)},args,tick);
        };
        auto lost=gs;lost.Stop("delivery failed");
        auto unpaired=gs;
        const std::array<Id,7> absent{bs::Command,br::Rat,bs::OfferHealth,id,0,1,source};
        Check(!bi::ScriptHealth(unpaired,*g,{}, {},absent,1650),"unpaired original action");
        auto retry=guest;++retry.attempt;
        unpaired.Link(retry,20000,false);
        Check(!unpaired.detached.applied&&!unpaired.main.applied&&!check(unpaired,bs::OfferHealth,0,0),"no result after retry");
        Check(!check(lost,bs::OfferHealth,1,source)&&!check(gs,bs::OfferHealth,0,0,true),"fallback or changed body");
        auto other=gs;other.healthPairs=false;
        Check(!check(other,bs::OfferHealth,1,source),"requires capability");
        auto early=gs,local=gs,retired=gs,pending=gs;
        Check(check(gs,bs::OfferHealth,!loss.pollFirst,loss.pollFirst?0:source)==loss.maximum,"matching maximum");
        const auto current=bits(loss.currentFirst?loss.hp:loss.oldMax);
        Check(!check(gs,bs::TakeHealth,bits(loss.oldMax),current,true),"replacement between offer and take");
        Check(check(gs,bs::TakeHealth,bits(loss.oldMax),current)==loss.hp,"consume current and maximum once");
        if(loss.pollFirst)Check(check(gs,bs::OfferHealth,1,source)==bs::AlreadyApplied,"late duplicate debit blocked");
        Check(!check(gs,bs::TakeHealth,bits(loss.oldMax),current)&&!check(gs,bs::OfferHealth,0,0),"no repeated write");
        if(id==br::Main)return;
        const auto next=bits(950-2*loss.hit);
        const unsigned after=loss.hp-3*loss.hit/4;
        const auto predict=[&](bs::State& s,Id witness,unsigned hp){
            Check(!check(s,bs::OfferHealth,bs::LocalEffect,witness),"uncovered callback predicts");
            Check(!check(s,bs::PublishHealth,hp,hp),"guest setter is only a prediction");
        };
        // A guest can predict more than one hit before receiving anything.
        // Neither prediction is a reason to discard a complete host row.
        local.healthPairs=false;predict(local,source,loss.hp);predict(local,next,after);local.healthPairs=true;
        Check(!local.detached.applied&&check(local,bs::OfferHealth,0,0)==loss.maximum&&
              check(local,bs::TakeHealth,bits(after),bits(after))==loss.hp&&local.detached.applied==1,
              "only host steps count, including after two predictions");
        Check(check(early,bs::OfferHealth,0,0)==loss.maximum&&
              check(early,bs::TakeHealth,bits(loss.oldMax),current)==loss.hp,"independent delivery");
        auto delayed=early;
        Check(check(delayed,bs::OfferHealth,1,source)==bs::AlreadyApplied&&delayed.detached.applied==1,
              "late first event after host-only delivery");
        predict(early,next,after);
        Check(early.detached.applied==1&&!check(early,bs::OfferHealth,0,0),"cached page cannot undo a new equal hit");
        Check(!check(pending,bs::OfferHealth,bs::PriorHit,source)&&
              check(pending,bs::OfferHealth,bs::PriorHit,next)==loss.maximum&&
              check(pending,bs::TakeHealth,bits(loss.oldMax),current)==loss.hp,"catch up before a distinct hit");
        predict(pending,next,after);
        Check(pending.detached.applied==1,"no guest step between the two hits");
        Check(check(retired,bs::OfferHealth,0,0)==loss.maximum,"offer before reset");
        auto reset=retired;reset.hostPlan.phase=2;
        Check(!check(reset,bs::TakeHealth,bits(370),bits(290))&&!check(reset,bs::OfferHealth,0,0),
              "host reset preserves 290/370");
        retired.local.phase=2;
        Check(check(retired,bs::TakeHealth,bits(370),bits(290))==loss.hp&&retired.detached.applied==1,
              "local cutoff cannot retire an offered host row for the detached body");
        // The same life receives a later result while a take is pending.
        Check(!call(hs,bs::OfferHealth,1,next)&&call(hs,bs::PublishHealth,after,after),"second host result");
        send(a,b,host,1720);tick=1730;
        Check(check(early,bs::OfferHealth,0,0)==after&&
              check(early,bs::TakeHealth,bits(after),bits(after))==bs::AlreadyApplied,
              "predicted pair confirmed without another write");
        Check(check(local,bs::OfferHealth,0,0)==after&&check(local,bs::TakeHealth,bits(loss.hp),bits(loss.hp))==after,
              "later row replaces the first host step");
        Check(check(gs,bs::OfferHealth,0,0)==after,"second offer");
        const unsigned third=after-15;
        Check(!call(hs,bs::OfferHealth,1,bits(930-2*loss.hit))&&call(hs,bs::PublishHealth,third,third),"third host result");
        send(a,b,host,1820);tick=1830;
        Check(!check(gs,bs::TakeHealth,bits(loss.maximum),bits(loss.hp)),"changed result before take");
        for(auto* seat:{&gs,&local,&early}){
            Check(check(*seat,bs::OfferHealth,0,0)==third&&check(*seat,bs::TakeHealth,bits(after),bits(after))==third&&
                  seat->detached.applied==3&&!check(*seat,bs::OfferHealth,0,0),"third delivered once despite gap");
        }
        // Force a fresh envelope around an older, otherwise valid result.
        read.serial+=20;g->Receive(read,1835);g->Receive(read,1836);tick=1840;
        Check(!check(gs,bs::OfferHealth,0,0)&&!check(gs,bs::TakeHealth,bits(third),bits(third)),"out-of-order result");
        // A later envelope can correct either field at the very same step.
        auto correction=read;correction.serial+=1;
        auto& row=correction.entries[0];
        row.parameters.sequence=3;row.parameters.maximum=368;row.health=350;
        g->Receive(correction,1845);tick=1850;
        Check(check(gs,bs::OfferHealth,0,0)==368&&check(gs,bs::TakeHealth,bits(370),bits(370))==350&&
              gs.detached.applied==3,"same-step wound corrects 370/370 to 350/368");
        g->Receive(correction,1851);
        Check(!check(gs,bs::OfferHealth,0,0),"same envelope is a duplicate");
        ++correction.serial;g->Receive(correction,1852);tick=1853;
        Check(check(gs,bs::OfferHealth,0,0)==368&&check(gs,bs::TakeHealth,bits(368),bits(350))==bs::AlreadyApplied,
              "fresh unchanged row needs no setter");
        b.reading.health=float(third);const auto before=b.writes;
        b.Poll(1870);b.Poll(2090);
        Check(b.writes==before&&b.reading.health==float(third),"later scalar polls cannot replay a tagged row");
        // The schedule can end sharing before the next roster page. The
        // inactive detached snapshot must survive a delayed active page.
        auto closed=gs;closed.hostPlan.phase=2;
        const std::array<Id,7> share{bs::Command,br::Rat,bs::Share,id,1,0,next};
        const auto decide=[&](bs::State& state){
            return bi::ScriptHealth(state,*g,g->Local(id).key,{b.handle,b.generation},share,tick);
        };
        Check(!decide(closed)&&!check(closed,bs::OfferHealth,0,0),"schedule closes detached sharing before main reset");
        closed.Stop("connection lost");
        Check(decide(closed)==1&&!check(closed,bs::OfferHealth,1,next),"unreachable runs original");
        ++correction.serial;row.parameters={362,1,2,0};row.health=290;
        g->Receive(correction,1860);tick=1861;
        Check(check(gs,bs::OfferHealth,0,0)==362&&check(gs,bs::TakeHealth,bits(324),bits(260))==290&&
              !decide(gs)&&check(gs,bs::OfferHealth,1,next)==bs::AlreadyApplied,
              "inactive snapshot corrects extra loss even before schedule");
        read.serial=correction.serial+1;g->Receive(read,1862);tick=1863;
        Check(!check(gs,bs::OfferHealth,0,0)&&!decide(gs),"old active row cannot restart sharing");
        // Sample the two values together between setters, including after
        // a direct wound and when the original inactive setter was skipped.
        hs.local.phase=2;tick=2000;
        Check(call(hs,bs::OfferHealth,bs::FightUpdate,0)==1&&
              !call(hs,bs::TakeHealth,bits(362),bits(290)),"host takes a read-only snapshot");
        ej::EnemyPage sample{};
        Check(h->Build(2010,true,host.host,host.guest,sample)&&sample.entries[0].parameters.phase==2&&
              sample.entries[0].parameters.maximum==362&&sample.entries[0].health==290,"host publishes final detached pair");
        a.reading.health=280;a.Poll(2080);
        Check(h->Build(2130,true,host.host,host.guest,sample)&&sample.entries[0].parameters.sequence==1&&
              sample.entries[0].parameters.maximum==362&&sample.entries[0].health==280,"same-step direct wound retains maximum");
        return;
    }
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
    Protocol();Controls();Ordering();
    for(bool host:{false,true}){
        bs::State state{};
        state.Link(Here(br::Court,host),9000,false);
        state.peerAt=100;
        for(unsigned n:{1u,2u}){
            state.hostPlan.phase=n;
            Check(state.Decide(bs::Phase,n,host,101,false)&&state.local.phase==n-1,"preview does not spend release");
            Check(!state.ClaimCourt(n,host,102,[]{return false;})&&state.local.phase==n-1,"refused body keeps release");
            Check(state.ClaimCourt(n,host,103,[]{return true;})&&state.local.phase==n,"retry publishes once");
            Check(!state.ClaimCourt(n,host,104,[]{return true;}),"never repeat a clamp");
        }
    }
    std::puts("PASS r813 host and guest keep both Courthouse releases through a refused first claim");
    for(bool first:{false,true})for(bool poll:{false,true}){
        for(unsigned scale:{1u,2u,8u})for(unsigned initial:{400u,600u,800u})for(unsigned hit:{20u,40u,48u}){
            const auto after=initial*scale-3*hit/4;
            Replay({br::Rat,br::Detached,19326,17520},first,{after,after,hit,initial*scale,first,poll});
        }
        Replay({br::Rat,br::Main,16786,9234},first,{1043,500,0,1900,first,poll});
    }
    std::puts("PASS r807 signed Rat King current and maximum, 27 shared losses and reset, both arrival orders, replacement and retry");
    std::puts("PASS r807 ordered Rat King steps, host-only and equal hits, late fallback, duplicates, reordering and reset");
    std::puts("PASS r807 host health overrides predictions, same-step wounds, both cutoff channels and inactive snapshots");
    for(bool reverse:{false,true}){
        Replay({br::Rat,br::Main,16786,9234},reverse,{1900,480,0,1900,false,false,true});
        Replay({br::Rat,br::Main,16786,9234},reverse,{1900,930,0,1000,false,false,true});
    }
    std::puts("PASS r807 independent main and detached health through local cutoffs and 1500/1501 ms roster gaps");
    for(bool reverse:{false,true}){
        for(auto d:observed)Replay(d,reverse);
        for(unsigned slot=9;slot<bs::Slots;++slot)Replay({br::Court,bs::Member(br::Court,slot),101,201},reverse);
        Replay({br::Duo,br::duo[6].source,107,207},reverse);
    }
    bs::channel.With([](auto& s){s={};});
    std::puts("PASS r807 play1/2/3/5 both hosts, 25 observed and five synthetic lives, one HP history, replacement and held death");
}
}
