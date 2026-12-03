#pragma once
#include "src/player_hit_feedback.hpp"
#include "tests_r51_victim_combo.hpp"

namespace r54_feedback_tests {
namespace pf=standalone::player_feedback;
namespace ml=standalone::r97_melee;
using pf::Owner;
constexpr auto Physical=Owner::Physical,Partner=Owner::Partner,Unknown=Owner::Unknown;
constexpr std::uint64_t MeleeShake=0x64e00095405bffafULL,BulletShake=0xfbb96978a8a44484ULL,DamageOverlay=0xe58fbba04a52e08cULL;
struct Event {
    alignas(16) std::array<std::byte,0x60> bytes{};
    auto Address(){return reinterpret_cast<std::uintptr_t>(bytes.data())+0x40;}
    float Value(){float f{};Check(native_join::native::Read(Address(),f),"read stock response amount");return f;}
    void Set(float f){Check(native_join::native::Write(Address(),f),"write fixture amount");}
    template<class Fn> auto Present(pf::Amount& amount,Owner owner,const pf::Amount* enclosing,Fn fn){
        return pf::PresentHit(amount,owner,enclosing,
            [&](float& out){return native_join::native::Read(Address(),out);},
            [&](float value){return native_join::native::Write(Address(),value);},fn);
    }
};
inline bool FaultRestores(Event& e){
    pf::Amount a{};
    __try{
        e.Present(a,Partner,nullptr,[&]()->std::uintptr_t{RaiseException(0xe0541101,0,0,nullptr);return 0;});
    }__except(GetExceptionCode()==0xe0541101?EXCEPTION_EXECUTE_HANDLER:EXCEPTION_CONTINUE_SEARCH){return e.Value()==10.f;}
    return false;
}
inline void Units(){
    Check(pf::ForBody(100,100,200)==Physical&&pf::ForBody(200,100,200)==Partner&&
        pf::ForBody(300,100,200)==Unknown&&pf::ForBody(100,100,100)==Unknown&&pf::ForBody(100,0,100)==Unknown,"only two distinct current player bodies qualify");
    unsigned fallbacks{};
    const auto context=[&]{++fallbacks;return Physical;};
    Check(pf::ForAction(true,true)==Physical&&pf::ForAction(false,true)==Partner&&pf::ForAction(false,false)==Unknown,"physical participant keeps the local view");
    Check(pf::EffectOwner(Physical,Partner,Partner,context)==Physical&&pf::EffectOwner(Partner,Physical,Physical,context)==Partner&&
          pf::EffectOwner(Unknown,Physical,Partner,context)==Physical&&pf::EffectOwner(Unknown,Unknown,Partner,context)==Partner&&
          pf::EffectOwner(Unknown,Unknown,Unknown,context)==Physical&&fallbacks==1,"explicit hit target, scoped response and executing action precede ambient context");
    Event e;e.Set(10);pf::Amount outer{},inner{},innerCopy{};unsigned entries{};
    const auto returned=e.Present(outer,Partner,nullptr,[&]()->std::uintptr_t{
        Check(e.Value()==1&&outer.original==10,"local partner reaction capped for the stock call");++entries;
        e.Present(inner,Physical,&outer,[&]()->std::uintptr_t{
            Check(e.Value()==10,"physical nested hit sharing the exact same event receives all ten points");++entries;
            e.Present(innerCopy,Partner,&inner,[&]()->std::uintptr_t{Check(e.Value()==1,"nested copy sees one");++entries;return 0;});
            Check(e.Value()==10,"inner physical event restored");return 0;
        });
        Check(e.Value()==1,"outer partner parameter restored after nested physical pass");SetLastError(1409);return 853;
    });
    Check(GetLastError()==1409&&returned==853&&e.Value()==10&&entries==3&&FaultRestores(e),"original result, native error, amount and exceptional cleanup");
    for(float value:{0.f,.5f,1.f,-1.f,10.f}){
        e.Set(value);pf::Amount a{};const auto expected=std::min(value,1.f);
        e.Present(a,Partner,nullptr,[&]()->std::uintptr_t{Check(e.Value()==expected,"small source values unchanged");return 0;});
        Check(a.known&&e.Value()==value,"normal return restores caller");
    }
    pf::Amount noRead=pf::EnterAmount(Partner,nullptr,[](float&){return false;},[](float){return false;});
    pf::Amount noWrite=pf::EnterAmount(Partner,nullptr,[](float& v){v=10;return true;},[](float){return false;});
    Check(!noRead.known&&!noWrite.wrote&&noWrite.presented==10,"failed reads or writes cannot report a fabricated cap");
    pf::PriorHealth history;pf::HealthKey key{7,{{0x1100,4,0},93},0x11000,0x22000};
    Check(history.Before(key,90)==0&&history.Before(key,80)==90&&history.Before(key,0)==0&&history.Before(key,-1)==0&&history.Before(key,14000)==0,
          "restore only previously witnessed positive health on this partner; never revive a dead body");
    ++key.partner.handle.generation;Check(!history.Before(key,20)&&history.Before(key,5)==20,"a reoccupied actor starts its own baseline");
    ++key.component;Check(!history.Before(key,4),"a new health component starts its own baseline");
    ++key.scope;Check(!history.Before(key,2),"next room starts a new baseline");
    --key.scope;Check(!history.Before(key,200),"stale room cannot replace the new room's baseline");
    pf::Journal historyRows;pf::Record record{};record.kind=pf::Kind::Hit;record.owner=Physical;record.hit=75;historyRows.Add(record);
    for(unsigned i=0;i<75;++i){record.kind=pf::Kind::Shake;record.cue=MeleeShake;record.owner=Partner;record.skipped=true;historyRows.Add(record);}
    const auto dump=historyRows.Json();Check(dump.find("\"hitsTotal\":1")!=std::string::npos&&dump.find("\"effectsTotal\":75")!=std::string::npos&&
        dump.find("\"kind\":\"hit\",\"subject\":\"physical\"")!=std::string::npos,"effect bursts preserve hit evidence");
    std::cout<<"PASS r54 local and partner hit feedback, scoped restoration, nested physical work, same-cue ownership and actor reuse\n";
}
inline void Endpoint(bool guest,unsigned port,std::string_view profile){
    const bool hostMirror=profile=="host-mirror";Check(hostMirror||profile=="guest-mirror","known hit feedback profile");
    const bool mirror=hostMirror?!guest:guest;
    WSADATA ws{};Check(!WSAStartup(MAKEWORD(2,2),&ws),"player feedback fixture WinSock");
    ej::Udp udp(ej::MakeAddress(L"127.0.0.1",port+(guest?2:1)));
    const auto peer=ej::MakeAddress(L"127.0.0.1",port+(guest?1:2));
    const auto sign=[](auto bytes){return ej::Hmac(r41_wound_tests::PairKey(),bytes);};
    const auto verify=[&](auto bytes,auto mac){const auto computed=sign(bytes);return std::equal(mac.begin(),mac.end(),computed.begin());};
    ml::Messages attacks(true);auto root=r51_combo_tests::Opening();const auto scope=guest?7:14;
    r51_combo_tests::Receiver stock;standalone::victim_roots::HostRoot replay;
    unsigned starts{},calls{},skipped{};bool tested{},localShake{},lost{};int observed=-1;Event event;event.Set(10);
    const auto start=GetTickCount64();std::uint64_t complete{};
    while(GetTickCount64()-start<5000){
        const auto now=GetTickCount64();const auto link=r42_root_tests::Link(!guest,now);
        std::array<std::uint8_t,256> packet{};sockaddr_in from{};
        for(int n=udp.Receive(from,packet);n>=0;n=udp.Receive(from,packet))
            Check(peer.Same(from)&&attacks.Receive(std::span(packet).first(n),link,scope,now,verify),"signed existing guest attack stream");
        if(guest&&!starts&&now-start>=100){
            root.episode=attacks.Publish(scope,now,root);Check(root.episode!=0,"guest originates its recorded attack");++starts;
        }
        ml::Move m{};
        while(attacks.Take(scope,now,m)){
            Check(!guest&&standalone::victim_roots::SameEnemy(m,r51_combo_tests::View(true),true),"one bound guest-authored root on host");
            replay.Apply(scope,m,r51_combo_tests::Actors(),[&]{return stock.Submit(m,replay.action);},[&]{return stock.live;},
                [](auto){return standalone::victim_roots::EndResult::Refused;});++starts;
        }
        if(starts&&!tested){
            tested=true;
            const auto effect=[&](pf::Kind kind,pf::Id cue,Owner target,Owner hit,Owner action){
                const auto who=pf::EffectOwner(target,hit,action,[]{return Unknown;});
                pf::Record r{};r.link=link;r.kind=kind;r.owner=who;r.cue=cue;r.skipped=who==Partner;pf::journal.Add(r);
                skipped+=unsigned(r.skipped);return !r.skipped;
            };
            localShake=effect(pf::Kind::Shake,BulletShake,Unknown,Unknown,Physical)&&effect(pf::Kind::Shake,MeleeShake,Unknown,Unknown,Physical);
            if(mirror||!hostMirror){
                const auto subject=mirror?Partner:Physical;
                // The action can enqueue both effects before the player-hurt callback.
                effect(pf::Kind::Shake,MeleeShake,Unknown,Unknown,subject);
                effect(pf::Kind::Post,DamageOverlay,Unknown,Unknown,subject);
                pf::Amount a{};event.Present(a,subject,nullptr,[&]()->std::uintptr_t{
                    ++calls;observed=static_cast<int>(event.Value());
                    effect(pf::Kind::Indicator,0,subject,subject,Unknown);return 17;
                });
            }
        }
        const auto transmit=[&](auto bytes){
            if(!guest&&!lost&&bytes.size()==72){lost=true;return true;}
            Check(udp.Send(peer,bytes)&&udp.Send(peer,bytes),"duplicate existing attack datagrams");return true;
        };
        attacks.Send(link,scope,now,sign,transmit);
        if(tested&&(!guest||attacks.wireAcknowledged==1)){
            if(!complete)complete=now;
            if(now-complete>=350){
                Check(starts==1&&(guest||stock.calls==1)&&lost==!guest,"duplicate root and lost receipt do not enter stock twice");
                std::cout<<"{\"guestAttackStarts\":"<<starts<<",\"mirror\":"<<(mirror?"true":"false")<<",\"stockHurtCalls\":"<<calls
                    <<",\"stockAmount\":"<<(observed<0?std::string("null"):std::to_string(observed))<<",\"eventAfter\":"<<event.Value()
                    <<",\"localShakePlayed\":"<<(localShake?"true":"false")<<",\"personalEffectsSkipped\":"<<skipped<<"}\n";return;
            }
        }
        Sleep(3);
    }
    throw std::runtime_error("player feedback endpoints failed to converge");
}
}
