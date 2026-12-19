#pragma once
#include "../src/rescue_speech.hpp"
#include "../src/grapple_rescue.hpp"
#include "../src/retail_pins.hpp"
#include <stdexcept>
namespace standalone::speech {
struct Registers {U ax,cx,dx,r8,r9,r10,r11,bx,bp,si,di,r12,r13,r14,r15,flags;};
extern "C" void NrSpeechObserve(unsigned,const Registers*,U);
inline void TestSpeech(){
    namespace s=retail::speech;
    const auto check=[](bool pass){if(!pass)throw std::runtime_error("rescue speech trace mismatch");};
    const auto ptr=[](auto& data){return reinterpret_cast<U>(&data);};
    auto last=[](){return rows[(serial-1)%rows.size()];};
    auto seen=[](std::string_view name){return std::count_if(rows.begin(),rows.end(),[&](const auto& r){return r.event&&name==r.event;});};
    ready=true;frame=123;
    struct Link {U hostBoot=31,joinBoot=44,run=5,encounter=6;bool host=true;} link;
    Context(link,9);
    std::array<U,80> f{},cmd{},fn{},c{};
    const U addr=ptr(f);
    fn[0]=ptr(cmd);fn[1]=ptr(c);fn[2]=Sid("function");fn[4]=Sid("melee-event-script-func");fn[5]=0xdeadbeef1337f00dULL;
    f[1]=ptr(fn);f[4]=101;f[5]=102;
    auto step=[&](unsigned pc,U value){f[0]=(12ull<<32)|pc;f[15]=value;Loop(addr,ptr(cmd),pc);};
    for(unsigned i=1;i<=4;++i){
        fn[3]=12+4*(i==1?57:72);fn[6]=U(i==1?52:63)<<32;
        c[1]=i==1?Sid("already-voxed-grab"):Sid("melee-time-entered-struggle");
        c[3]=Grabbed;c[5]=i==2?Sid("already-shouted-for-help-1"):i==3?Sid("already-shouted-for-help-2"):Sid("already-shouted-for-help-3");
        c[7]=i==3?Desperate:Help;
        if(i!=1)step(23,0x41200000);
        step(i==1?23:34,0);
        check(last().key.stage==i&&last().key.attempt==0);
        step(i==1?41:52,0);
        f[52]=i==1?Grabbed:c[7];f[53]=102;
        auto copy=f;
        Registers args{};args.cx=ptr(f[15]);args.dx=7;args.r8=ptr(f[52]);
        NrSpeechObserve(s::Script,&args,addr);
        check(f==copy&&last().key.stage==i&&last().key.request==i&&last().key.episode==1);
        step(i==1?49:60,0);
    }
    check(holds[0].known==15&&holds[0].flags==15);
    fn[3]=12+4*87;fn[6]=76ull<<32;c[6]=Sid("buddy-exited-struggle-rescue");c[9]=Save;f[4]=102;f[5]=101;
    for(auto pc:{24u,30u,36u,57u})step(pc,0);
    check(holds[0].closed&&holds[0].flags==1&&seen("rescue broadcast returned")==1);
    std::cout<<"PASS r593 distinct grab, two help calls, desperate, flags, broadcast and immutable VM inputs\n";
    std::array<U,1024> stack{};const U top=ptr(stack[800]);
    U roles[]{111,222};Registers x{};x.dx=Save;x.r8=2;x.r9=ptr(roles);
    auto hit=[&](unsigned site,U sp){NrSpeechObserve(site,&x,sp);};
    hit(s::Manager,top);const auto id=last().key.request;
    const U route=top-0x120;
    hit(s::Route,route);x.bx=Save;x.ax=1;hit(s::Pending,route-0x148);
    check(last().key.request==id&&std::string_view(last().reason)=="duplicate refused");
    x.ax=0;hit(s::Pending,route-0x148);hit(s::Allocate,route-0x148);
    check(std::string_view(last().reason)=="queue allocation refused");
    x.di=ptr(stack[70]);hit(s::Allocate,route-0x148);hit(s::Enqueue,route-0x148);
    hit(s::ManagerReturn,top-0x118);stack[800]=0x334059;x.si=x.di;hit(s::Process,top);
    check(last().key.request==id&&seen("dequeued")==1);
    U actor[90]{};actor[24]=111;actor[18]=U{11}<<32;
    x.di=0;x.ax=ptr(actor);hit(s::Role,top-0xa8);
    x.di=1;x.ax=0;hit(s::Role,top-0xa8);
    const U select=top-0xb0;
    U conversation[]{901,19};x.r8=ptr(conversation);x.r9=Save;x.dx=ptr(actor);
    hit(s::Select,select);
    x.bp=ptr(stack[300]);x.bx=ptr(stack[200]);x.r15=ptr(stack[210]);x.ax=1;
    hit(s::Value,select-0x668);hit(s::Range,select-0x668);hit(s::Row,select-0x5b8);
    check(seen("criteria result")==1&&seen("symbol fact")==1&&seen("range fact")==1);
    U event=Sid("vox-event-player-rescue-buddy-fem-spj"),take=9999;
    stack[289]=event;stack[295]=0x101;x.di=Save;
    hit(s::Best,select-0x258);check(last().key.request==id&&seen("remap")==1);
    U component[230]{},handle[]{0,ptr(actor)},params[]{event,0,901,19,0,0,0,0,0,0,0};
    component[10]=ptr(handle);component[11]=11;
    x.cx=ptr(component);x.dx=ptr(params);hit(s::Vox,top);
    check(last().key.request==id);
    x.r12=ptr(event);x.r13=x.cx;x.ax=0;hit(s::Character,top-0x398);
    check(seen("character lookup")==1);
    params[0]=ptr(event);params[1]=ptr(take);params[2]=0;params[3]=901;params[4]=19;
    hit(s::Take,top-0x3a0);x.r14=ptr(params);x.di=x.cx;x.ax=ptr(conversation);x.r15=ptr(actor);
    hit(s::Start,top-0x40);check(last().key.request==id&&seen("OnVoxStart")==1);
    stack[800]=0x1e326d3;U subtitle[16]{};subtitle[4]=take;x.dx=ptr(subtitle);
    hit(s::Subtitle,top);check(last().key.request==id&&seen("subtitle show")==1);
    hit(s::Interrupt,top);x.bp=x.cx;x.bx=ptr(actor);hit(s::End,top);
    check(last().key.request==id&&seen("VOX end")==1);
    std::cout<<"PASS r593 pending match, allocation refusal, queue identity, roles, criteria, bank miss, take, start, subtitle and end\n";
    link.host=false;Context(link,10);
    x={};x.dx=Running;hit(s::AiApproach,top);auto ai=last().key.request;
    x.r8=1;x.r9=ptr(roles);hit(s::Manager,top-0x68);check(last().key.request==ai&&last().key.stage==6);
    hit(s::Route,top-0x188);stack[(top-0x2d8-ptr(stack))/8]=0x31a3af;hit(s::Process,top-0x2d8);
    check(last().key.request==ai&&seen("direct")==1);
    const auto n=serial;enabled=false;hit(s::AiApproach,top);enabled=true;check(serial==n);
    const auto lost=drops.load();busy.test_and_set();hit(s::AiApproach,top);busy.clear();
    check(drops==lost+1&&serial==n);
    check(Snapshot().find("\"stage\":\"late help\"")!=std::string::npos);
    for(size_t i=0;i<rows.size();++i)Emit(context,"bounded");
    check(overwrites==n&&rows.size()==4096);
    std::cout<<"PASS r593 AI approach, direct route, guest scope, disabled, contention and bounded history\n";
    // Lose only A's end. Even if the diagnostic row still names A, the
    // stock script request before B binds must suppress B's opening.
    auto& lines=recentLines.seat[false];
    auto old=context;old.grab=41;old.episode=211;
    NewHold(old,101,333,GetTickCount64());
    struct Attempt {standalone::grapple_rescue::Grab grab{};U press{};} attempt;attempt.grab.token=41;
    busy.test_and_set();Milestone("hold ended",10,attempt,0,nullptr);busy.clear();
    U opening[]{Grabbed,333};
    x={};x.dx=2;x.r8=ptr(opening);hit(s::Script,top);
    check(last().key.grab==41);
    const U at=last().tick;
    check(!lines.Note(333,Grabbed,at+1000,true));
    check(lines.Note(334,Grabbed,at+1000,true)&&lines.Note(333,Help,at+1000,true));
    check(lines.Note(333,Grabbed,at+LineWindow,true));
    check(!lines.Note(333,Grabbed,at+LineWindow+1,true));
    std::puts("PASS r605 B5 missed A end, stock observer before B, same speaker blocked, different speaker and kind independent, expiry and own retry");
    Context(link,11);
    U grabRoles[]{333};
    x={};x.dx=Help;x.r8=1;x.r9=ptr(grabRoles);
    hit(s::Manager,top);hit(s::Manager,top);
    check(x.r8==1&&!lines.Note(333,Help,last().tick,true));
    Key key=context;key.stage=3;
    const Submission added{key,{Desperate,333}};
    submitted=&added;
    x={};x.dx=7;x.r8=ptr(added.args);hit(s::Script,top);
    submitted=nullptr;
    check(!lines.Note(333,Desperate,last().tick,true));
    // Unattributed playback can arrive long after the script request.
    for(auto voice:{Sid("vox-event-friendly-grabbed"),Sid("vox-event-friendly-grabbed-need-help"),
                    Sid("vox-event-friendly-grabbed-need-help-abby"),Sid("vox-event-friendly-grabbed-desperate")}){
        lines.Reset();event=voice;
        x={};x.r14=ptr(params);x.di=ptr(component);x.ax=ptr(conversation);x.r15=ptr(actor);
        hit(s::Start,top-0x40);
        check(!lines.Note(111,LineKind(voice),last().tick+2050,true));
        check(lines.Note(112,LineKind(voice),last().tick+2050,true));
    }
    std::puts("PASS r605 stock manager, own script, unlinked playback start and both help variants use the actual speaker");
    Context(link,12);
    x={};x.dx=2;x.r8=ptr(opening);
    busy.test_and_set();hit(s::Script,top);busy.clear();
    check(!lines.Note(333,Grabbed,GetTickCount64(),true));
    x={};x.dx=Help;x.r8=1;x.r9=ptr(grabRoles);
    busy.test_and_set();hit(s::Manager,top);busy.clear();
    check(!lines.Note(333,Help,GetTickCount64(),true));
    check(lines.Note(333,Help,GetTickCount64()+LineWindow,true));
    Context(link,13);
    check(!lines.Note(333,Grabbed,GetTickCount64(),true));
    ++link.hostBoot;Context(link,14);
    check(!lines.Note(333,Grabbed,GetTickCount64(),true));
    check(recentLines.seat[true].Note(333,Grabbed,GetTickCount64(),true));
    ++link.joinBoot;Context(link,15);
    check(lines.Note(333,Grabbed,GetTickCount64(),true));
    Context(link,16);
    check(!lines.Note(333,Grabbed,GetTickCount64(),true));
    ++link.encounter;Context(link,17);
    check(lines.Note(333,Grabbed,GetTickCount64(),true));
    std::puts("PASS r605 S2 busy script and manager use short speaker vetoes and reset with the encounter");
    std::puts("PASS r605 B16 stock and busy speaker guards survive scope changes and reset independently by victim and encounter");
    RescueQuiet reconnect;
    reconnect.ObserveConnection(41,true,1000);
    reconnect.ObserveConnection(41,false,5010);
    reconnect.ObserveConnection(41,false,5100);
    for(bool seat:{false,true}){
        check(!reconnect.Allowed(seat,8009)&&reconnect.Allowed(seat,8010));
        check(!reconnect.rescue[seat]);
    }
    reconnect.ObserveConnection(41,true,5190);
    reconnect.ObserveConnection(41,true,5250);
    for(bool seat:{false,true})check(!reconnect.Allowed(seat,8189)&&reconnect.Allowed(seat,8190));
    reconnect.Stop(true,5400,true);
    reconnect.ObserveConnection(43,true,5300);
    check(reconnect.until[false]==8300&&reconnect.until[true]==8400);
    check(!reconnect.rescue[false]&&reconnect.rescue[true]);
    std::puts("PASS r605 B17 connection and scope changes quiet both seats without a grab and preserve later rescue stops");
    for(bool missed:{false,true}){
        U call[]{event,take,0,0};x={};x.cx=ptr(component);x.dx=ptr(call);
        hit(s::Vox,top);const auto returns=seen("VOX return");
        check(std::string_view(last().event)=="VOX request");
        bool sampled=false;
        for(const auto& field:last().fields)if(field.name&&std::string_view(field.name)=="effortActiveAtVox")sampled=true;
        check(sampled);
        if(missed){busy.test_and_set();x.ax=1;hit(s::VoxReturn,top-0x138);busy.clear();}
        call[0]=Sid("unrelated-fighting-sound");hit(s::Vox,top);
        x.ax=0;hit(s::VoxReturn,top-0x138);check(seen("VOX return")==returns);
        call[0]=event;hit(s::Vox,top);hit(s::VoxReturn,top-0x138);check(seen("VOX return")==returns+1);
    }
    std::puts("PASS rescue speech consumes the same VOX call once, even after a missed return or reused worker stack");
    ready=false;
}
}
