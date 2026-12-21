// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "stun_watch.hpp"
#include "../src/melee_trace_calls.hpp"
#include "../src/bystander_native.hpp"

namespace wound_decision_tests {
namespace d=standalone::wound_decisions;
namespace o=standalone::combat_observation;
namespace cr=standalone::clicker_reaction;
namespace stun=cr::native_stun;
namespace mt=standalone::melee_trace;
namespace knee=standalone::bystander::native::knee;
namespace watch=standalone::stun_observation;
using o::Id;
using observation_tests::Window;
using stun_watch_tests::Body;
using stun_watch_tests::Proof;
using limb_loss_tests::Put;
inline unsigned __fastcall Select(Id,Id,unsigned count,Id){return count?3:0xffff;}
inline unsigned char __fastcall Hit(Id ctl,Id event,Id rows,Id selected){
    Check(mt::SelectHook(ctl,0,0,event)==0xffff&&mt::SelectHook(ctl,0,0,event)==0xffff,"two empty chooser passes");
    Check(mt::SelectHook(ctl,rows,4,event)==3,"chooser forwarded stock index");
    Put(ctl+0x758,selected);
    return 0; // A committed descriptor can accompany a false enclosing answer.
}
inline void Choices(std::ostream& file,bool on){
    Body b;
    std::array<Id,4> clips{111,222,333,10342316502955558380ull};
    std::array<Id,64> rows{};
    for(unsigned i=0;i<4;++i)rows[16*i+1]=Id(&clips[i]);
    cr::Sample s{};s.body=b.f.a;s.fiber=Id(GetCurrentFiber());
    auto* previous=cr::observing.Set(&s);
    const auto select=std::exchange(mt::original<mt::Reaction>,reinterpret_cast<void*>(&Select));
    const auto hit=std::exchange(mt::original<mt::TakeHit>,reinterpret_cast<void*>(&Hit));
    auto ledger=std::make_unique<cr::Ledger>();
    auto key=b.Hit(true,false,9).key;
    const auto before=d::reserved.load();
    Window window;
    const auto answer=mt::HitHook(b.ctl,0,Id(rows.data()),Id(&clips[3]));
    Check(!answer&&s.committed&&s.candidates==4&&s.index==3&&s.symbol==clips[3],"original selection and commit");
    standalone::hits::ProjectileContact contact{44,55,{1,2,3,1},{0,1,0,0},1,1,0,27};
    ledger->Wound(key,true,b.f.who.entry,b.f.who.generation,b.f.a,s,0,s.onset,true,true,false,d::Projectile(contact,27));
    ledger->Wound(key,true,b.f.who.entry,b.f.who.generation,b.f.a,s,0,s.onset,true,true);
    Proof(file,{answer,s.committed,s.candidates,s.index,s.symbol,Id(s.descriptor==Id(&clips[3]))});
    window.End(file);
    cr::observing.Set(previous);mt::original<mt::Reaction> =select;mt::original<mt::TakeHit> =hit;
    Check(d::reserved==before+unsigned(on),"duplicate contact cannot evict a hit");
    if(!on)return;
    const auto& h=d::Get(before+1)->hit;
    const auto& c=h.choices;
    Check(c.calls==3&&!c.rows[0].count&&!c.rows[1].count&&c.rows[2].count==4&&c.rows[2].index==3&&
        c.rows[2].clip==clips[3]&&c.answered&&!c.returned&&h.committed&&h.input.joint==55,"all observed chooser passes retained");
}
inline void Request(std::ostream& file,bool on,bool accept,bool host){
    Body b(9123+host+2*accept);
    auto r=b.Hit(host,false,6);
    // The guest can receive only a health debit with no local choice.
    const auto now=GetTickCount64();
    auto ledger=std::make_unique<cr::Ledger>();
    ledger->Wound(r.key,host,r.slot,r.local.generation,r.body,{},0,now,true,true);
    const auto ticket=d::reserved.load();
    d::Probe p{ticket,now};
    b.Set(0,0,0);
    stun_watch_tests::expectedController=b.ctl;
    const auto previous=std::exchange(stun::originalRequest,&stun_watch_tests::Request);
    const auto before=stun_watch_tests::calls;
    Window window;
    Check(stun::Active(b.ctl,&p,true)==false,"initially clear");
    bool accepted{};
    const unsigned flags=accept?512u:1024u;
    SetLastError(156);
    const auto returned=stun::Issue(r.body,b.ctl,{flags,500},32,1,accepted,&p,
        [&](bool& ok,Id ctl,float seconds,unsigned f){
            if(on)Check(d::Get(ticket)->control==ctl,"armed before the stock request");
            ok=stun::ObserveRequest(ctl,seconds,f);return true;
        });
    const auto error=GetLastError();
    Check(accepted==accept&&returned&&error==761&&stun_watch_tests::calls==before+1,"unchanged call and last error");
    stun::originalRequest=previous;
    b.Set(accept?1:2,accept?512:16,accept?1234:0);
    const auto active=stun::Active(b.ctl,&p);
    p.Query(b.ctl,accept?2:1,0,active?int(*active):-1,false);
    p.Publish();
    d::Action(d::MeleeStart,b.f.a,Id(b.other.data()),123,9,1,now+1);
    d::Action(d::MeleeEnd,b.f.a,Id(b.other.data()),456,2,1,now+2);
    if(accept){
        d::Observe(ticket,now+4,b.ctl,1,512,444,1234,true);
        d::Observe(ticket,now+8,b.ctl,1,512,777,1234,true);
        d::Observe(ticket,now+10,b.ctl,1,512,888,1234,true);
    }
    d::Action(d::NewHit,0,b.ctl,123,9,0,now+12);
    b.Set(3,512,1234);
    d::Probe later{ticket,now+16};
    const auto next=stun::Active(b.ctl,&later);
    later.Query(b.ctl,1,1,0,true);later.Publish();
    Proof(file,{returned,accepted,error,active.value_or(false),next.value_or(true),flags,stun_watch_tests::calls-before});
    window.End(file);
    if(!on)return;
    const auto& record=*d::Get(ticket);
    const auto& e=record.events;
    Check(record.stockCalls==1&&e[d::Stock0].Ready()&&e[d::Stock0].result.values[4]==Id(accept),"prearmed return retained");
    Check(e[d::AfterRequest].Ready()&&!e[d::AfterRequest].result.values[2],"first false knee preserved");
    Check(e[d::MeleeStart].Ready()&&e[d::MeleeEnd].Ready()&&!e[d::MeleeStart].result.values[3],"same body distinct controllers");
    Check(e[d::NewHit].Ready()&&e[d::NewHit].result.values[3],"same controller without an extra body lookup");
    if(accept)Check(!e[d::FirstActive].result.values[3]&&e[d::Descriptor].Ready()&&
        e[d::Descriptor].result.values[1]==o::Tag(444)&&e[d::Descriptor].result.values[2]==o::Tag(777)&&
        e[d::Descriptor].result.values[3]==now+4,"later descriptor replacement cannot imply acceptance-time knowledge");
    Check(e[d::FirstClear].Ready()==accept&&e[d::Transition].Ready()==accept,"a refusal is never a clear");
    if(accept)Check(e[d::FirstClear].result.values[1]==1&&e[d::FirstClear].result.values[2]==3&&
        e[d::FirstClear].result.tick==now+16,"first action change in 16 ms");
}
inline void Owner(std::ostream& file,bool on,bool brick){
    using namespace standalone;
    thrown_stun::GuestReactions frames;
    auto ledger=std::make_unique<cr::Ledger>(&frames.knees);
    const cr::Key k{{111,222,1,1},{77,0,987,111},4,false};
    cr::Sample s{8,7,6,5,990,1,0,true};
    Window window;
    ledger->Wound(k,false,32,9,8,s,0,995,!brick,!brick,brick);
    const auto ticket=d::reserved.load();
    knee_reaction::GuestKnee guest{10};
    for(unsigned i=0;i<2;++i){
        ledger->Evaluate(k.scope,1000+16*i,10+i,[&](const cr::Row&,bool& ended,unsigned& general,
                cr::NativeWindow& timer,bool& sign,d::Probe& p)->std::optional<float>{
            guest.active=sign=!brick&&!i;
            if(!sign){
                ended=brick;
                p.Add(d::Miss,brick?"descriptor replaced":"actor binding",{brick?7:3});
                return {};
            }
            general=2;timer={512,4400};return .1f;
        },nullptr,guest);
        const bool held=frames.Holds({10,8,987,9,32},10+i);
        Proof(file,{held});
        Check(held==(!brick&&!i),"grant clears at first failed owner check");
    }
    Check(!frames.Holds({10,98,987,10,32},11)&&!frames.Holds({10,99,987,9,32},11),"generation reuse and relocation");
    auto next=k;++next.serial;
    ledger->Wound(next,false,32,9,8,s,0,1032,true,true);
    window.End(file);
    if(!on)return;
    const auto& e=d::Get(ticket)->events;
    Check(e[d::Miss].Ready()&&e[d::Miss].result.values[0]==(brick?7u:3u)&&e[d::Replacement].Ready(),"first failure plus replacement");
    if(!brick)Check(e[d::Relocation].Ready()&&e[d::Relocation].result.values[3]==o::Tag(99)&&
        !e[d::Relocation].result.values[5],"first moved same-generation job after withdrawal");
}
inline void Guard(std::ostream& file,bool on){
    Body b;auto r=b.Hit(true,false,17);
    auto ledger=std::make_unique<cr::Ledger>();
    ledger->Wound(r.key,true,r.slot,r.local.generation,r.body,{},0,990,true,true);
    d::Probe p{d::reserved.load(),1000};
    const standalone::bystander::clips::Script game{};
    const nr_enemy::Link link{};
    const knee::Adapter adapter{game,link,r,{},r.body,0,0,p};
    bool busy{};
    Window window;
    const bool bound=adapter.Bound();
    const bool wait=knee::Pending(0,1000,UINT32_MAX,r.key.target,true,busy,p);
    const bool free=adapter.Free();
    Check(!bound&&wait&&!free,"binding and guard remain closed");
    p.Publish();Proof(file,{bound,wait,free,busy});window.End(file);
    if(!on)return;
    const auto& e=d::Get(p.ticket)->events;
    Check(e[d::Binding].Ready()&&e[d::Guard].Ready()&&e[d::Pending].Ready()&&
        std::string_view(e[d::Binding].result.reason)=="scope version"&&
        std::string_view(e[d::Pending].result.reason)=="invalid victim slot","first specific failed checks");
}
inline void Retain(bool on){
    if(!on){Check(!d::reserved&&!d::Get(1),"traces off");return;}
    const auto initial=d::reserved.load();
    auto ledger=std::make_unique<cr::Ledger>();
    cr::Key key{{1,2,3,4},{99,0,45,66},0,false};
    for(unsigned i=0;i<3600;++i){
        key.serial=i+1;
        const auto tick=Id(100000)+i*1000ull/6;
        ledger->Wound(key,false,123,77,456,{456,789,12,34,tick,1,0,true},0,tick,true,true);
        d::Note(initial+i+1,d::OwnerKnee,"positive",tick,{1});
        for(unsigned j=0;j<12;++j)o::Note(o::Stock,"target selector","index",{j});
    }
    Check(o::rings[o::Stock].total>=43200&&d::reserved==initial+3600&&!d::invalid,"ten-minute selector load");
    for(unsigned i=0;i<3600;++i){
        const auto* r=d::Get(initial+i+1);
        Check(r&&r->hit.serial==i+1&&r->hit.generation==77&&r->events[d::OwnerKnee].Ready(),"hit survived ledger and selector wrap");
    }
    Check(d::Get(1)->hit.choices.calls==3,"chooser history survived");
}
inline void Run(const char* path){
    const bool on=d::Enabled();
    std::ofstream file(path,std::ios::binary);
    Choices(file,on);
    for(bool host:{false,true})for(bool accept:{false,true})Request(file,on,accept,host);
    Owner(file,on,false);Owner(file,on,true);Guard(file,on);
    Retain(on);
    const auto json=d::Json();
    std::ofstream out(std::string(path)+".json");out<<json;
    Check(file.good()&&out.good(),"write evidence");
    std::printf("PASS r738 first chooser, request, predicate, clear, binding, replacement and relocation decisions. Hits %u storage %zu JSON %zu\n",
        d::reserved.load(),sizeof(d::records),json.size());
}
} // namespace wound_decision_tests
