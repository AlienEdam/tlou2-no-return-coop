// SPDX-License-Identifier: GPL-3.0-only
#pragma once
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
    Check(h.SupportsBossStart()&&h.PeerBoard()==board,"addressed capability preserves board count");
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
                const unsigned hp=760*f;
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
    Check(h.Open(hk,room,18,true,1,88317218,c,false,false)==th::Pending,"yield before the network worker");
    h.Link(room,18,true,2,88319050,false,3);
    g.Link(room,25,false,2,351160925,false,1);
    Check(g.Open(gk,room,25,false,1,351159125,c,true,false)==th::Pending,"no unilateral extras");
    h.SendDue(signer,88317250,[&](auto packet){Check(g.Receive(signer,packet,351159140),"guest sees host choice");});
    g.SendDue(signer,351159141,[&](auto packet){Check(h.Receive(signer,packet,88317266),"host sees guest confirmation");});
    Check(h.Open(hk,room,18,true,1,88317267,c,true,false)==18&&
          g.Open(gk,room,25,false,1,351159142,c,true,false)==25,"temporary travel cannot close the book");
    std::ostringstream status;h.Json(status);
    Check(status.str().find("\"firstPeerDecision\":\"accepted\"")!=std::string::npos&&
          status.str().find("\"roomMatch\":1")!=std::string::npos&&
          status.str().find("\"lastDecision\":\"peer agreed\"")!=std::string::npos,"first request and decision");
    journal.Note(journal.Active(),eo::Event::Score,{88317300,6});
    Check(journal.Births(6,br::Theater,3)==Window::Closed,"real score closes optional arrivals");
    h.Link(room,18,true,2,88319050,true,3);h.Link(room,18,true,2,88319051,false,3);
    Check(!h.Open(hk,room,18,true,2,88317301,c,true,false),"terminal stays closed");
    h.Link(room,19,true,2,88319051,false,3);
    Check(!h.Open(hk,room,19,true,2,88317302,c,true,false),"reconnect cannot reopen a score");
    auto retry=hk;++retry.start;auto next=room;++next.run;
    h.Link(next,19,true,2,5100,false,3);
    std::ostringstream clean;h.Json(clean);
    Check(clean.str().find("\"firstRequest\":null")!=std::string::npos,"clear old diagnostics on retry");
    auto message=th::Update{room,false,1,2};
    h.Receive(signer,th::Encode(signer,message),3000);
    Check(h.Open(retry,next,19,true,1,3000,c,true,false)==th::Pending&&
          h.Open(retry,next,19,true,1,3599,c,true,false)==th::Pending&&
          !h.Open(retry,next,19,true,1,3600,c,true,false),"stale peer cannot authorize a retry");
    message.room=next;h.Receive(signer,th::Encode(signer,message),3601);
    Check(!h.Open(retry,next,19,true,2,3602,c,true,false),"late peer cannot change stock ordinals");
    std::puts("PASS r811 Theater first request, pending entry, signed peer decision, deadline, score and new start");
}
inline void Run(){
    ej::Signer signer(ej::Digest{});
    Health(signer);Arrivals(signer);
}
}
