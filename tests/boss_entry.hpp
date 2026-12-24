// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "../src/lib/join-run/flow.hpp"
#include <bit>
#include <thread>
#include "../src/encounter_scaling_channel.hpp"
#include "../src/encounter_outcome.hpp"

namespace boss_entry_tests {
namespace bs=standalone::boss_setup;
namespace es=standalone::encounter_scaling;
namespace br=standalone::boss_rooms;
namespace th=standalone::theater;
namespace eo=standalone::encounter_outcome;
namespace ej=encounter_join;
using Id=std::uint64_t;

inline Id Start(const ej::Signer& signer,Id sub,unsigned health,unsigned count){
    es::Channel host,guest;
    es::Settings configured{};configured.boss=health;configured.assault=count;
    host.Link({11,12,15,true},configured);
    guest.Link({11,12,15,false},es::Defaults);
    Id word{};
    Check(!host.BossStart(sub,true,100,100,word)&&!word,"boss waits for agreement");
    host.SendDue(signer,110,[&](auto bytes){guest.Receive(signer,bytes,111);});
    Check(!host.BossStart(sub,true,100,112,word),"an offer is not an agreement");
    guest.SendDue(signer,350,[&](auto bytes){host.Receive(signer,bytes,351);});
    Check(host.BossStart(sub,true,100,352,word)&&bs::Choice::Decode(word)==bs::Choice{sub,health,count,true},
          "signed echo supplies host values before the guest's next lease");
    Check(!guest.Expiry(352),"guest confirmation deliberately delayed");
    ej::BoardState board{true,{},14};board.digest[0]=6;
    ej::Session h(ej::Role::Host,11),g(ej::Role::Join,12);
    ej::JoinLatch latch;
    auto fresh=[&]{return board;};
    auto decode=[&](const ej::Message& m){
        auto bytes=signer.Sign(m);ej::Message decoded{};
        Check(signer.Authentic(bytes)&&ej::Decode(std::span(bytes).first(ej::PayloadBytes),decoded),"signed board message");
        bytes[44]^=1;Check(!signer.Authentic(bytes),"changed setting rejected");
        return decoded;
    };
    h.Tick(360,true,board,nullptr,[&](auto m){g.Receive(decode(m),361,&latch,fresh,[](auto){});});
    g.Tick(362,true,board,&latch,[&](auto m){h.Receive(decode(m),363,nullptr,fresh,[](auto){});});
    Check(h.SupportsBossStart()&&h.SupportsTheaterDecision()&&h.PeerBoard()==board,"addressed capability preserves board count");
    h.BeginStart(13,false,board,365,word);
    ej::Message start{};
    auto copy=[&](const auto& m){if(m.type==ej::Type::Start)start=decode(m);};
    h.Tick(366,true,board,nullptr,copy);
    Check(start.rulesId==word&&h.BossSettings()==word,"choice carried by original start");
    h.Tick(567,true,board,nullptr,copy);
    g.Receive(start,568,&latch,fresh,[](auto){});
    Check(!g.Following()&&g.BossSettings()==word&&latch.Now()==ej::Phase::Armed,"published before travel");
    auto conflict=start;conflict.rulesId=bs::Choice{sub,1,1,false}.Encode();
    g.Receive(decode(conflict),569,&latch,fresh,[](auto){});
    Check(g.BossSettings()==word&&latch.Begin(),"replay cannot revise the first choice");
    latch.Finish(570);g.Tick(571,true,board,&latch,[](auto){});
    Check(g.Following()&&g.BossSettings()==word&&!host.Expiry(3000),"choice survives load after lease expiry");
    ej::Message restart{};restart.sender=77;restart.receiver=12;
    g.Receive(decode(restart),3001,&latch,fresh,[](auto){});
    Check(!g.BossSettings(),"new host cannot inherit choice");
    return word;
}

inline void Health(const ej::Signer& signer){
    for(auto sub:bs::HealthRooms)for(unsigned factor=1;factor<=8;++factor){
        const unsigned count=sub==br::Theater&&factor==2?2:9-factor;
        const auto word=Start(signer,sub,factor,count);
        Check(bs::Managers(sub)[0]!=0,"pre-resolve each boss manager");
        for(bool host:{false,true}){
            // Play6 used different local attempts. The first status row
            // opened 16 ms after the guest setter and 32 after the host's.
            const Id arrived=host?88317203:351159078;
            const Id setup=host?88317218:351159109;
            const Id lease=host?88317250:351159125;
            bs::Key key{11,12,6,host?3u:1u,sub};
            bs::Entry entry;entry.Publish(key,word,arrived-10000);
            bs::Request r{key,br::Boss,sub,4,setup,true};
            const auto d=entry.Resolve(r);
            Check(d.matched&&d.rules.Matches(key,setup)&&d.rules.health==factor&&d.rules.count==count,
                  "both peers match before encounter history");
            es::EncounterHistory history;
            if(bs::Target(sub)){
                bs::Sample sample{key,setup,sub,4,bs::Target(sub),760,760};sample.alive=true;
                const auto f=history.Setup(sample,d.rules,d.matched);
                Check(f==factor,"verified health at first setter");
                // The garage already multiplied its total before this setter.
                const unsigned hp=sub==bs::Court?760:760*f;
                history.Readback(key,sub,sample.target,hp,hp,float(hp),float(hp),setup);
                history.Network({11,12,6,key.attempt,sub},host,true,true,"eligible",{},es::Defaults,lease+1800,lease);
                Check(history.Setup(sample,d.rules,true)==0,"repeat cannot heal");
                std::ostringstream json;history.Json(json);
                Check(json.str().find("\"attached\":1")!=std::string::npos&&
                      json.str().find("\"maxArg\":"+std::to_string(hp)+",\"currentArg\":"+std::to_string(hp))!=std::string::npos,
                      "pending stock arguments attach to the right encounter");
            }else{
                es::Fight fight;
                Check(fight.ForRoom(d)==factor&&fight.ForRoom(d)==factor,"total, both bodies and threshold share one factor");
                if(sub==bs::Rat)Check(fight.Secondary(0,700,610)==(factor>1)&&
                    !fight.Secondary(0,float(700*factor),610),"carried health counted once");
                auto retry=d;++retry.rules.key.start;retry.rules.health=1;
                Check(fight.ForRoom(retry)==1&&!fight.scaledMaximum[0],"retry clears phase and carried health");
            }
            for(unsigned i=0;i<10;++i){
                auto bad=r;
                switch(i){
                case 0:++bad.key.host;break;case 1:++bad.key.guest;break;case 2:++bad.key.start;break;
                case 3:++bad.key.attempt;break;case 4:++bad.key.sub;break;case 5:++bad.route;break;
                case 6:bad.active=false;break;case 7:bad.mode=0;break;case 8:bad.tick=arrived-10001;break;default:bad.node=br::Assault;
                }
                Check(!entry.Resolve(bad).matched,"wrong room, start, ticket, mode, practice or peer");
            }
            entry.Publish(key,bs::Choice{sub,1,1,false}.Encode(),lease);
            Check(entry.Resolve(r).rules.health==factor,"late agreement cannot revise setup");
            ++key.start;entry.Publish(key,bs::Choice{sub,1,1,false}.Encode(),lease+1);
            Check(!entry.Resolve(r).matched,"old callback refused after retry");
            r.key=key;r.tick=lease+2;
            Check(entry.Resolve(r).rules.health==1,"new signed start selects stock");
        }
    }
    es::Channel missing;Id word{};
    Check(!missing.BossStart(br::Theater,true,100,1099,word)&&missing.BossStart(br::Theater,true,100,1100,word)&&
          bs::Choice::Decode(word)==bs::Choice{br::Theater,1,1,false},"bounded missing agreement chooses stock");
    Check(!bs::Choice::Decode(word|0x80).sub&&!bs::Choice::Decode(word^0x200).sub&&
          !bs::Choice{br::Theater,2,3,false}.Encode(),"invalid starts never grant settings");
    Check(missing.BossStart(0,true,100,101,word)&&!word&&missing.BossStart(br::Resort,false,100,1100,word)&&
          !word,"ordinary starts and legacy peer");
    std::puts("PASS r811 signed boss starts, six rooms on both seats at 1-8x, play6 setup before history, late and missing agreement, retry");
}

inline void Arrivals(const ej::Signer& signer){
    const th::Room room{11,12,6,1};
    const bs::Key hk{11,12,6,3,br::Theater},gk{11,12,6,1,br::Theater};
    const bs::Choice c{br::Theater,2,2,true};
    th::Channel h,g;
    eo::Journal journal;
    using Window=eo::Journal::BirthWindow;
    Check(journal.Births(6,br::Theater,3)==Window::Pending,"no result yet");
    h.Link(room,18,true,2,0,false,3);
    journal.Begin(3,6,br::Theater,{88317203,6});
    Check(journal.ScoreToken(6)&&journal.Births(6,br::Theater,3)==Window::Open,
          "a result token at entry is not a score");
    journal.Suspend();
    Check(journal.Births(6,br::Theater,3)==Window::Pending,"suspension is not closure");
    journal.Begin(3,6,br::Theater,{88317218,6});
    Check(h.Open(hk,18,1,88317218,c,false,false)==th::Pending,"yield before the network worker");
    h.Link(room,18,true,2,88319050,false,3);
    g.Link(room,25,false,2,351160925,false,1);
    Check(g.Open(gk,25,1,351159125,c,true,false)==th::Pending,"no unilateral extras");
    h.SendDue(signer,88317250,[&](auto packet){Check(g.Receive(signer,packet,351159140),"guest sees host choice");});
    Check(g.Open(gk,25,1,351159140,c,true,false)==th::Pending,"guest commits before advertising");
    g.SendDue(signer,351159141,[&](auto packet){Check(h.Receive(signer,packet,88317266),"host sees guest confirmation");});
    Check(h.Open(hk,18,1,88317267,c,true,false)==18,"guest committed before host approval");
    h.SendDue(signer,88317267,[&](auto packet){Check(g.Receive(signer,packet,351159142),"host confirms path");});
    Check(g.Open(gk,25,1,351159142,c,true,false)==25,"temporary travel cannot close the book");
    std::ostringstream status;h.Json(status);
    Check(status.str().find("\"firstPeerDecision\":\"accepted\"")!=std::string::npos&&
          status.str().find("\"roomMatch\":1")!=std::string::npos&&
          status.str().find("\"lastDecision\":\"peer agreed\"")!=std::string::npos,"first request and decision");
    journal.Note(journal.Active(),eo::Event::Score,{88317300,6});
    Check(journal.Births(6,br::Theater,3)==Window::Closed,"real score closes optional arrivals");
    h.Link(room,18,true,2,88319050,true,3);h.Link(room,18,true,2,88319051,false,3);
    Check(!h.Open(hk,18,2,88317301,c,true,false),"terminal stays closed");
    h.Link(room,19,true,2,88319051,false,3);
    Check(!h.Open(hk,19,2,88317302,c,true,false),"reconnect cannot reopen a score");
    auto retry=hk;++retry.start;auto next=room;++next.run;
    h.Link(next,19,true,2,5100,false,3);
    std::ostringstream clean;h.Json(clean);
    Check(clean.str().find("\"firstRequest\":null")!=std::string::npos,"clear old diagnostics on retry");
    auto message=th::Update{room,false,1,2};
    h.Receive(signer,th::Encode(signer,message),3000);
    Check(h.Open(retry,19,1,3000,c,true,false)==th::Pending&&
          h.Open(retry,19,1,3599,c,true,false)==th::Pending&&
          !h.Open(retry,19,1,3600,c,true,false),"stale peer cannot authorize a retry");
    message.room=next;h.Receive(signer,th::Encode(signer,message),3601);
    Check(!h.Open(retry,19,2,3602,c,true,false),"late peer cannot change stock ordinals");
    std::puts("PASS r811 Theater first request, pending entry, signed peer decision, deadline, score and new start");
}
inline void Deadlines(const ej::Signer& signer){
    const th::Room room{11,12,6,1};
    const bs::Key hk{11,12,6,3,br::Theater},gk{11,12,6,1,br::Theater};
    const bs::Choice c{br::Theater,2,2,true};
    using th::Path;
    for(bool firstHost:{false,true})for(bool skew:{false,true})for(bool reverse:{false,true}){
        th::Channel h,g;
        const Id hostAt=1000+(skew&&!firstHost?256:0),guestAt=1000+(skew&&firstHost?256:0);
        const Id ht=skew?1656:firstHost?1592:1608,gt=skew?1656:firstHost?1608:1592;
        h.Link(room,18,true,2,6000,false,3);g.Link(room,25,false,2,6000,false,1);
        auto host=[&](Id now,Id phase=1){return h.Open(hk,18,phase,now,c,true,false);};
        auto guest=[&](Id now,Id phase=1){return g.Open(gk,25,phase,now,c,true,false);};
        Check(host(hostAt)==th::Pending&&guest(guestAt)==th::Pending,"both tracks wait for the first proof");
        auto packet=[&](th::Channel& from,Id t){
            std::vector<std::uint8_t> bytes;
            from.SendDue(signer,t,[&](auto b){bytes=b;});
            return bytes;
        };
        const auto H=packet(h,1000),G=packet(g,1000);
        auto onHost=[&]{h.Receive(signer,G,ht);Check(host(ht)!=18,"readiness is not commitment");};
        auto onGuest=[&]{g.Receive(signer,H,gt);Check(guest(gt)!=25,"no approval before commitment");};
        if(reverse){onGuest();onHost();}else{onHost();onGuest();}
        auto exchange=[&](th::Channel& from,th::Channel& to,Id at){
            const auto bytes=packet(from,at);
            th::Update u{};Check(th::Decode(signer,bytes,u),"signed path retransmitted");
            Check(to.Receive(signer,bytes,at+1),"decision received");return u.path[0];
        };
        if(ht-hostAt>=600)Check(exchange(h,g,1660)==Path::Stock,"host timeout ends the guest promise");
        if(gt-guestAt>=600)Check(exchange(g,h,1660)==Path::Stock,"guest timeout vetoes repeats");
        Check(!host(1662)&&!guest(1662),"both use original helper");
        Check(exchange(g,h,1800)==Path::Stock&&exchange(h,g,1800)==Path::Stock,"stock is repeated by both seats");
        h.Receive(signer,G,1850);g.Receive(signer,H,1850);
        h.Receive(signer,th::Encode(signer,{room,false,100,2,{},Path::Committed}),1860);
        g.Receive(signer,th::Encode(signer,{room,true,100,2,{},Path::Repeat}),1860);
        Check(!host(1900,2)&&!guest(1900,2),"late or reordered packets cannot change either decision");
        for(auto* side:{&h,&g}){
            const auto s=side->Snapshot();
            Check(!s.Ready(1,1900)&&s.path==th::Paths{Path::Stock,Path::Stock}&&!s.reserved&&!s.extras,
                  "ten original lives only");
        }
    }
    th::Channel late;
    late.Link(room,25,false,2,5000,false,1);
    late.Receive(signer,th::Encode(signer,{room,true,1,2}),1000);
    Check(late.Open(gk,25,1,1000,c,true,false)==th::Pending&&late.Open(gk,25,1,1600,c,true,false)==25,
          "commitment survives the wait for the final decision");
    late.Receive(signer,th::Encode(signer,{room,true,2,2,{},{Path::Stock,Path::Stock}}),1610);
    const th::Request original{th::Sources[0],1,0,0};
    Check(late.Member(25,original,1611,true,0,[](const auto&){return true;})==th::Construct&&
          late.Snapshot().path[0]==Path::Stock&&!late.TicketFor(0),"late stock preserves normal original pairing");
    Check(!late.Open(gk,25,2,2000,c,true,false),"later threshold remains stock");
    std::puts("PASS r811 Theater 592/608 ms and 256 ms skew in both orders, signed stock, late proof and zero reservations");
}

// Run the real signed channel with successful simulated constructors. Keep
// the play6 spawner order, including the stalker shared by the two tracks.
struct TheaterPair {
    const ej::Signer& signer;
    th::Channel h,g;
    const th::Room room{11,12,6,1};
    const bs::Key hk{11,12,6,3,br::Theater},gk{11,12,6,1,br::Theater};
    const bs::Choice choice{br::Theater,2,2,true};
    std::array<th::Proof,3> proof{};
    Id now{1000};
    explicit TheaterPair(const ej::Signer& sign):signer(sign){
        proof.fill({0,40,th::Witness::Live,true,false});
        Link();
    }
    void Link(){
        h.Link(room,18,true,2,100000,false,3,7,proof);
        g.Link(room,25,false,2,100000,false,1,8,proof);
    }
    Id Open(bool host,unsigned phase,Id at){
        return host?h.Open(hk,18,phase,at,choice,true,false):g.Open(gk,25,phase,at,choice,true,false);
    }
    th::Paths Send(bool host,Id sent,Id delivered){
        th::Update u{};
        (host?h:g).SendDue(signer,sent,[&](const auto& b){
            Check(th::Decode(signer,b,u),"both threshold decisions are signed");
            if(delivered)Check((host?g:h).Receive(signer,b,delivered),"peer recognizes threshold update");
        });
        Check(u.serial!=0,"a change of decision is sent immediately");
        return u.path;
    }
    void Agree(unsigned phase){
        now+=128;
        Send(true,now,now);Send(false,now,now);
        Check(Open(true,phase,now)==th::Pending&&Open(false,phase,now)==th::Pending,
              "neither readiness nor an earlier wave grants copies");
        Check(Send(false,now,now)[phase-1]==th::Path::Committed&&Open(true,phase,now)==18,"current guest promise");
        Check(Send(true,now,now)[phase-1]==th::Path::Repeat&&Open(false,phase,now)==25,"current host plan");
    }
    static bool Live(const th::State&){return true;}
    void Append(th::Request r,bool more){
        now+=128;Link();
        const auto i=th::Source(r.source);
        auto add=[&](th::Channel& side,Id scope){
            Check(side.Member(scope,r,now,true,0,Live)==th::Construct,"authorized member");
            const auto ticket=side.TicketFor(i);
            Check(ticket&&ticket.row.ordinal==proof[i].ordinal&&ticket.row.request==r,"exact occurrence");
            side.Constructed({ticket,3,0,ticket.row.id,th::Types[i],42,0,0,0,true});
            Check(side.Member(scope,r,now,false,ticket.row.id,Live)==Id(more),"shared append count");
        };
        add(h,18);Send(true,now,now);add(g,25);Send(false,now,now);
        ++proof[i].ordinal;
    }
    void First(){
        Agree(1);
        constexpr unsigned order[]{0,2,1};
        for(unsigned i=0;i<3;++i)for(unsigned copy=0;copy<3;++copy)
            Append({th::Sources[order[i]],1,i,copy},copy<2);
        Check(h.Snapshot().local.count==9&&g.Snapshot().local.count==9,"13 lives before second threshold");
    }
};

inline void Thresholds(const ej::Signer& signer){
    using th::Path;
    for(unsigned phase:{1u,2u})for(bool earlyHost:{false,true}){
        TheaterPair p(signer);
        if(phase==2)p.First();
        else{p.Send(true,p.now,p.now);p.Send(false,p.now,p.now);}
        const auto at=p.now+1904;
        Check(p.Open(true,phase,at)==th::Pending&&p.Open(false,phase,at)==th::Pending,"stale at threshold");
        Check(p.Send(!earlyHost,at,at+96)[phase-1]==Path::Ready,"no recycled approval");
        Check(p.Open(earlyHost,phase,at+96)==th::Pending,"one early receipt cannot approve");
        Check(!p.Open(!earlyHost,phase,at+600),"missing proof selects original helper");
        Check(p.Send(!earlyHost,at+600,at+601)[phase-1]==Path::Stock,"send stock even to a committed guest");
        Check(!p.Open(earlyHost,phase,at+601),"peer follows stock");
        Check(p.Send(earlyHost,at+601,at+2096)[phase-1]==Path::Stock,"late receipt carries stock");
        th::Paths late{Path::Committed,Path::Committed};
        p.h.Receive(signer,th::Encode(signer,{p.room,false,900,2,{},late}),at+2097);
        late.fill(Path::Repeat);
        p.g.Receive(signer,th::Encode(signer,{p.room,true,900,2,p.h.Snapshot().local,late}),at+2097);
        for(bool host:{false,true}){
            Check(!p.Open(host,phase,at+2098)&&!p.Open(host,2,at+6000),"late permission cannot revise stock");
            const auto state=(host?p.h:p.g).Snapshot();
            Check(state.path[phase-1]==Path::Stock&&state.reserved==(host&&phase==2?6u:0u)&&
                  th::Opening+th::Originals+state.extras==(phase==1?10u:16u),"ten or sixteen on both seats");
        }
    }
    for(unsigned phase:{1u,2u})for(bool host:{false,true}){
        TheaterPair p(signer);
        if(phase==2)p.First();
        p.Agree(phase);
        const th::Request r{th::Sources[1],phase,0,0};
        auto& side=host?p.h:p.g;
        const auto scope=host?18u:25u;
        const auto at=p.now+1;
        Check(side.Member(scope,r,at,true,0,[](const auto&){return false;})==th::Construct&&
              !side.TicketFor(1),"refused original keeps ordinary registration");
        Check(p.Send(host,at,at)[phase-1]==Path::Stock&&p.Send(!host,at,at)[phase-1]==Path::Stock,
              "refusal overrides the send interval on both seats");
        for(bool owner:{false,true}){
            auto& channel=owner?p.h:p.g;
            const auto token=owner?18u:25u;
            for(unsigned type:{1u,2u}){
                const th::Request next{th::Sources[type],phase,1,0},copy{next.source,phase,1,1};
                Check(channel.Member(token,next,at+1,true,0,p.Live)==th::Construct&&!channel.TicketFor(type)&&
                      channel.Member(token,copy,at+1,true,0,p.Live)==th::Skip,"ordinary originals only after refusal");
            }
        }
    }
    for(unsigned phase:{1u,2u})for(bool host:{false,true}){
        TheaterPair gap(signer);
        if(phase==2)gap.First();
        gap.Agree(phase);
        const auto at=gap.now+1800;
        Check(gap.Send(host,at,0)[phase-1]==Path::Stock,"expiry between callbacks stops the promise");
        Check(gap.Send(host,at+128,at+128)[phase-1]==Path::Stock,"repeat lost veto");
        Check(!gap.Open(!host,phase,at+129)&&gap.Send(!host,at+129,at+129)[phase-1]==Path::Stock&&
              !gap.Open(host,phase,at+130),"a fresh reply cannot restart a stopped track");
    }
    TheaterPair p(signer);
    p.First();p.Agree(2);
    p.Append({th::Sources[1],2,0,0},true);
    p.Link();
    const th::Request extra{th::Sources[1],2,0,1};
    const auto t=p.now+1;
    Check(p.h.Member(18,extra,t,true,0,p.Live)==th::Construct,"reserve before late stock");
    const auto ticket=p.h.TicketFor(1);
    Id token{};
    Check(p.h.Validate(ticket,p.proof[1],t,p.room,true,3,token)==th::Construct&&token==7,"live reservation");
    Check(p.g.Member(25,extra,t,true,0,[](const auto&){return false;})==th::Skip&&
          p.Send(false,t,t)[1]==Path::Stock,"guest cancellation between script and constructor");
    Check(p.h.Validate(ticket,p.proof[1],t,p.room,true,3,token)==th::Skip,"worker veto reaches the constructor before append");
    std::puts("PASS r811 Theater per-threshold agreement, 1904 ms lapse, 96/2096 ms both ways, 10/16 lives and stock veto");
}

struct Copies : TheaterPair {
    using TheaterPair::TheaterPair;
    static constexpr unsigned order[]{0,2,1,1,2,2};
    static th::Request At(unsigned index,unsigned copy){
        return {th::Sources[order[index]],index/3+1,index%3,copy};
    }
    th::Update Packet(bool host,Id at,Id delivered){
        th::Update u{};
        (host?h:g).SendDue(signer,at,[&](const auto& b){
            Check(th::Decode(signer,b,u),"signed prefix");
            if(delivered)Check((host?g:h).Receive(signer,b,delivered),"prefix recognized");
        });
        Check(u.serial!=0,"expected update");return u;
    }
    th::Ticket Reserve(bool host,th::Request r,Id at){
        auto& c=host?h:g;
        const auto i=th::Source(r.source);
        Check(c.Member(host?18:25,r,at,true,0,Live)==th::Construct,"exact request authorized");
        const auto t=c.TicketFor(i);
        Check(t&&t.row.request==r&&t.row.ordinal==proof[i].ordinal,"ticket for current number");
        return t;
    }
    th::Choice Last(bool host,th::Ticket t,Id at){
        Id token{};
        auto& c=host?h:g;
        const auto result=c.Validate(t,proof[th::Source(t.row.request.source)],at,room,host,host?3:1,token);
        if(result==th::Construct)Check(token==(host?7u:8u),"live birth window");
        return result;
    }
    static void Made(th::Channel& c,th::Ticket t){
        c.Constructed({t,3,0,t.row.id,th::Types[th::Source(t.row.request.source)],42,0,0,0,true});
    }
    void Match(unsigned extras){
        const auto a=h.Snapshot(),b=g.Snapshot();
        Check(a.extras==extras&&b.extras==extras&&a.local.count==b.local.count,"same number of actual extras");
        for(unsigned i=0;i<a.local.count;++i)Check(a.local.rows[i]==b.local.rows[i],"identical source, copy and ID");
    }
};

inline void InFlight(const ej::Signer& signer){
    using th::Path;
    for(unsigned phase:{1u,2u})for(bool gapAtHost:{false,true}){
        Copies p(signer);
        if(phase==2)p.First();
        p.Agree(phase);
        const auto i=(phase-1)*3;
        p.Append(p.At(i,0),true);p.Link();
        const auto r=p.At(i,1);
        const Id at=p.now;
        const auto early=p.Packet(gapAtHost,at+1728,at+1744);
        Check(!early.plan.Find(r),"last pre-append message");
        const auto t=p.Reserve(true,r,at+1776);
        Check(p.Last(true,t,at+1776)==th::Construct,"host has fresh permission");
        p.Made(p.h,t);
        Check(p.h.Member(18,r,at+1776,false,t.row.id,p.Live)==1,"host first extra");
        Check(p.Packet(gapAtHost,at+1808,at+1824).path[phase-1]==Path::Stock,"between callbacks proof expires");
        p.Packet(!gapAtHost,at+1824,0);
        if(!gapAtHost){
            Check(p.g.Member(25,r,at+1952,true,0,p.Live)==th::Wait,"guest stop is not a final host list");
            Check(p.Packet(true,at+1952,at+1968).plan.Find(r),"lost first notice comes back on stock");
        }
        const Id again=at+(gapAtHost?1952:1968);
        Check(p.g.Requested(),"still sample the roster after a stop");
        const auto guest=p.Reserve(false,r,again);
        Check(guest.row==t.row&&p.Last(false,guest,again)==th::Construct,"guest matches committed extra after stop");
        p.Made(p.g,guest);
        Check(!p.g.Member(25,r,again,false,t.row.id,p.Live),"no more than the announced copy");
        for(bool owner:{false,true}){
            auto& c=owner?p.h:p.g;
            const Id scope=owner?18:25;
            Check(c.Member(scope,p.At(i,2),again+1,true,0,p.Live)==th::Skip,"unmade extra cancelled");
            for(unsigned j=i+1;j<6;++j){
                if(j==3)Check(!p.Open(owner,2,again+2),"next threshold stays stock");
                Check(c.Member(scope,p.At(j,0),again+3,true,0,p.Live)==th::Construct&&
                      !c.TicketFor(p.order[j]),"all remaining originals register normally");
                Check(!c.Member(scope,p.At(j,0),again+4,false,1,p.Live),"ordinary append no longer earns copies");
            }
        }
        p.Match(phase==1?1:7);
    }
    std::puts("PASS r811 Theater 1728/1776/1808 ms both directions, 11/11 and 17/17 lives, lost first notice");
}

inline void StopAtEveryCopy(const ej::Signer& signer){
    enum Stage { Before,During,After };
    for(unsigned target=0;target<10;++target)for(auto stage:{Before,During,After}){
        Copies p(signer);
        th::Request r{};
        unsigned n{};
        for(unsigned j=0;j<6&&!r.copy;++j){
            if(j%3==0)p.Agree(j/3+1);
            p.Append(p.At(j,0),true);
            const unsigned count=j<4?2u:1u;
            for(unsigned k=1;k<=count;++k){
                if(n++==target){r=p.At(j,k);break;}
                p.Append(p.At(j,k),k<count);
            }
        }
        p.Link();
        const auto at=p.now+1;
        const auto ticket=p.Reserve(true,r,at);
        if(stage!=Before){
            Check(p.Last(true,ticket,at)==th::Construct,"creation before veto");
            p.Made(p.h,ticket);
            if(stage==After)p.h.Member(18,r,at,false,ticket.row.id,p.Live);
        }
        // The guest withdraws while its Theater traffic is stale. The host
        // has continued to receive guest messages up to this point.
        p.Packet(false,at+1600,at+1600);
        Check(p.Packet(false,at+1800,at+1801).path[r.phase-1]==th::Path::Stock,"guest stops");
        auto stopped=p.Packet(true,at+1802,at+1803);
        Check(stopped.path[r.phase-1]==th::Path::Stock,"host confirms stop");
        if(stage!=After){
            Check(stopped.pending==(1u<<(r.phase-1))&&!stopped.plan.Find(r),"unsettled ticket is not an append");
            Check(p.g.Member(25,r,at+1804,true,0,p.Live)==th::Wait,"await exact verdict");
            if(stage==Before)Check(p.Last(true,ticket,at+1804)==th::Skip,"veto before creation cancels ticket");
            Check(!p.h.Member(18,r,at+1805,false,stage==Before?0:ticket.row.id,p.Live),"no further repeats");
            stopped=p.Packet(true,at+1806,0);
            Check(!stopped.pending&&p.g.Member(25,r,at+4600,true,0,p.Live)==th::Wait,"lost settlement cannot drop a copy");
            stopped=p.Packet(true,at+4700,at+4701);
        }
        const auto atGuest=at+4800;
        if(stage==Before){
            Check(!stopped.plan.Find(r)&&p.g.Member(25,r,atGuest,true,0,p.Live)==th::Skip,"no birth from budget alone");
        }else{
            const auto* row=stopped.plan.Find(r);
            Check(row&&*row==ticket.row&&!stopped.pending,"completed ticket included with stop");
            const auto guest=p.Reserve(false,r,atGuest);
            Check(p.Last(false,guest,atGuest)==th::Construct,"committed through a lapse");
            p.Made(p.g,guest);
            Check(!p.g.Member(25,r,atGuest,false,row->id,p.Live)&&
                  p.g.Member(25,r,atGuest+1,true,0,p.Live)==th::Skip,"announced once, consumed once");
        }
        p.Match(target+(stage==Before?0u:1u));
    }
    std::puts("PASS r811 Theater stop before creation, during append and after each of ten extras, signed settlement and retry");
}

inline void LateCopies(const ej::Signer& signer){
    // An overlapping second threshold can reach the same stalker while
    // its first-wave copy still owns the next natural spawn number.
    for(bool started:{false,true}){
        Copies pair(signer);
        pair.Agree(1);
        for(unsigned i=0;i<2;++i)for(unsigned k=0;k<3;++k)pair.Append(pair.At(i,k),k!=2);
        pair.Append(pair.At(2,0),true);pair.Link();
        const auto earlier=pair.At(2,1),later=pair.At(3,0);
        const auto t=pair.Reserve(true,earlier,pair.now+1);
        pair.Made(pair.h,t);
        Check(pair.h.Member(18,earlier,pair.now+1,false,t.row.id,pair.Live),"first stalker extra");
        if(started)pair.Agree(2);
        const auto stop=pair.now+1808;
        pair.Packet(true,stop,stop+16);pair.Packet(false,stop+16,stop+32);
        auto second=[&](Id at){
            return started?pair.g.Member(25,later,at,true,0,pair.Live):pair.Open(false,2,at);
        };
        Check(second(stop+48)==(started?Id(th::Wait):th::Pending),"stock cannot consume the first track's ordinal");
        const auto guest=pair.Reserve(false,earlier,stop+64);
        Check(guest.row==t.row&&pair.Last(false,guest,stop+64)==th::Construct,"earlier number survives later request");
        pair.Made(pair.g,guest);
        Check(!pair.g.Member(25,earlier,stop+64,false,t.row.id,pair.Live),"earlier track complete");
        ++pair.proof[1].ordinal;pair.Link();
        Check(second(stop+80)==(started?Id(th::Construct):0)&&!pair.g.TicketFor(1),"release the later original");
        pair.Match(5);
    }
    Copies p(signer);
    p.Agree(1);
    p.Append(p.At(0,0),true);p.Link();
    auto r=p.At(0,1);
    auto host=p.Reserve(true,r,p.now+1);
    p.Made(p.h,host);
    Check(p.h.Member(18,r,p.now+1,false,host.row.id,p.Live)==1,"host extra before second threshold");
    p.Agree(2);
    p.g.Link(p.room,25,false,2,0,false,1,8,p.proof);
    const auto at=p.now+2000;
    Check(p.Packet(false,at,at+1).path[0]==th::Path::Stock,"lease lapse stops both thresholds");
    auto stopped=p.Packet(true,at+1,at+2);
    Check(stopped.plan.Find(r)&&!stopped.pending,"first threshold retained");
    auto ticket=p.Reserve(false,r,at+3);
    Check(p.Last(false,ticket,at+3)==th::Construct,"the first extra survives the later threshold and lost settings");
    p.Made(p.g,ticket);
    Check(!p.g.Member(25,r,at+4,false,host.row.id,p.Live),"guest stops after exact prefix");
    p.Match(1);
    th::Peer peer{};peer.scope=25;peer.room=p.room;peer.factor=2;
    Check(peer.Receive(stopped,at+4),"receive completed prefix while lease is absent");
    ++stopped.serial;
    auto changed=stopped;changed.plan.count=0;
    Check(!peer.Receive(changed,at+5),"cannot withdraw an actual append");
    changed=stopped;changed.pending=1;
    Check(!peer.Receive(changed,at+6),"sealed track cannot reopen");
    changed=stopped;
    Check(changed.plan.Push({p.At(0,2),2,2,th::ScriptId(r.source,2)})&&!peer.Receive(changed,at+7),
          "no additions after final prefix");
    auto packet=th::Encode(signer,stopped);
    packet[7]^=16;th::Update decoded{};
    Check(!th::Decode(signer,packet,decoded),"settlement flag is signed");
    packet[3]='3';
    Check(!th::Marker(packet),"previous protocol never approves an extra");
    std::puts("PASS r811 Theater committed first wave after later threshold, expired lease, tampering and sealed prefix");
}

// The guest follows a host which is already ahead. Every numbered copy which
// died first is used up without a body, using the real roster's own numbers.
struct Follower : Copies {
    std::unique_ptr<ej::EnemyBook> book=std::make_unique<ej::EnemyBook>();
    std::array<th::Proof,3> guest{};
    std::array<unsigned,3> made{};
    unsigned dead{},missing{},bodies{},retries{};
    bool late{},silent{};
    Id lease{5000000},roomAt{},lifeAt{};
    explicit Follower(const ej::Signer& s):Copies(s){
        book->Configure(ej::Role::Join,true,ej::EnemyFollow::On);
        book->Link(6,true);book->EnterStandaloneEncounter();
        Pass();
    }
    static unsigned Extra(th::Request r){
        const unsigned j=(r.phase-1)*3+r.index;
        return j<4?j*2+r.copy-1:7+j-3+r.copy-1;
    }
    bool Has(unsigned mask,th::Request r)const{return r.copy&&(mask&(1u<<Extra(r)));}
    void Pass(){
        now+=16;
        const auto plan=g.Snapshot().committed;
        for(unsigned i=0;i<3;++i){
            proof[i]={made[i],40,th::Witness::Live,true,false};
            const auto next=book->PeekNaturalSpawn(th::Sources[i]).occurrence;
            guest[i]={next,40,th::Witness::Missing,true,false};
            if(now<roomAt)guest[i].free=0;
            if(now>=lifeAt)for(unsigned n=0;n<plan.count;++n){
                const auto& row=plan.rows[n];
                if(row.request.source==th::Sources[i]&&row.ordinal==next&&!Has(missing,row.request))
                    guest[i].peer=Has(dead,row.request)?th::Witness::Terminal:th::Witness::Live;
            }
        }
        h.Link(room,18,true,2,lease,false,3,7,proof);
        g.Link(room,25,false,2,lease,false,1,8,guest);
        g.SendDue(signer,now,[&](const auto& b){h.Receive(signer,b,now);});
        h.SendDue(signer,now,[&](const auto& b){if(!silent)g.Receive(signer,b,now);});
    }
    void Begin(unsigned phase){
        Id a=th::Pending,b=th::Pending;
        for(unsigned i=0;i<20&&(a==th::Pending||b==th::Pending);++i){
            Pass();b=Open(false,phase,now);Pass();a=Open(true,phase,now);
        }
        Check(a==18&&b==25,"both follow one plan");
    }
    void Host(unsigned j){
        for(auto r=At(j,0);;++r.copy){
            Pass();Pass();
            const auto t=Reserve(true,r,now);
            if(r.copy)Check(Last(true,t,now)==th::Construct,"host may build");
            Made(h,t);++made[th::Source(r.source)];
            if(!h.Member(18,r,now,false,t.row.id,Live))break;
        }
    }
    // Follow the emitted loop, including its same-copy retry.
    unsigned Guest(unsigned j,unsigned limit=4000){
        auto r=At(j,0);
        const auto use=[&](const th::State& s,const th::Row& row){
            Check(Has(dead,row.request)||Has(missing,row.request),"no readable living copy is used up");
            return book->SpendNaturalSpawn(s.room.run,s.room.encounter,row.request.source,std::uint16_t(row.ordinal));
        };
        unsigned waits{};
        while(waits<limit){
            Pass();
            const auto i=th::Source(r.source);
            const auto killed=dead;
            if(late&&r.copy){dead=0;Pass();}
            const auto action=g.Member(25,r,now,true,0,Live,use);
            if(action==th::Wait){dead=killed;++waits;continue;}
            if(action==th::Next){++r.copy;continue;}
            if(action==th::Skip)return waits;
            Check(action==th::Construct,"known answer");
            const auto t=g.TicketFor(i);
            if(late&&r.copy){
                dead=killed;Pass();
                Id token{};
                const auto last=g.Validate(t,guest[i],now,room,false,1,token);
                if(Has(dead,r)){
                    Check(last==th::Wait&&!g.Constructor(t,last),"a death after the reservation stops the birth");
                    Check(g.Member(25,r,now,false,0,Live,use)==th::Wait,"the same number is asked for again");
                    ++retries;late=false;
                    waits+=GuestFrom(r,use);late=true;return waits;
                }
                Check(last==th::Construct,"living copy");
            }
            const auto number=book->NaturalSpawn(r.source).key.occurrence;
            ++bodies;
            if(!t||t.row.request!=r)return waits;
            Check(number==t.row.ordinal,"local and signed numbers agree");
            Made(g,t);
            if(!g.Member(25,r,now,false,t.row.id,Live,use))return waits;
            ++r.copy;
        }
        return waits;
    }
    template<class Use> unsigned GuestFrom(th::Request r,Use use){
        for(unsigned waits=0;;++waits){
            Pass();
            const auto action=g.Member(25,r,now,true,0,Live,use);
            if(action==th::Skip)return waits;
            if(action==th::Next){++r.copy;continue;}
            if(action==th::Construct){
                const auto t=g.TicketFor(th::Source(r.source));
                Check(book->NaturalSpawn(r.source).key.occurrence==t.row.ordinal,"next copy keeps its number");
                ++bodies;Made(g,t);
                if(!g.Member(25,r,now,false,t.row.id,Live,use))return waits;
                ++r.copy;
            }
            Check(waits<200,"a dead copy cannot block its original");
        }
    }
};
inline void DeadCopies(const ej::Signer& signer){
    for(unsigned mask=0;mask<1024;++mask)for(bool late:{false,true}){
        auto p=std::make_unique<Follower>(signer);
        p->dead=mask;p->late=late;
        for(unsigned phase=1;phase<=2;++phase){
            p->Begin(phase);
            for(unsigned j=0;j<3;++j)p->Host((phase-1)*3+j);
            for(unsigned j=0;j<3;++j)Check(p->Guest((phase-1)*3+j)<20,"every later original starts promptly");
        }
        const auto a=p->h.Snapshot(),b=p->g.Snapshot();
        const auto killed=static_cast<unsigned>(std::popcount(mask));
        Check(a.local.count==16&&b.local.count==16&&b.spent==killed&&p->bodies==16-killed&&!b.abandoned,"all 16 numbers settled");
        for(unsigned i=0;i<16;++i)Check(a.local.rows[i]==b.local.rows[i],"same numbers after any deaths");
        Check(!late||!mask||p->retries,"death between both checks covered");
    }
    std::puts("PASS r811 Theater 1024 combinations of dead copies before and after reservation, all 16 numbers and later originals");
}
inline void ScopeGap(const ej::Signer& signer){
    for(bool scriptFirst:{false,true}){
        Copies p(signer);
        p.First();p.Link();
        auto at=p.now+128;
        p.Packet(true,at,at);p.Packet(false,at,at);
        Check(p.Open(false,2,at)==th::Pending&&p.Open(false,2,at+600)==25,"guest promises first");
        const auto r=p.At(3,0);
        Check(p.g.Member(25,r,at+600,true,0,p.Live)==th::Wait,"guest waits for the host list");
        // Five seconds without a hello end the host's enemy scope. The run,
        // encounter and attempt continue when its peer returns.
        at+=5008;
        p.h.Link({},0,false,1,0,true);
        at+=16;
        p.h.Link(p.room,20,true,2,at+480,false,3,7,p.proof);
        if(scriptFirst)Check(!p.h.Open(p.hk,20,2,at,p.choice,true,false),"host starts its ordinary wave");
        const auto u=p.Packet(true,at,at+1);
        Check(u.plan.count==9&&u.path[1]==th::Path::Stock&&!u.pending,"final list keeps every earlier life");
        Check(p.g.Snapshot().local.count==9&&p.g.Member(25,r,at+16,true,0,p.Live)==th::Construct&&
              !p.g.TicketFor(1),"guest starts the original as soon as traffic returns");
        if(!scriptFirst)Check(!p.h.Open(p.hk,20,2,at+20,p.choice,true,false),"host starts its ordinary wave");
        const auto again=p.Packet(true,at+200,at+201);
        Check(again.plan.count==9,"repeated final list never shrinks");
    }
    // A new start of the same fight cannot inherit the earlier list.
    Copies p(signer);p.First();
    p.Packet(true,p.now+128,p.now+128);
    p.h.Link(p.room,18,true,2,100000,false,4,7,p.proof);
    Check(!p.Packet(true,p.now+256,0).plan.count,"new attempt starts empty");
    std::puts("PASS r811 Theater host scope change keeps its final list, guest release and new attempt");
}
inline void Backstop(const ej::Signer& signer){
    // One or more living copies stay unreadable on this PC. Only those lose
    // their body. Every other announced copy keeps its turn and number.
    for(unsigned mask=1;mask<64;++mask){
        Follower p(signer);
        p.Begin(1);
        for(unsigned j=0;j<3;++j)p.Host(j);
        p.missing=mask;
        const auto start=p.now;
        unsigned waits{};
        for(unsigned j=0;j<3;++j)waits+=p.Guest(j);
        const auto a=p.h.Snapshot(),b=p.g.Snapshot();
        const auto lost=static_cast<unsigned>(std::popcount(mask));
        Check(b.abandoned==lost&&b.spent==lost&&p.bodies==9-lost&&b.promised[0],"only the unreadable lives are given up");
        Check(a.local.count==9&&b.local.count==9,"nine numbers settled");
        for(unsigned i=0;i<9;++i)Check(a.local.rows[i]==b.local.rows[i],"numbers still agree");
        Check(waits>450&&p.now-start<8200+(lost-1)*2700+400,"one long wait, then short ones");
        Check(!p.Open(false,2,p.now),"the second wave continues");
    }
    // The opening match and the live reading can each arrive late, in any
    // order. Nothing living is skipped before the limit.
    for(unsigned room:{0u,1u,5u,12u,120u,440u})for(unsigned life:{0u,1u,5u,12u,120u,440u}){
        Follower p(signer);
        p.Begin(1);
        for(unsigned j=0;j<3;++j)p.Host(j);
        p.roomAt=p.now+16*(room+2);p.lifeAt=p.now+16*(life+2);
        for(unsigned j=0;j<3;++j)p.Guest(j);
        const auto b=p.g.Snapshot();
        Check(p.bodies==9&&b.local.count==9&&!b.spent&&!b.abandoned,"late opening match or life keeps all nine");
    }
    // A host list which never arrives still releases both waves.
    {
        Follower p(signer);
        p.Begin(1);
        p.silent=true;
        const auto start=p.now;
        for(unsigned j=0;j<3;++j){
            p.Guest(j);
            Check(!p.g.Member(25,p.At(j,0),p.now,false,1,p.Live),"an unlisted original earns no copies");
        }
        const auto s=p.g.Snapshot();
        Check(p.bodies==3&&!s.local.count&&s.abandoned==3&&p.now-start<8100+2*2700,"no list, ordinary wave after one long wait");
        // The last original closed the first wave.
        Check(!p.Open(false,2,p.now),"second wave is ordinary too");
    }
    // The list arrives just after the first enemy was given up. Only the
    // copies of that enemy are lost. Every later one keeps its number.
    for(unsigned phase:{1u,2u})for(unsigned after:{0u,1u,20u}){
        Follower p(signer);
        const unsigned first=(phase-1)*3;
        if(phase==2){
            p.Begin(1);
            for(unsigned j=0;j<3;++j)p.Host(j);
            for(unsigned j=0;j<3;++j)p.Guest(j);
        }
        p.Begin(phase);
        const auto had=p.bodies;
        p.silent=true;
        for(unsigned j=0;j<3;++j)p.Host(first+j);
        p.Guest(first);
        Check(p.bodies==had+1&&p.g.Snapshot().abandoned==1,"one enemy given up");
        p.g.Member(25,p.At(first,0),p.now,false,1,p.Live);
        for(unsigned i=0;i<after;++i)p.Pass();
        p.silent=false;
        for(unsigned j=1;j<3;++j)p.Guest(first+j);
        const auto a=p.h.Snapshot(),b=p.g.Snapshot();
        unsigned expected=had+1;
        for(unsigned i=0;i<a.local.count;++i){
            const auto& row=a.local.rows[i];
            if(row.request.phase!=phase||!row.request.index)continue;
            ++expected;
            const auto* mine=b.local.Find(row.request);
            Check(mine&&*mine==row,"later enemy keeps the host's number");
        }
        Check(p.bodies==expected&&b.abandoned==1&&!b.spent,"a late list still brings every later enemy");
    }
    // A paused script returns to the same question.
    Follower q(signer);
    q.Begin(1);
    for(unsigned j=0;j<3;++j)q.Host(j);
    q.missing=1;
    Check(q.Guest(0,100)==100,"waiting before the pause");
    q.now+=60000;q.Pass();
    Check(q.g.Member(25,q.At(0,1),q.now,true,0,q.Live)==th::Wait&&!q.g.Snapshot().abandoned,"a pause is not a missing answer");
    std::puts("PASS r811 Theater 63 sets of unreadable copies lose only their own body, late opening match and life, silent host and pause");
}

inline void BusyConstructor(const ej::Signer& signer){
    for(bool owner:{false,true}){
        Copies p(signer);
        p.First();p.Agree(2);
        for(unsigned i=3;i<6;++i){
            p.Append(p.At(i,0),true);
            if(i==3)p.Append(p.At(i,1),true);
            if(i<5)p.Append(p.At(i,i==3?2:1),false);
        }
        const auto r=p.At(5,1);
        p.Link();p.now+=128;
        for(bool host:{true,false}){
            auto& c=host?p.h:p.g;
            auto t=p.Reserve(host,r,p.now);
            if(owner==host){
                p.proof[2].busy=true;
                Check(p.Last(host,t,p.now)==th::Wait,"signed choice publication is also pending");
                p.proof[2].busy=false;
                if(!host){
                    p.proof[2].peer=th::Witness::Missing;
                    Check(p.Last(host,t,p.now)==th::Wait,"temporary missing witness is not terminal");
                    p.proof[2].peer=th::Witness::Terminal;
                    Check(p.Last(host,t,p.now)==th::Wait,"a closed life returns to use up its number");
                    p.proof[2].peer=th::Witness::Live;
                }
                std::atomic<bool> inside{},release{};
                std::thread worker([&]{c.PublishWith([&]{
                    inside=true;while(!release.load())std::this_thread::yield();
                });});
                while(!inside.load())std::this_thread::yield();
                const auto choice=p.Last(host,t,p.now);
                Check(choice==th::Wait&&!c.Constructor(t,choice),"busy final check defers native call");
                const Id scope=host?18:25;
                Check(c.Member(scope,r,p.now,false,0,p.Live)==th::Pending,"append poll yields during publication");
                release=true;worker.join();
                Check(c.Member(scope,r,p.now+16,false,0,p.Live)==th::Wait,"retry at same index and copy");
                const auto s=c.Snapshot();
                Check(!s.refused&&!s.timeouts&&!s.armed[2]&&s.extras==9&&s.recorded==15,"busy consumed nothing");
                p.now+=32;
                Check(p.Reserve(host,r,p.now)==t,"same ticket after republish");
            }
            Check(c.Constructor(t,p.Last(host,t,p.now)),"stable validation permits the last extra");
            p.Made(c,t);
            Check(!c.Member(host?18:25,r,p.now,false,t.row.id,p.Live),"last extra finishes");
            if(host)p.Packet(true,p.now,p.now);
        }
        p.Match(10);
    }
    std::puts("PASS r811 Theater busy final republish on either seat retries the last copy once, 20 lives each");
}

inline void Publication(const ej::Signer& signer){
    const bs::Key key{11,12,6,3,br::Theater};
    const th::Room room{11,12,6,1};
    const bs::Choice choice{br::Theater,2,2,true};
    const bs::Request request{key,br::Boss,key.sub,4,1200,true};
    bs::Entry entry;
    th::Channel h;
    h.Link(room,18,true,2,5000,false,3);
    auto open=[&](bool paired){return h.ScriptOpen(paired,entry,key.attempt,18,1,1200,true,[](const auto&){return true;});};
    auto paused=[&](auto publish,auto check){
        std::atomic<bool> inside{},release{};
        std::thread worker([&]{
            publish([&]{
                inside=true;
                while(!release.load())std::this_thread::yield();
            });
        });
        while(!inside.load())std::this_thread::yield();
        for(unsigned i=0;i<256;++i){
            Check(!open(false),"solo bypasses a busy worker immediately");
            Check(open(true)==th::Pending,"a busy publication yields without a decision");
            check();
        }
        release=true;worker.join();
    };
    paused([&](auto stop){entry.PublishWith(key,choice.Encode(),1000,stop);},[&]{
        Check(entry.Resolve(request).pending,"health cannot fall back during signed publication");
    });
    h.Receive(signer,th::Encode(signer,{room,false,1,2,{},th::Path::Committed}),1150);
    paused([&](auto stop){h.PublishWith(stop);},[&]{
        Check(entry.Resolve(request).rules.health==2,"readiness cannot downgrade signed health");
    });
    Check(open(true)==18&&entry.Resolve(request).rules.health==2,"both callbacks recover after publication");
    Check(h.Open(key,18,2,1600,choice,true,false)==th::Pending,"first approval cannot start second threshold");
    h.Receive(signer,th::Encode(signer,{room,false,2,2,{},{th::Path::Committed,th::Path::Committed}}),1610);
    Check(h.Open(key,18,2,1610,choice,true,false)==18,"second threshold needs its own commitment");
    std::puts("PASS r811 paused signed choice and readiness publishers, 512 paired yields, solo bypass and 2x recovery");
}

inline void Survivors(){
    using namespace native_join;
    using Step=es::RatStep;
    for(bool pc1Host:{false,true})for(bool client:{false,true})for(bool expired:{false,true})for(unsigned f=1;f<=8;++f){
        Flow flow;
        if(client){
            flow.Join(true,true,1);flow.Available(flow.Attempt(),true,true);flow.CharacterConfirmed(2);
            flow.Connected(flow.Attempt(),3);flow.Rules(flow.Attempt(),true,true,4);flow.StartRun();
        }else Check(flow.AcceptHost(true,true,1),"host joined");
        flow.Observe(Scene::Hub,true,true);
        flow.Observe(Scene::Encounter,true,true);
        Check(flow.Paired()&&flow.ActorAllowed(),"live attempt");
        const bs::Key key{pc1Host?11u:12u,pc1Host?12u:11u,6,flow.Attempt(),bs::Rat};
        bs::Entry entry;entry.Publish(key,bs::Choice{bs::Rat,f,2,true}.Encode(),1);
        const auto d=entry.Resolve({key,br::Boss,key.sub,4,100,true});
        es::Fight fight;
        const es::Bodies opening{{1,101},{2,201},{}};
        Check(fight.RatFactor(d,0,opening,Step::Main)==f,"main signed factor");
        fight.Verify(es::RatMain,opening.main,1040*f,1040*f,float(1040*f),float(1040*f));
        Check(fight.RatFactor(d,0,opening,Step::Carried)==f,"carried signed factor");
        const auto unverified=fight;
        fight.Verify(es::RatCarried,opening.carried,700*f,700*f,float(700*f),float(700*f));
        Check(fight.RatFactor(d,0,opening,Step::Split)==f,"same bodies after lease expiry");
        if(expired)flow.Tick(8000,true);else flow.RemoteLeave();
        entry.Publish({},0,8001);
        const auto last=flow.SurvivingAttempt();
        Check(last==key.attempt&&!flow.Paired(),"completed departure retains only its own ticket");
        auto partial=unverified;
        Check(partial.RatFactor({},last,opening,Step::Split)==1,"missing carried proof cannot transfer");
        const auto factor=fight.RatFactor({},last,opening,Step::Split);
        Check(factor==f&&400*f+700*f==1100*factor&&400*f-1+700*f<1100*factor,"strict split at 799 + 1400 for 2x");
        for(bool passenger:{false,true}){
            auto changed=opening;auto replaced=fight;
            ++(passenger?changed.carried:changed.main).generation;
            Check(replaced.RatFactor({},last,changed,Step::Split)==1&&!replaced.owner&&
                  replaced.RatFactor({},last,opening,Step::Split)==1,"replacement retires factor permanently");
        }
        Check(fight.RatFactor({},last,opening,Step::Damage)==f,"active damage after loss");
        es::Bodies separated{opening.main,{},{3,303}};
        Check(fight.RatFactor({},last,separated,Step::Detached)==f,"same main owns the detached setter");
        Check(fight.Secondary(1,500,250)==(f>1)&&!fight.Secondary(1,float(500*f),float(250*f)),"detached health once");
        Check(30*fight.RatFactor({},last,separated,Step::Damage)==30*f,"later damage uses the opening factor");
        auto alone=separated;alone.detached={};
        Check(fight.RatFactor({},last,alone,Step::MainDamage)==f&&
              fight.RatFactor({},last,alone,Step::Damage)==1,"only the main reset survives a retired secondary");
        auto changed=separated;++changed.detached.generation;
        auto replaced=fight;
        Check(replaced.RatFactor({},last,changed,Step::Damage)==1&&!replaced.factor,"new detached generation");
        flow.Join(true,true,8100);
        Check(!flow.SurvivingAttempt()&&fight.RatFactor({},flow.SurvivingAttempt(),separated,Step::Damage)==1,"new attempt ends local permission");
        fight={};Check(fight.RatFactor({},last,opening,Step::Split)==1,"reset cannot resurrect an old factor");
    }
    std::puts("PASS r811 Rat King 64 openings with either host, leave and heartbeat expiry, split, detached HP, damage, replacement and reset");
}

inline void Run(){
    ej::Signer signer(ej::Digest{});
    Health(signer);Arrivals(signer);Deadlines(signer);Thresholds(signer);Publication(signer);Survivors();
    InFlight(signer);StopAtEveryCopy(signer);LateCopies(signer);BusyConstructor(signer);
    DeadCopies(signer);ScopeGap(signer);Backstop(signer);
}
}
