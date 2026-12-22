// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "stun_watch.hpp"
#include "human_melee_hooks.hpp"
#include "../src/clicker_reaction_wire.hpp"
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
    standalone::human_melee_trace::Record role{};
    role.host=host;role.life={11,12,13,14,111,3,r.key.target.hostId,r.key.target.guestId};
    role.result=9;role.resultGeneration=17;
    const auto melee=Id(b.other.data());
    role.roles[1]={b.f.a,b.f.who.id,r.slot,r.local.generation,melee};
    d::BeginMelee(role,melee,123,1,now+1);
    d::EndMelee(d::MeleeLink(melee),melee,456,2,1,now+2);
    if(accept){
        d::Observe(ticket,now+4,b.ctl,1,512,444,1234,true);
        d::Observe(ticket,now+8,b.ctl,1,512,777,1234,true);
        d::Observe(ticket,now+10,b.ctl,1,512,888,1234,true);
    }
    d::HitReturn(d::Get(ticket),0,b.ctl,123,9,true,false,0,now+12);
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

// Use the production callbacks with in-memory actors. Only the existing
// after-service sampler may inspect a descriptor after the timer returns.
inline void ReceiptSample(std::ostream& file,bool on,unsigned scenario){
    Body b(14001+scenario);
    auto r=b.Hit(scenario%2==0,scenario==1,100+scenario);
    auto ledger=std::make_unique<cr::Ledger>();
    const auto now=GetTickCount64();
    ledger->Wound(r.key,r.host,r.slot,r.local.generation,r.body,{},0,now,true,true);
    r.decision=d::reserved.load();
    const auto t=r.decision;
    const bool accepted=scenario!=3;
    const unsigned flags=accepted?512u:1024u;
    auto p=r.playback;
    p.nativeController=b.ctl;p.nativeFlags=flags;p.nativeRequested=true;
    p.stunReceipt.tick=now;p.stunReceipt.requested={flags,500};
    p.began=now;p.nativeDeadline=accepted?1234:0;
    d::Probe probe{t,now};
    probe.route=r.host?d::Probe::Route::Knee:d::Probe::Route::Ordinary;
    b.Set(0,0,0);
    // A layer may have been visible before a delayed request. This must
    // not occupy the slot for the first sample of the new timer.
    d::Arm(t,r.body,b.ctl,now,500);
    d::Observe(t,now,b.ctl,0,0,77,10,true);
    stun_watch_tests::expectedController=b.ctl;
    auto original=std::exchange(stun::originalRequest,&stun_watch_tests::Request);
    Window window;
    Check(stun::Active(b.ctl,&probe,true)==false,"clear before timer");
    bool ok{};
    SetLastError(156);
    const auto returned=stun::Issue(r.body,b.ctl,{flags,500},32,1,ok,&probe,
        [](bool& result,Id ctl,float seconds,unsigned f){result=stun::ObserveRequest(ctl,seconds,f);return true;});
    const auto error=GetLastError();
    stun::originalRequest=original;
    Check(ok==accepted&&returned&&error==761,"timer outcome and error");
    b.Set(ok?1:2,ok?512:16,ok?1234:0);
    const auto active=stun::Active(b.ctl,&probe);
    probe.Query(b.ctl,ok?2:1,0,active?int(*active):-1,false);
    probe.Add(d::Receipt,ok?"verified":"refused",{o::Tag(b.ctl),p.nativeDeadline,flags,now,500,p.nativeDeadline});
    watch::Receiver(r,p,71,r.body,now,b.ctl,int(ok));
    if(on)Check(!d::Get(t)->events[d::Request].Ready(),"uncommitted result escaped its probe");
    probe.Publish();
    std::array<stun_watch_tests::Actor,1> actors{b.Job()};
    const auto sample=[&](Id at,Id frame,bool deciding){
        watch::AfterPass(71,actors,at,[&]{return frame;},deciding);
    };
    sample(now,1,true);
    Proof(file,{returned,ok,error,active.value_or(false),flags});
    window.End(file);
    b.Set(scenario==1?3:1,512,scenario==2?5678:1234);
    Put(b.ctl+0x758,scenario==1?Id(0):Id(88));
    ++actors[0].generation;sample(now+1,2,false);--actors[0].generation;
    d::AfterRequestPass(t,now+1,now-1,2,b.ctl,1,512,999,1234,20);
    d::AfterRequestPass(t,now+1,now,2,b.ctl+8,1,512,999,1234,20);
    d::AfterRequestPass(t,now+501,now,2,b.ctl,1,512,999,1234,20);
    if(on)Check(!d::Get(t)->events[d::RequestSample].Ready(),"wrong request, generation, time or controller");
    sample(now+16,3,false);
    b.Set(1,512,1234);Put(b.ctl+0x758,Id(99));sample(now+32,4,false);
    if(!on)return;
    const auto& e=d::Get(t)->events;
    Check(e[d::AfterPass].result.values[3]==o::Tag(77)&&e[d::RequestSample].Ready()==accepted,
          "earlier sample independent, refusal has no acceptance evidence");
    if(!ok){d::Close(t);return;}
    const auto& first=e[d::RequestSample].result;
    Check(first.tick==now+16&&first.values[3]==o::Tag(scenario==1?0:88)&&first.values[5]==1234&&
          first.values[6]==20&&first.values[7]==3,"first verified post-request descriptor, clock and frame");
    Check(std::string_view(first.reason)==(scenario==1?"same deadline, already clear":
          scenario==2?"deadline changed":"same deadline, active"),"deadline comparison");
    Check(!e[d::FirstActive].result.values[3],"no invented descriptor at acceptance");
    if(scenario==1)Check(!d::Window(b.ctl,now+32),"first clear closes the stock window");
    d::Close(t);
}
inline d::Ticket replacement{};
inline Id replacementBody{};
inline bool __fastcall Reenter(Id ctl,float seconds,unsigned flags){
    Check(GetLastError()==123&&seconds==.5f&&flags==512,"reentrant timer inputs");
    d::Arm(replacement,replacementBody,ctl,GetTickCount64(),500);
    SetLastError(986);return true;
}
inline void CallbackWindow(std::ostream& file,bool on){
    Body b(15001);
    auto r=b.Hit(true,false,80);
    auto ledger=std::make_unique<cr::Ledger>();
    cr::Sample s{};s.body=b.f.a;s.fiber=Id(GetCurrentFiber());
    auto* previous=cr::observing.Set(&s);
    const auto select=std::exchange(mt::original<mt::Reaction>,reinterpret_cast<void*>(&Select));
    const auto hit=std::exchange(mt::original<mt::TakeHit>,reinterpret_cast<void*>(&Hit));
    std::array<Id,4> clips{111,222,333,444};
    std::array<Id,64> rows{};
    for(unsigned i=0;i<4;++i)rows[16*i+1]=Id(&clips[i]);
    const auto invoke=[&]{return mt::HitHook(b.ctl,123,Id(rows.data()),Id(&clips[3]));};
    Window window;
    const auto first=invoke();
    ledger->Wound(r.key,true,r.slot,r.local.generation,r.body,s,0,s.onset,true,true);
    const auto t=d::reserved.load();
    Check(!d::Enter(b.ctl),"ordinary hit has no stock-call window");
    const auto now=GetTickCount64();
    ledger->Evaluate(r.key.scope,now,1,[](const cr::Row&,bool&,unsigned& state,cr::NativeWindow& timer,bool&,d::Probe&){
        state=2;timer={512,500};return std::optional<float>{.1f};
    });
    const auto second=invoke();
    cr::observing.Set(previous);mt::original<mt::Reaction> =select;mt::original<mt::TakeHit> =hit;
    Check(!first&&!second&&s.committed&&s.symbol==444,"same selection and enclosing returns");
    auto* entry=d::Get(t);
    if(on){
        Check(entry==d::Window(b.ctl,now+500)&&!d::Window(b.ctl,now+501),"bounded window");
        const auto& c=entry->hit.choices;
        Check(c.answered&&!c.returned&&c.descriptorRead&&c.actualTag==o::Tag(Id(&clips[3]))&&
              c.eventTag==o::Tag(123),"enclosing answer distinct from verified commit");
        const auto& e=entry->events;
        Check(e[d::NewHit].Ready()&&e[d::NewHit].result.values[7]&&e[d::NextChoice].Ready()&&
              e[d::NextChoice].result.values[2]==4&&e[d::NextChoice].result.values[3]==3&&
              e[d::NextChoice].result.values[4]==444,"competing chooser retained after enclosing return");
        d::Stock(entry,b.ctl,12,0,512,0,now+501);
        Check(!entry->stockCalls,"late return filtered");
    }
    ++r.key.serial;
    replacement=d::Reserve();replacementBody=r.body;
    d::Commit(replacement,r.key,true,r.slot,r.local.generation+1,r.body,s,0,now,false,false,{});
    const auto original=std::exchange(stun::originalRequest,&Reenter);
    SetLastError(123);
    const auto answer=stun::ObserveRequest(b.ctl,.5f,512);
    const auto error=GetLastError();
    stun::originalRequest=original;
    Check(answer&&error==986,"unchanged reentrant return");
    Proof(file,{first,second,s.index,s.symbol,s.committed,answer,error});
    window.End(file);
    if(!on)return;
    auto* fresh=d::Get(replacement);
    Check(fresh==d::Enter(b.ctl)&&!entry->stockCalls&&!fresh->stockCalls,"return crossed the hit boundary");
    const auto at=fresh->opened.load()+1;
    d::HitReturn(entry,r.body,b.ctl,200,1,true,false,1,at);
    d::ChooserReturn(entry,b.ctl,{1,0,100,200,300},at);
    d::Stock(fresh,b.ctl,123,456,512,0,at);
    Check(!fresh->events[d::NewHit].Ready()&&!fresh->events[d::NextChoice].Ready()&&
          fresh->stockCalls==1&&fresh->events[d::Stock0].result.values[1]==123,"only the matching caller survived");
    d::Close(replacement);
    d::Stock(fresh,b.ctl,123,456,512,1,at+1);
    Check(fresh->stockCalls==1,"closed hit ignored");
    ++r.key.serial;
    ledger->Wound(r.key,true,r.slot,r.local.generation,r.body,s,0,now+50,true,true);
}
inline void WindowCases(const char* path){
    std::ofstream file(path,std::ios::binary);
    const bool on=d::Enabled();
    for(unsigned i=0;i<4;++i)ReceiptSample(file,on,i);
    CallbackWindow(file,on);
    Check(std::string_view(d::ChoiceResult(0,0xffff,false))=="empty list"&&
          std::string_view(d::ChoiceResult(4,0xffff,false))=="no selection"&&
          std::string_view(d::ChoiceResult(1,1,false))=="index outside list"&&
          std::string_view(d::ChoiceResult(4,3,false))=="selected index, row unverified","separate selection outcomes");
    const auto json=d::Json();
    std::ofstream out(std::string(path)+".json");out<<json;
    Check(file.good()&&out.good()&&!d::invalid&&d::reserved==(on?7u:0u),"window files and trace gating");
    std::puts("PASS r738 hit-scoped stock returns, reentry, chooser outcomes and first verified post-request descriptor");
}
// Exercise real ledger copies, including a new ticket on an existing row.
// Feed the completed comparison by value. No native deadline write in this test.
inline void Cleanup(std::ostream& file,bool on,unsigned scenario){
    Body b(16001+scenario);
    const auto row=b.Hit(true,false,8);
    const auto now=GetTickCount64();
    auto ledger=std::make_unique<cr::Ledger>();
    const auto wound=[&](cr::Key key,cr::Sample s={}){
        ledger->Wound(key,true,row.slot,row.local.generation,row.body,s,0,now,true,true);
    };
    Window window;
    wound(row.key);
    const auto first=d::reserved.load();
    auto peer=row.peer;peer.onset=now-12;peer.firstTick=now-10;peer.candidates=1;peer.index=0;peer.firearmWitness=true;
    ledger->Peer(row.key,peer,now);
    ledger->Settled(row.key,true);
    ledger->Present(row.key.scope,now,[&](const cr::Row& r){
        auto p=r.playback;
        Check(ledger->ReserveNative(r),"reserved once");
        d::Arm(r.decision,r.body,b.ctl,now,500,true);
        p.nativeRequested=true;p.nativeController=b.ctl;p.nativeDeadline=1234;p.nativeFlags=512;
        return p;
    });
    auto next=row.key;++next.serial;
    if(!scenario){peer.endTick=now+1;peer.window={};ledger->Peer(row.key,peer,now+1);}
    else if(scenario==3)wound(row.key,{row.body,b.ctl,44,512,now,1,0,true});
    else wound(next);
    if(scenario>=2)d::Arm(d::reserved.load(),row.body,b.ctl,now+1,500);
    const auto prior=scenario==2?5678:1234;
    unsigned calls{};
    const auto source=scenario==3?stun::EndSource::Knee:scenario?stun::EndSource::Replaced:stun::EndSource::PeerEnd;
    ledger->Present(row.key.scope,now+2,[&](const cr::Row& r){
        auto p=r.playback;
        Check(r.key==row.key&&p.nativeDeadline==1234&&r.DeadlineTicket()==first,"initiating ticket across replacement");
        stun::ExpiryResult(r.body,p.nativeController,p.nativeDeadline,p.nativeFlags,prior,45,source,r.DeadlineTicket());
        ++calls;p.nativeDeadline=0;p.exit=now+2;
        return p;
    });
    if(!scenario)wound(next);
    Proof(file,{scenario,calls,Id(source),Id(prior),prior==1234});
    window.End(file);
    Check(calls==1,"one deadline comparison");
    if(!on)return;
    const auto& event=d::Get(first)->events[d::Expiry];
    Check(event.Ready()&&event.result.values==std::array<Id,8>{Id(source),1234,Id(prior),45,Id(prior==1234),512}&&
        d::reserved==first+1&&!d::Get(first+1)->events[d::Expiry].Ready(),"only initiating hit owns expiry");
}
inline bool __fastcall RetryStock(Id ctl,float seconds,unsigned flags){
    Check(ctl==stun_watch_tests::expectedController&&seconds>0&&flags==512,"retry stock operands");
    ++stun_watch_tests::calls;return true;
}
inline void Retry(std::ostream& file,bool on,cr::Control owner,bool replace,unsigned move=0,bool inside=false,int order=0){
    Body b(17001+Id(owner));
    auto row=b.Hit(false,false,42);
    auto ledger=std::make_unique<cr::Ledger>();
    const auto now=GetTickCount64();
    auto peer=row.peer;peer.onset=now-150;peer.firstTick=now-120;peer.firstPhase=.1f;
    peer.candidates=1;peer.index=0;peer.firearmWitness=true;
    ledger->Wound(row.key,false,row.slot,row.local.generation,row.body,{},0,now-130,true,true);
    const auto t=d::reserved.load();
    ledger->Settled(row.key,true);
    const auto offer=[&](bool signedTimer){
        const auto at=now-(signedTimer?10:100);
        cr::Key key{};cr::Witness received{};
        ++peer.copyNumber;
        const auto packet=cr::Encode({},row.key,peer,true,at,true);
        Check(cr::Decode({},packet,key,received,signedTimer,signedTimer)&&key==row.key&&
            received.window.Valid()==signedTimer&&received.deferred.Valid()!=signedTimer,"deferred then signed packet");
        ledger->Peer(key,received,at);
    };
    Body moved(b.f.who.id);
    const bool ordinary=owner==cr::Control::Unchecked;
    if(ordinary)peer.knee=false;
    else offer(false);
    Window window;
    if(!ordinary&&owner!=cr::Control::Free)ledger->Present(row.key.scope,now-80,[&](const cr::Row& r){
        if(inside)offer(true);
        auto p=r.playback;p.lastControl.kind=owner;p.exit=now-80;p.state=cr::Presentation::Yielded;
        return p;
    });
    if(on)Check(!d::Get(t)->closed&&!d::Get(t)->opened,"deferred yield has no premature request window");
    if(replace){
        auto next=row.key;++next.serial;
        ledger->Wound(next,false,row.slot,row.local.generation,row.body,{},0,now-50,true,true);
    }
    const auto body=move?moved.f.a:b.f.a;
    const auto controller=move==2?moved.ctl:b.ctl;
    if(move){
        b.f.handle[1]=body;
        Put(body+0x80,row.slot);Put(controller+8,body);
    }
    const auto second=[&](Id tick){
        auto next=row.key;++next.serial;
        ledger->Wound(next,false,row.slot,row.local.generation,body,{},0,tick,true,true);
        ledger->Settled(next,true);
    };
    if(order==1)second(now-16);
    if(!inside)offer(true);
    if(order==2)second(now);
    const auto before=stun_watch_tests::calls;
    stun_watch_tests::expectedController=controller;
    const auto original=std::exchange(stun::originalRequest,&RetryStock);
    const auto attempt=[&](const cr::Row& r,d::Probe& probe){
        auto p=r.playback;
        cr::ApplyNativeStun(r,p,now,8,[]{return cr::ControlRead{cr::Control::Free};},[&](auto w){
            if(move){
                const standalone::guest_combat::Actor actor{{r.slot,r.local.generation,0},r.key.target.guestId};
                Check(actor.Matches(body),"original handle followed the same life");
            }
            Check(ledger->ReserveNative(r),"first real reservation");
            probe.reservation={body,r.slot,r.key.target.guestId,r.key.target.hostId,r.local.generation};
            p.nativeRequested=true;p.nativeController=controller;p.nativeFlags=w.flags;
            probe.route=d::Probe::Route::Ordinary;bool accepted{};
            Check(stun::Issue(body,controller,w,32,1,accepted,&probe,[&](bool& ok,Id ctl,float seconds,unsigned flags){
                if(on)Check(d::Window(ctl,now)==d::Get(t)&&d::Get(t)->boundBody==body,"live body before stock call");
                ok=stun::ObserveRequest(ctl,seconds,flags);return true;
            })&&accepted,"signed request accepted");
            p.nativeDeadline=1234;
            if(order)p.state=cr::Presentation::Stock;
        });
        return p;
    };
    ledger->Present(row.key.scope,now,attempt);
    ledger->Present(row.key.scope,now+1,attempt);
    stun::originalRequest=original;
    const auto count=stun_watch_tests::calls-before;
    if(order){
        if(order==3)second(now+16);
        const auto ctl=Id(moved.other.data());
        standalone::human_melee_trace::Record role{};
        role.life={11,12,13,14,111,3,row.key.target.hostId,row.key.target.guestId};
        role.roles[1]={body,row.key.target.guestId,row.slot,row.local.generation,ctl};
        role.result=123;role.resultGeneration=51;
        d::BeginMelee(role,ctl,9,1,now+250);
        d::EndMelee(d::MeleeLink(ctl),ctl,17,2,1,now+750);
        unsigned cleanups{};
        ledger->Present(row.key.scope,now+1000,[&](const cr::Row& r){
            auto p=r.playback;
            Check(r.key==row.key&&p.nativeDeadline==1234&&r.DeadlineTicket()==t,"delayed request keeps cleanup");
            stun::ExpiryResult(body,controller,p.nativeDeadline,p.nativeFlags,1234,45,
                               stun::EndSource::Expired,r.DeadlineTicket());
            ++cleanups;p.nativeDeadline=0;return p;
        });
        Check(cleanups==1,"one expiry after the delayed request");
        Proof(file,{move,Id(order),cleanups});
        if(on){
            auto* old=d::Get(t);auto* fresh=d::Get(t+1);
            Check(fresh&&old->hit.body==row.body&&old->boundBody==body&&old->events[d::Replacement].Ready()&&
                old->events[d::Expiry].Ready()&&!old->events[d::MeleeStart].Ready()&&!old->events[d::MeleeEnd].Ready(),
                "hit one keeps the original body and cleanup only");
            Check(fresh->hit.serial==row.key.serial+1&&!fresh->opened&&!fresh->control&&!fresh->stockCalls&&
                !fresh->events[d::Request].Ready()&&!fresh->events[d::Expiry].Ready()&&fresh->through==old->through&&
                fresh->events[d::MeleeStart].Ready()&&fresh->events[d::MeleeEnd].Ready()&&!d::MeleeLink(ctl),
                "hit two owns only the later melee pair without a timer");
        }
    }
    Proof(file,{Id(owner),replace,count});window.End(file);
    Check(count==unsigned(!replace),"one surviving request only");
    if(!on)return;
    const auto* record=d::Get(t);
    const auto& e=record->events;
    if(replace)Check(record->closed&&!record->control&&!e[d::Request].Ready()&&!record->stockCalls,"never reopen replacement");
    else Check(record->hit.body==b.f.a&&record->control==controller&&record->stockCalls==1&&e[d::Request].Ready()&&e[d::Request].result.values[6]&&
        e[d::Stock0].Ready()&&e[d::Stock0].result.values[4],"first real request, controller and stock return");
}
// A later bullet can be serviced first. Its refused request leaves no
// deadline, but its verified melee watch remains on the active layer.
inline void DelayedVerification(std::ostream& file,bool on,unsigned moves,bool secondRequest,Id delay,bool third=false){
    Body a(19001),b(19001),c(19001);
    auto row=a.Hit(false,false,1);
    auto second=row.key;++second.serial;
    const auto now=GetTickCount64();
    auto ledger=std::make_unique<cr::Ledger>();
    Window window;
    const auto settle=[&](cr::Key key,Body& at,Id tick){
        ledger->Wound(key,false,row.slot,row.local.generation,at.f.a,{},UINT32_MAX,tick,true,true);
        ledger->Settled(key,true);
    };
    settle(row.key,a,now-220);
    const auto ticket=d::reserved.load();
    settle(second,b,now-100);
    auto& current=moves==1?b:moves==2?c:a;
    const auto body=current.f.a,ctl=current.ctl;
    a.f.handle[1]=body;Put(body+0x80,row.slot);
    unsigned calls{},cleanups{};
    const auto service=[&](cr::Key key,Id tick){
        auto peer=row.peer;peer.knee=false;peer.firearmWitness=true;
        peer.onset=now-(key==second?108:228);peer.firstTick=peer.onset+18;
        peer.firstFrame=key==second?19:12;peer.firstPhase=.1f;
        peer.index=0;peer.candidates=1;peer.window={512,4000};
        peer.copyNumber=1; // Each serial sends its first ordinary reaction.
        auto wire=cr::Encode({},key,peer,true,peer.onset+25,true);
        cr::Key decoded{};cr::Witness message{};
        Check(cr::Decode({},wire,decoded,message,true,true)&&decoded==key,"signed ordinary reaction");
        ledger->Peer(decoded,message,tick-1,8);
        ledger->Present(row.key.scope,tick,[&](const cr::Row& r,d::Probe& probe){
            auto p=r.playback;
            cr::ApplyNativeStun(r,p,tick,8,[]{return cr::ControlRead{cr::Control::Free};},[&](auto w){
                const standalone::guest_combat::Actor actor{{r.slot,r.local.generation,0},r.key.target.guestId};
                Check(r.key==key&&actor.Matches(body)&&ledger->ReserveNative(r),"one verified reservation per hit");
                probe.reservation={body,r.slot,r.key.target.guestId,r.key.target.hostId,r.local.generation};
                probe.route=d::Probe::Route::Ordinary;
                p.nativeRequested=true;p.nativeController=ctl;p.nativeFlags=w.flags;
                bool accepted{};
                Check(stun::Issue(body,ctl,w,32,1,accepted,&probe,[&](bool& ok,Id controller,float seconds,unsigned flags){
                    ++calls;ok=r.key!=second;
                    auto* entry=d::Window(controller,tick);
                    if(on)Check(entry==d::Get(probe.ticket),"stock call belongs to its request");
                    d::Stock(entry,controller,33,std::bit_cast<unsigned>(seconds),flags,ok,tick);
                    return true;
                }),"stock call returned");
                p.nativeDeadline=accepted?1234:0;
                Proof(file,{r.key.serial,w.milliseconds,w.flags,accepted,Id(p.nativeDeadline)});
            });
            p.state=cr::Presentation::Stock;
            return p;
        });
    };
    if(secondRequest)service(second,now-32);
    const auto priorEnd=on?d::Get(ticket+1)->through.load():0;
    if(third){
        auto key=second;++key.serial;
        Body other(19001);
        settle(key,other,now-16);
    }
    service(row.key,now);
    standalone::human_melee_trace::Record role{};
    role.life={11,12,13,14,111,3,row.key.target.hostId,row.key.target.guestId};
    const auto melee=Id(current.other.data());
    role.roles[1]={body,row.key.target.guestId,row.slot,row.local.generation,melee};
    role.result=123;role.resultGeneration=51;
    d::BeginMelee(role,melee,9,1,now+delay);
    d::EndMelee(d::MeleeLink(melee),melee,17,2,1,now+delay+125);
    ledger->Present(row.key.scope,now+4000,[&](const cr::Row& r){
        auto p=r.playback;
        if(p.nativeDeadline){
            Check(r.key==row.key&&r.DeadlineTicket()==ticket,"first request owns the only deadline");
            stun::ExpiryResult(body,ctl,p.nativeDeadline,p.nativeFlags,1234,45,stun::EndSource::Expired,r.DeadlineTicket());
            ++cleanups;p.nativeDeadline=0;
        }
        return p;
    });
    Check(calls==1u+secondRequest&&cleanups==1&&!d::MeleeLink(melee),"request and cleanup counts");
    Proof(file,{moves,secondRequest,third,delay,calls,cleanups});window.End(file);
    if(!on)return;
    auto* first=d::Get(ticket);auto* newer=d::Get(ticket+1);
    auto* owner=d::Get(ticket+(third?2:1));
    Check(first->hit.body==a.f.a&&newer->hit.body==b.f.a&&first->boundBody==body&&first->control==ctl&&
          first->events[d::Request].Ready()&&first->events[d::Stock0].Ready()&&first->events[d::Stock0].result.values[4]&&
          first->events[d::Expiry].Ready()&&!newer->events[d::Expiry].Ready(),"first hit keeps request, return and cleanup");
    Check(first->events[d::Replacement].Ready()&&!first->events[d::MeleeStart].Ready()&&
          !first->events[d::MeleeEnd].Ready()&&owner==d::MeleeOwner(body)&&
          owner->events[d::MeleeStart].Ready()&&owner->events[d::MeleeEnd].Ready(),
          "only the latest accepted hit owns melee on a shared body");
    if(secondRequest)Check(newer->boundBody==body&&newer->control==ctl&&newer->through==priorEnd&&
          priorEnd<first->through&&newer->events[d::Stock0].Ready()&&!newer->events[d::Stock0].result.values[4],
          "earlier service keeps its own refusal and expiry time");
    else Check(!newer->opened&&!newer->control&&!newer->stockCalls,"no invented second request");
    if(third){
        auto* last=d::Get(ticket+2);
        Check(first->events[d::Replacement].result.values[5]==ticket+1&&!last->boundBody&&
              newer->events[d::Replacement].Ready()&&!newer->events[d::MeleeStart].Ready()&&
              !newer->events[d::MeleeEnd].Ready()&&!last->opened&&!last->control,
              "a third contact inherits the watch without a request");
        d::Close(ticket+2);
    }
    d::Close(ticket);d::Close(ticket+1);
}
inline void WoundChronology(const char* path){
    std::ofstream file(path,std::ios::binary);
    const bool on=d::Enabled();
    for(unsigned moves:{1u,2u,3u})
        for(bool secondRequest:{true,false})
            for(Id delay:{48,250,375})DelayedVerification(file,on,moves,secondRequest,delay);
    for(Id delay:{48,250,375})DelayedVerification(file,on,2,true,delay,true);
    Check(file.good()&&!d::invalid&&!d::collisions&&d::reserved==(on?45u:0u),"repeated move evidence");
    std::puts("PASS r740 the newest hit owns melee across repeated moves and delayed requests");
}
inline void WoundOrder(const char* path){
    std::ofstream file(path,std::ios::binary);
    const bool on=d::Enabled();
    for(auto owner:{cr::Control::Free,cr::Control::PhysicalPair,cr::Control::SignedStage,cr::Control::Unchecked})
        for(unsigned move:{1u,2u})
            for(int order:{1,2,3})Retry(file,on,owner,false,move,false,order);
    Check(file.good()&&!d::invalid&&!d::collisions&&d::reserved==(on?48u:0u),"delayed order evidence");
    std::puts("PASS r740 earlier, same-tick and later contacts keep one timer and one matching melee pair");
}
inline void Published(std::ostream& file,bool on,unsigned scenario,bool combined=false){
    namespace h=human_melee_hook_tests;
    namespace hm=standalone::human_melee_trace;
    auto f=std::make_unique<h::Fixture>();
    const bool host=scenario!=1;
    hm::native::Configure(true);f->Link(host);f->Cast(scenario%2,0);f->lateBinding=true;
    const auto link=h::en::CurrentLink();
    const auto view=h::en::book.TrialView(f->Spawner(),0);
    const cr::Key key{{901,902,link.run,link.encounter},{f->Spawner(),0,host?h::PeerId:h::HumanId,host?h::HumanId:h::PeerId},11,host};
    const auto t=d::Reserve();
    const auto now=GetTickCount64();
    const auto body=f->human.Address(),ctl=f->ctl[1].at(),stunCtl=f->hitCtl.at();
    d::Commit(t,key,host,f->human.handle.slot,f->human.handle.generation+unsigned(scenario==2),body,cr::Sample{},0,now,false,false,{});
    d::Arm(t,body,stunCtl,now,4000);
    Check(view.paired&&!standalone::grab_record::journal.mask.load(),"paired life between grabs");
    const auto action=h::pd::Commit(reinterpret_cast<void*>(f->descriptor.at()));
    Check(action==f->action.Address(),"returned action");
    f->retireOnRelease=scenario==3;
    Window window;
    const auto start=mt::StartHook(ctl,action,0);
    const auto error=GetLastError();
    // Supply the verified current allocation to the sender as a move from
    // a prior address. Both observers see the real fixture callbacks.
    namespace history=standalone::combat_history;
    const auto generation=f->action.handle.generation;
    if(combined){
        const h::pd::Action live{action,h::Move,{27,1,117},generation};
        const standalone::r97_melee::NativePair tracks{{h::Move,h::Move+1,generation,0},{h::Move,h::Move+2,generation,1}};
        h::pd::Owner owner{};
        owner.move.name=h::Move;owner.move.serial=91;owner.move.episode=17;
        owner.move.witnessedPair=true;owner.move.performers=tracks;
        owner.last=live;owner.last.instance=f->descriptor.at();owner.root=owner.last;
        auto stale=live;++stale.generation;
        Check(!h::pd::RebindOwnerAction(owner,stale,tracks)&&h::pd::RebindOwnerAction(owner,live,tracks)&&
              owner.root==live&&owner.last==live&&owner.move.serial==91&&owner.move.episode==17,"one verified opening");
        Proof(file,{owner.move.serial,owner.move.episode,owner.last.name,owner.last.generation});
        if(on&&scenario!=2){
            const auto& row=d::Get(t)->events[d::MeleeStart];
            Check(row.Ready()&&row.result.values[5]==o::Tag(owner.last.instance)&&
                row.result.values[7]==owner.last.generation,"wound start agrees with the current sender allocation");
        }
    }
    if(scenario==1)d::Close(t);
    if(scenario==4)Put(body+0x94,f->human.handle.generation+1);
    const auto end=mt::EndHook(ctl,2);
    Proof(file,{scenario,start,error,end,f->ends});window.End(file);
    Check(start==71&&error==396&&end==61&&f->ends==1,"stock start and end unchanged");
    if(combined){
        unsigned ends{};
        history::lanes[history::Bite].Drain([&](const history::Event& e){
            if(std::string_view(e.name)=="controller end"){
                ++ends;
                Check(e.data[0]==o::Tag(ctl)&&e.data[1]==o::Tag(f->action.handle.slot)&&
                    e.data[2]==generation&&e.data[4]==2&&e.data[5]==end,"release belongs to the same controller and allocation");
            }
            return true;
        });
        Check(ends==unsigned(on),"one history release when enabled");
    }
    if(!on)return;
    const auto& e=d::Get(t)->events;
    Check(e[d::MeleeStart].Ready()==(scenario!=2)&&e[d::MeleeEnd].Ready()==(scenario<2),"verified role and unchanged life only");
    if(scenario<2)for(auto ev:{d::MeleeStart,d::MeleeEnd}){
        const auto& v=e[ev].result.values;
        Check(v[0]==o::Tag(body)&&v[1]==o::Tag(ctl)&&v[2]==o::Tag(stunCtl)&&!v[3],"distinct controllers, same life");
    }
}
inline void CombinedAction(const char* path){
    const bool on=d::Enabled();
    Check(standalone::combat_history::On()==on&&standalone::interactions::enabled==on&&
        standalone::limb_record::enabled==on&&standalone::partner_backpack::orientation::enabled==on&&
        standalone::continuity::enabled==on&&standalone::continuous_fire::On()==on&&
        standalone::camera_history::On()==on,"all recorders use the requested setting");
    std::ofstream file(path,std::ios::binary);
    for(unsigned i=0;i<5;++i)Published(file,on,i,true);
    Check(file.good()&&d::reserved==(on?5u:0u),"five controller decisions");
    std::puts("PASS r740 one sender opening, matching wound and history identities, changed lives rejected");
}
inline void MovedRelease(std::ostream& file,bool on,unsigned scenario){
    namespace h=human_melee_hook_tests;
    namespace hm=standalone::human_melee_trace;
    auto f=std::make_unique<h::Fixture>();
    const bool host=(scenario%2)==0;
    const auto trial=scenario/2;
    hm::native::Configure(true);f->Link(host);f->Cast(0,0);f->lateBinding=true;
    const auto link=h::en::CurrentLink();
    const auto view=h::en::book.TrialView(f->Spawner(),0);
    const cr::Key key{{901,902,link.run,link.encounter},{f->Spawner(),0,host?h::PeerId:h::HumanId,host?h::HumanId:h::PeerId},11,host};
    const auto t=d::Reserve();
    const auto now=GetTickCount64();
    const auto body=f->human.Address(),ctl=f->ctl[1].at(),stunCtl=f->hitCtl.at();
    d::Commit(t,key,host,f->human.handle.slot,f->human.handle.generation,body,cr::Sample{},0,now,false,false,{});
    d::Arm(t,body,stunCtl,now,4000);
    Check(view.paired&&!standalone::grab_record::journal.mask.load(),"paired life between grabs");
    const auto action=h::pd::Commit(reinterpret_cast<void*>(f->descriptor.at()));
    Check(action==f->action.Address(),"returned action");
    f->retireOnRelease=trial==5;
    Window window;
    const auto start=mt::StartHook(ctl,action,0);
    const auto error=GetLastError();
    namespace history=standalone::combat_history;
    const auto generation=f->action.handle.generation;
    const standalone::r97_melee::NativePair tracks{{h::Move,h::Move+1,generation,0},{h::Move,h::Move+2,generation,1}};
    h::pd::Owner owner{};
    owner.move.name=h::Move;owner.move.serial=91;owner.move.episode=17;
    owner.move.witnessedPair=true;owner.move.performers=tracks;
    owner.last={action,h::Move,{27,1,117},generation};owner.root=owner.last;
    if(on)Check(d::Get(t)->events[d::MeleeStart].Ready(),"verified opening before move");
    auto moved=std::make_unique<NavigationActor>(3,generation);
    moved->object=f->action.object;
    if(trial!=0&&trial!=5){
        f->action.slot[1]=moved->Address();
        for(auto& process:f->roleProcess)h::Put(process.at()+0x10,moved->Address());
        if(trial==2)h::Put(action+0x94,generation+10);
        if(trial==3){h::Put(moved->Address()+0x94,generation+1);++f->action.handle.generation;
            h::Put(f->ctl[0].at()+0x130,f->action.handle);h::Put(ctl+0x18,f->action.handle);}
        if(trial==4)d::Close(t);
    }
    native_join::native::Handle player{},npc{};
    Check(native_join::native::Read(f->ctl[0].at()+0x130,player)&&native_join::native::Read(ctl+0x18,npc),"both controllers");
    const auto address=native_join::native::Resolve(player);
    Check(address&&address==native_join::native::Resolve(npc)&&npc.slot==f->action.handle.slot&&player.generation==npc.generation,"same shared allocation");
    auto live=owner.last;live.instance=address;live.generation=npc.generation;
    auto observed=tracks;
    if(trial==6)++live.lineage.step;
    if(trial==7)++observed.infected.clip;
    if(trial==8)std::swap(observed.player.role,observed.infected.role);
    if(trial==9)++live.name;
    if(trial==10)++live.lineage.context;
    if(trial==11)++live.lineage.id;
    const bool rebound=h::pd::RebindOwnerAction(owner,live,observed);
    if(rebound){
        const standalone::guest_combat::Actor first{f->actors[0],37010+f->actors[0].generation};
        const standalone::guest_combat::Actor second{f->actors[1],f->LocalId()};
        d::SharedAction::From(action,live,first,f->bodies[0],second,body,tracks.player.clip,tracks.infected.clip).Publish();
    }
    Check(rebound==(trial==1||trial==2||trial==4)&&owner.move.serial==91&&owner.move.episode==17,"sender move result");
    const bool hasLink=d::MeleeLink(ctl)!=nullptr;
    const auto end=mt::EndHook(ctl,2);
    Proof(file,{scenario,start,error,end,f->ends});window.End(file);
    Check(start==71&&error==396&&end==61&&f->ends==1,"stock start and end unchanged");
    {
        unsigned ends{};
        history::lanes[history::Bite].Drain([&](const history::Event& e){
            if(std::string_view(e.name)=="controller end"){
                ++ends;
                Check(e.data[0]==o::Tag(ctl)&&e.data[1]==o::Tag(f->action.handle.slot)&&
                    e.data[2]==npc.generation&&e.data[4]==2&&e.data[5]==end,"release belongs to the same controller and allocation");
            }
            return true;
        });
        Check(ends==unsigned(on),"one history release when enabled");
    }
    Check(hasLink==on&&!d::MeleeLink(ctl),"one release consumes the original link");
    if(on){
        const auto& e=d::Get(t)->events;
        Check(e[d::MeleeStart].result.values[5]==o::Tag(action),"the start retains its original address");
        Check(e[d::MeleeEnd].Ready()==(trial<3||trial==4),"only the same observed action may finish");
    }
}
// The second receipt can precede its timer. Check both orders around
// the melee opening and preserve ownership through duplicates and old wire.
inline void MovedHit(std::ostream& file,bool on,unsigned scenario){
    Body first(17801+scenario),next(first.f.who.id);
    auto r=first.Hit(false,false,11);
    auto k=r.key;
    const auto body=next.f.a,ctl=Id(next.other.data());
    const auto stun=scenario%2?next.ctl:first.ctl;
    const auto now=Id(140000);
    auto ledger=std::make_unique<cr::Ledger>();
    Window window;
    ledger->Wound(k,false,r.slot,r.local.generation,r.body,{},0,now,true,true);
    const auto t=d::reserved.load();
    d::Arm(t,body,stun,now+10,3875,true,{body,r.slot,k.target.guestId,k.target.hostId,r.local.generation});
    standalone::human_melee_trace::Record row{};
    row.life={11,12,13,14,111,3,k.target.hostId,k.target.guestId};
    row.roles[1]={body,k.target.guestId,r.slot,r.local.generation,ctl};
    row.result=123;row.resultGeneration=51;
    const auto trial=scenario/2;
    if(trial==1)d::BeginMelee(row,ctl,9,1,now+250);
    auto newer=k;
    ++newer.serial;
    if(trial==2)newer.serial=k.serial;
    if(trial==3)newer.serial=k.serial-1;
    if(trial==4)++newer.scope.encounter;
    if(trial==5)++newer.target.occurrence;
    const auto hit=[&]{
        ledger->Wound(newer,false,trial==6?next.f.who.entry:r.slot,r.local.generation+unsigned(trial==7),
                      body,{},0,now+350,true,true);
    };
    hit();hit();
    if(trial==2){
        Check(d::reserved==t,"retransmissions cannot replace a contact");
        cr::Sample committed{body,stun,888,512,now+351,1,0,true};
        ledger->Wound(k,false,r.slot,r.local.generation,body,committed,0,now+351,true,true);
        Check(d::reserved==t+unsigned(on),"a first local result has its own ticket");
    }
    if(trial!=1)d::BeginMelee(row,ctl,9,1,now+500);
    d::EndMelee(d::MeleeLink(ctl),ctl,17,2,1,now+750);
    Proof(file,{scenario,newer.serial});window.End(file);
    if(!on)return;
    auto* old=d::Get(t);
    const auto& e=old->events;
    Check(old->hit.body==r.body&&old->boundBody==body&&e[d::Replacement].Ready()==(trial<2),
          "only a new hit on the same life replaces the wound");
    if(trial>=4){
        // A new encounter, occurrence, slot or generation proves a different
        // occupant. A callback carrying the previous role cannot reclaim it.
        auto* occupant=d::Get(t+1);
        Check(occupant&&d::MeleeOwner(body)==occupant&&d::MeleeOwner(r.body)==old&&
              !e[d::MeleeStart].Ready()&&!e[d::MeleeEnd].Ready()&&
              !occupant->events[d::MeleeStart].Ready()&&!occupant->events[d::MeleeEnd].Ready(),
              "a stale role must reach neither life at a reused address");
        row.life[3]=newer.scope.encounter;row.life[5]=newer.target.occurrence;
        row.roles[1].slot=trial==6?next.f.who.entry:r.slot;
        row.roles[1].generation=r.local.generation+unsigned(trial==7);
        d::BeginMelee(row,ctl,9,1,now+751);
        d::EndMelee(d::MeleeLink(ctl),ctl,17,2,1,now+850);
        Check(occupant->events[d::MeleeStart].Ready()&&occupant->events[d::MeleeEnd].Ready()&&
              !occupant->opened&&!occupant->through&&!e[d::MeleeStart].Ready()&&!e[d::MeleeEnd].Ready(),
              "the new role owns both events without inheriting the old watch");
        return;
    }
    Check(e[d::MeleeStart].Ready()==(trial!=0)&&e[d::MeleeEnd].Ready()==(trial>=2),
          "duplicates and old serials cannot displace the owner");
    if(trial<2){
        auto* fresh=d::Get(t+1);
        Check(fresh&&!fresh->opened&&!fresh->control&&fresh->through==old->through&&
            fresh->events[d::MeleeStart].Ready()==(trial==0)&&fresh->events[d::MeleeEnd].Ready()==(trial==0),
            "only a later opening belongs to the new hit, no synthetic timer or orphan end");
    }
}
inline void WoundMoves(const char* path){
    std::ofstream file(path,std::ios::binary);
    const bool on=d::Enabled();
    for(unsigned i=0;i<24;++i)MovedRelease(file,on,i);
    for(unsigned i=0;i<16;++i)MovedHit(file,on,i);
    Check(file.good()&&!d::invalid&&!d::collisions,"wound move evidence");
    std::puts("PASS r740 moved releases keep one verified action and second hits take over later melee");
}
inline void ReuseController(){
    standalone::human_melee_trace::Record row{};
    row.life={11,12,13,14,111,3,8888,7777};
    row.roles[1]={98,7777,97,7,96};row.result=123;row.resultGeneration=5;
    for(unsigned i=1;i<=16;++i){
        const auto t=d::Reserve();
        const cr::Key k{{11,12,13,14},{111,3,7777,8888},i,false};
        d::Commit(t,k,false,97,7,98,cr::Sample{},0,1000,false,false,{});
        d::Arm(t,98,95,1000,2000);
        d::BeginMelee(row,96,123,1,1000+i);
        d::EndMelee(d::MeleeLink(96),96,234,2,1,1001+i);
        if(t)Check(d::Get(t)->events[d::MeleeEnd].Ready(),"repeated controller reuse must release index slots");
    }
}
// Check 7 runs after a verified melee start but before the matching end.
// Keep the original deadline even though the owner stops polling.
inline void DescriptorEnd(std::ostream& file,bool on,Id descriptor,bool replace){
    Body b(18001);
    auto row=b.Hit(true,false,41);row.key.hostOrigin=true;
    constexpr Id now=630981328;
    const auto ctl=Id(b.other.data());
    cr::Sample sample{row.body,b.ctl,888,512,now-32,1,0,true};
    auto ledger=std::make_unique<cr::Ledger>();
    ledger->Wound(row.key,true,row.slot,row.local.generation,row.body,sample,0,now-32,true,true);
    const auto ticket=d::reserved.load();
    Window window;
    ledger->Evaluate(row.key.scope,now,57313,[](const cr::Row&,bool&,unsigned& stunLevel,cr::NativeWindow& w,bool& kneeFlag){
        stunLevel=2;w={512,6645};kneeFlag=true;return std::optional<float>{.00324702f};
    });
    d::Observe(ticket,now+140,b.ctl,1,512,sample.descriptor,0x7000000000000000ull,true);
    standalone::human_melee_trace::Record role{};
    role.host=true;role.playerRole=1;role.result=123;role.resultGeneration=179349;
    role.life={11,12,13,14,111,3,row.key.target.hostId,row.key.target.guestId};
    role.roles[0]={row.body,row.key.target.hostId,row.slot,row.local.generation,ctl};
    d::BeginMelee(role,ctl,9,1,now+157);
    Put(b.ctl+0x758,descriptor);
    unsigned checks{};
    ledger->Evaluate(row.key.scope,now+172,57323,[&](const cr::Row& r,bool& ended,unsigned&,cr::NativeWindow&,bool&,d::Probe& p)->std::optional<float>{
        Id owner{},observed{};
        Check(mt::Argument(r.sample.controller+8,owner)&&owner==r.body&&
              mt::Argument(r.sample.controller+0x758,observed)&&observed!=r.sample.descriptor,"owner check 7");
        ++checks;ended=true;
        p.OwnerDescriptor("descriptor replaced",r.sample.controller,r.sample.descriptor,o::Tag(observed),r.sample.onset);
        return {};
    });
    if(replace){
        auto next=row.key;++next.serial;
        ledger->Wound(next,true,row.slot,row.local.generation,row.body,{},0,now+173,true,true);
    }
    d::Observe(ticket,now+203,b.ctl,0,512,0,0x7000000000000000ull,true);
    d::EndMelee(d::MeleeLink(ctl),ctl,17,2,1,now+250);
    Proof(file,{descriptor,replace,checks});window.End(file);
    Check(checks==1,"owner descriptor check reached");
    if(!on)return;
    const auto& e=d::Get(ticket)->events;
    Check(e[d::Descriptor].Ready()&&e[d::Descriptor].result.values[2]==o::Tag(descriptor)&&
          e[d::Replacement].Ready()==replace&&e[d::MeleeStart].Ready()&&e[d::MeleeEnd].Ready()==!replace&&
          !d::MeleeLink(ctl),"only a new wound invalidates the matching release");
}
inline void ContinuityCases(const char* path){
    std::ofstream file(path,std::ios::binary);
    const bool on=d::Enabled();
    for(auto owner:{cr::Control::Free,cr::Control::PhysicalPair,cr::Control::SignedStage})
        for(bool inside:{false,true})if(!inside||owner!=cr::Control::Free)
            for(unsigned move:{1u,2u})Retry(file,on,owner,false,move,inside);
    for(auto descriptor:{Id(0),Id(999)})for(bool replace:{false,true})DescriptorEnd(file,on,descriptor,replace);
    std::ofstream out(std::string(path)+".json");out<<d::Json();
    Check(file.good()&&out.good()&&!d::invalid&&!d::collisions&&d::reserved==(on?16u:0u),"continuity evidence");
    std::puts("PASS r738 moved signed requests keep one return and descriptor changes preserve matching melee ends");
}
inline void EdgeCases(const char* path){
    std::ofstream file(path,std::ios::binary);
    const bool on=d::Enabled();
    for(unsigned i=0;i<4;++i)Cleanup(file,on,i);
    for(auto owner:{cr::Control::PhysicalPair,cr::Control::SignedStage})for(bool replace:{false,true})Retry(file,on,owner,replace);
    for(unsigned i=0;i<5;++i)Published(file,on,i);
    ReuseController();
    std::ofstream out(std::string(path)+".json");out<<d::Json();
    Check(file.good()&&out.good()&&!d::invalid&&!d::collisions&&d::reserved==(on?35u:0u),"edge cases and trace gating");
    std::puts("PASS r738 cleanup ticket, signed retry after yield and verified melee life between grabs");
}
} // namespace wound_decision_tests
