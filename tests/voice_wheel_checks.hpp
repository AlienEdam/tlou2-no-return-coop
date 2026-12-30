#pragma once
#include "../src/voice_wheel_native.hpp"
#include "../src/audio_hideout.hpp"
#include <set>

namespace voice_wheel_tests {
using Id=std::uint64_t;
namespace lines=standalone::voice_lines;
namespace wheel=standalone::voice_wheel;
namespace gi=standalone::game_input;
namespace wire=standalone::r15_audio::wire;
namespace hideout=standalone::r15_audio::hideout;

inline void Table(){
    std::set<std::pair<Id,Id>> seen;std::set<Id> takes;
    for(const auto& l:lines::Lines){
        Check(l.character<lines::Characters&&l.slot<lines::Slots&&l.event&&seen.insert({l.event,l.take}).second,"every line once");
        Check(takes.insert(l.take).second,"a clip has one event");
        Check(std::string_view(l.label)==lines::Label(l.character,l.slot),"one label for a slot");
        Check(std::string_view(l.label).size()<10,"label fits its place");
    }
    for(unsigned c=0;c<lines::Characters;++c)for(unsigned s=0;s<lines::Slots;++s){
        const auto* a=lines::Choose(c,s,0,0);Check(a&&a->character==c&&a->slot==s,"every character has all eight");
        unsigned count{};for(const auto& l:lines::Lines)count+=l.character==c&&l.slot==s;
        for(unsigned r=0;r<12;++r)Check((lines::Choose(c,s,r,a->take)==a)==(count==1),"no clip twice in a row");
    }
    const auto extra=lines::Sid("ell-gam-joe-school-fight-corridor-sp-002");
    Check(!lines::Find(0x3d0b059d647f11d3ULL,extra)&&lines::Spoken(0x3d0b059d647f11d3ULL,extra)==lines::First(0,3),"extra archive clip becomes a stock one");
    Check(lines::Spoken(0x3d0b059d647f11d3ULL,lines::Sid("joe-gen-check-in-plyr-wounded-wh-002"))->character==3,"the same event for Joel stays Joel's");
    // Marks and wheel lines share the grants that let Ellie speak.
    for(const auto& l:lines::Lines)if(!l.character)
        Check(!standalone::ping_voice::EventFor(standalone::ping_voice::Voices.front(),l.take),"no clip is both a mark and a wheel line");
}
struct Drive {
    wheel::Control control;wheel::Input in{};
    Drive(){in.usable=true;in.visible=true;in.character=3;in.now=1000;}
    wheel::Output Step(bool key,long dx=0,long dy=0,Id ms=16){in.now+=ms;in.key=key;in.dx=dx;in.dy=dy;return control.Step(in);}
    void Open(){Step(false);for(unsigned i=0;i<16;++i)Step(true);Check(control.Open(),"wheel open");}
};
inline void Choice(){
    Drive d;d.Step(false);
    for(unsigned i=0;i<14;++i)Check(!d.Step(true).open,"a tap opens nothing");
    Check(!d.Step(false).speak,"a tap says nothing");
    d.Open();Check(!d.Step(false).speak,"middle says nothing");
    // Up, then clockwise: the same directions as the labels.
    constexpr std::array<std::pair<long,long>,8> way{{{0,-40},{30,-30},{40,0},{30,30},{0,40},{-30,30},{-40,0},{-30,-30}}};
    for(unsigned i=0;i<8;++i){
        d.in.now+=1000;d.Step(false);d.Open();const auto o=d.Step(true,way[i].first,way[i].second);
        const auto at=wheel::LabelAt(i,"");
        Check(o.open&&o.hover==i+1&&(at.x>10)==(way[i].first>0)&&(at.y<-10)==(way[i].second<0),"mouse and label point the same way");
        const auto out=d.Step(false);Check(out.speak==i+1&&!out.open&&!d.Step(false).speak,"released once");
    }
    d.Open();d.Step(true,0,-40);Check(!d.Step(false).speak,"no second line within the gap");
    d.in.now+=1000;d.Step(false);
    d.Open();d.Step(true,4000,0);auto o=d.Step(true,-150,0);Check(o.hover==7&&o.x==-50,"the pointer stays on the wheel");d.Step(false);
    const auto ends=[&](auto change,const char* what){
        d=Drive{};d.Open();d.Step(true,0,-40);const auto keep=d.in;change();
        const auto out=d.Step(true);Check(!out.open&&!out.speak,what);
        d.in.usable=keep.usable;d.in.cancel=false;d.in.character=keep.character;
        for(unsigned i=0;i<30;++i)Check(!d.Step(true).open,"a held key does not open it again");
        Check(!d.Step(false).speak,what);d.Open();
    };
    ends([&]{d.in.usable=false;},"menu, pause or other window");ends([&]{d.in.cancel=true;},"Escape");
    ends([&]{d.in.character=4;},"another character");ends([&]{d.in.now+=400;},"a pause without frames");
    ends([&]{d.in.character=12;},"no player");
    d=Drive{};d.in.visible=false;d.Open();d.Step(true,0,-40);Check(!d.Step(false).speak,"nothing is said while the wheel cannot be seen");
}
inline void Mouse(){
    RAWINPUT m{};m.header.dwType=RIM_TYPEMOUSE;m.data.mouse.lLastX=9;m.data.mouse.lLastY=-4;
    gi::Take(gi::wheel);gi::steeringUntil=0;
    Check(!gi::Steer(m,1000)&&!gi::Take(gi::wheel).moves,"the camera keeps the mouse");
    gi::steeringUntil=1100;Check(gi::Steer(m,1000)&&gi::Steer(m,1099),"the open wheel takes it");
    const auto t=gi::Take(gi::wheel);Check(t.x==18&&t.y==-8&&t.moves==2,"whole movement");
    Check(!gi::Steer(m,1100),"the camera gets it back by itself");
    m.data.mouse.usButtonFlags=RI_MOUSE_LEFT_BUTTON_UP;Check(!gi::Steer(m,1000),"a button always reaches the game");
    m.data.mouse.usButtonFlags=0;m.data.mouse.usFlags=MOUSE_MOVE_ABSOLUTE;Check(!gi::Steer(m,1000),"a screen position is not a movement");
    m.header.dwType=RIM_TYPEKEYBOARD;Check(!gi::Steer(m,1000),"keys always reach the game");
    gi::steeringUntil=0;
}
inline void Wire(){
    const auto now=GetTickCount64();
    wire::Packet p{};p.link={41,94,5,6,now,true,true,true};p.serial=8;p.age=12;
    for(const auto& l:lines::Lines){
        p.event={wire::Kind::Line,lines::Mode,l.event,l.take};
        wire::Packet q{};
        Check(wire::Decode(wire::Encode(p),q)&&q.event.kind==wire::Kind::Line&&q.event.cue==l.event&&q.event.joint==l.take,"encounter message");
    }
    const auto refused=[&](auto change,const char* what){
        auto bad=p;change(bad.event);wire::Packet q{};Check(!wire::Decode(wire::Encode(bad),q)&&!hideout::Valid(bad.event),what);
    };
    refused([](auto& e){++e.joint;},"unknown clip");refused([](auto& e){++e.cue;},"clip of another event");
    refused([](auto& e){e.mode=2;},"another mode");refused([](auto& e){e.spawner=3;},"no enemy");
    refused([](auto& e){e.point[0]=1;},"no place");refused([](auto& e){e.kind=wire::Kind::Effort;},"not an effort");
    standalone::player_shots::HideoutGroundScope host{};
    host.context.link=p.link;host.context.scene=native_join::Scene::Hub;host.context.place={0x39ac2,0x125bb,0};
    host.context.rules=172;host.context.localLook=8;host.context.remoteLook=9;host.context.peerIncarnation=22;host.incarnation=21;
    host.bodies.local={1,2,3};host.bodies.remote={4,5,6};host.bodyAt=now;
    auto guest=host;guest.context.link.host=false;std::swap(guest.context.localLook,guest.context.remoteLook);
    std::swap(guest.incarnation,guest.context.peerIncarnation);std::swap(guest.bodies.local,guest.bodies.remote);
    Check(host.Ready(now)&&guest.Ready(now),"both in the hideout");
    const auto payload=hideout::Encode(p,true);
    std::array<std::uint8_t,hideout::Bytes> packet{};std::copy(payload.begin(),payload.end(),packet.begin());
    const auto sent=hideout::Authenticate(payload,host,true);
    const auto verify=[&](standalone::r15_audio::Span data,standalone::r15_audio::Span){return std::equal(data.begin(),data.end(),sent.begin(),sent.end());};
    wire::Packet q{};
    Check(hideout::Open(packet,guest,now,verify,q)&&q.event.kind==wire::Kind::Line&&q.event.joint==p.event.joint,"hideout message");
    packet[5]=2;Check(!hideout::Open(packet,guest,now,[](auto,auto){return true;},q),"a clip is never taken for a footstep");
}
struct Screen {
    bool available=true,key{},cancel{},playing=true,paused{},window=true,page{},other{},root{},loaded=true,shown{},fails{},stuck{};
    unsigned scene=1,character=3,life=1,roots{},cursors{},calls{},faults{},layouts{},said{};
    wheel::Id steer{},now=1000;long dy{};wheel::Block block{};
    bool Available()const{return available;}bool Key()const{return key;}bool Cancel()const{return cancel;}
    unsigned Scene()const{return scene;}bool Playing()const{return playing;}bool Paused()const{return paused;}
    bool Window()const{return window;}bool PageOpen()const{return page;}bool OtherWheel()const{return other;}
    unsigned Character()const{return character;}
    void Mouse(bool,long& x,long& y){x=0;y=std::exchange(dy,0);}
    void Steer(wheel::Id until){steer=until;}
    wheel::Id Root(){++calls;if(fails)RaiseException(0xe0000001,0,0,nullptr);return root?life:0;}
    bool Loaded(){++calls;return loaded;}
    void SpawnRoot(){++calls;++roots;}
    void SpawnCursor(){++calls;++cursors;}
    void Show(){++calls;shown=true;}
    bool Hide(){++calls;if(!stuck)shown=false;return !shown;}
    void Layout(unsigned){++calls;++layouts;}
    void Mark(unsigned,unsigned){++calls;}void Aim(float,float){++calls;}
    bool Visible(){++calls;return shown;}
    void Fault(){++faults;available=false;}
    void Opened(){}void Refused(wheel::Block why){block=why;}
    bool Speak(const lines::Line& l,unsigned slot,wheel::Id){Check(l.character==character&&l.slot+1u==slot,"the chosen line");++said;return true;}
};
struct Play {
    Screen w;wheel::Frame<Screen> frame;bool held{};
    void Step(bool key,wheel::Id ms=16){w.key=key;frame.Step(w,w.now+=ms,held);}
    void Open(){Step(false);for(unsigned i=0;i<18;++i)Step(true);w.dy=-40;Step(true);Step(true);}
};
inline void Frames(){
    {
        Play p;p.Open();Check(p.w.roots==1&&!p.w.shown,"one request while the menu loads");
        p.w.root=true;p.Step(true);Check(p.w.shown&&p.w.steer==p.w.now+100&&p.w.cursors==1&&p.w.layouts==1,"shown once it is there");
        p.Step(true);p.Step(false);Check(p.w.said==1&&!p.w.shown&&!p.w.steer,"spoken and gone");
        for(unsigned i=0;i<10;++i){p.w.now+=1000;p.Open();Check(p.w.shown,"open again");p.Step(false);}
        Check(p.w.roots==1&&p.w.cursors==1&&p.w.said==11,"the menu and its cursor are used again");
        p.w.life=2;p.w.now+=1000;p.Open();p.Step(false);Check(p.w.cursors==2,"a new menu gets its own cursor");
    }
    {
        Play p;p.Open();p.Step(false);Check(!p.w.shown&&p.w.roots==1,"let go before it loaded");
        p.w.root=p.w.shown=true;p.Step(false);Check(!p.w.shown,"a late menu is hidden");
        const auto calls=p.w.calls;for(unsigned i=0;i<50;++i)p.Step(false);Check(p.w.calls==calls,"no game call while the key is up");
    }
    const auto interrupted=[&](auto change,auto back,bool touches,wheel::Block why,const char* what){
        Play p;p.w.root=true;p.Open();Check(p.w.shown,"shown before");
        const auto calls=p.w.calls;change(p);p.Step(true);
        Check(!p.w.steer&&p.w.block==why&&(touches?!p.w.shown:p.w.calls==calls),what);
        p.Step(false);Check(!p.w.said&&(touches||p.w.calls==calls),what);
        back(p);p.Step(false);Check(!p.w.shown&&!p.w.said,"hidden after it");
        change(p);p.Open();Check(!p.w.shown&&!p.w.steer,"cannot open");
    };
    interrupted([](Play& p){p.w.paused=true;},[](Play& p){p.w.paused=false;},false,wheel::Block::Paused,"pause");
    interrupted([](Play& p){p.w.playing=false;},[](Play& p){p.w.playing=true;},false,wheel::Block::Scene,"load or menu");
    interrupted([](Play& p){p.held=true;},[](Play& p){p.held=false;},false,wheel::Block::Held,"held script");
    interrupted([](Play& p){p.w.page=true;},[](Play& p){p.w.page=false;},true,wheel::Block::Page,"results, box or text field");
    interrupted([](Play& p){p.w.window=false;},[](Play& p){p.w.window=true;},true,wheel::Block::Window,"another window");
    interrupted([](Play& p){p.w.other=true;},[](Play& p){p.w.other=false;},true,wheel::Block::OtherWheel,"the separate wheel");
    {
        Play p;p.w.root=true;p.Open();p.w.scene=2;p.Step(false);Check(!p.w.said&&!p.w.shown,"another place ends the choice");
    }
    {
        Play p;p.w.root=true;p.Open();p.w.fails=true;p.Step(true);
        Check(p.w.faults>=1&&!p.w.available&&!p.w.steer,"a fault turns it off");
        for(unsigned i=0;i<3;++i)p.Step(true);
        p.w.fails=false;p.Step(true);Check(!p.w.shown,"hidden as soon as the menu answers again");
        const auto calls=p.w.calls;for(unsigned i=0;i<20;++i)p.Step(true);
        Check(!p.w.said&&p.w.calls==calls&&!p.w.steer,"nothing more after a fault");
    }
    // Closing meets a menu that cannot be found, does not obey, or faults: once, for a while, or for good.
    for(unsigned kind=0;kind<3;++kind)for(unsigned updates:{1u,2u,4u,1000u})for(bool paused:{false,true}){
        Play p;p.w.root=true;p.Open();Check(p.w.shown,"shown before closing");
        const auto broken=[&](bool on){if(kind==0)p.w.root=!on;else if(kind==1)p.w.stuck=on;else p.w.fails=on;};
        if(paused){p.w.paused=true;p.Step(true);p.Step(false);p.w.paused=false;}
        broken(true);for(unsigned i=0;i<updates;++i)p.Step(false);Check(p.w.shown,"still there");
        const auto calls=p.w.calls;
        if(updates==1000){for(unsigned i=0;i<50;++i)p.Step(false);Check(p.w.calls==calls,"the tries end");continue;}
        broken(false);p.Step(false);Check(!p.w.shown,"hidden on the next good update");
        const auto after=p.w.calls;for(unsigned i=0;i<50;++i)p.Step(false);Check(p.w.calls==after,"and then left alone");
        if(kind==2)continue;
        p.w.now+=1000;p.Open();Check(p.w.shown&&p.w.cursors==1,"opens again with the same menu");p.Step(false);Check(!p.w.shown,"and closes");
    }
    {
        // Opened again while an old one still waits to be hidden.
        Play p;p.w.root=true;p.Open();p.w.stuck=true;p.Step(false);p.w.now+=1000;p.Open();p.w.stuck=false;
        Check(p.w.shown,"open");p.Step(false);Check(!p.w.shown,"closed");
    }
    {
        // The drawing fails, hiding still works.
        Play p;p.w.root=true;p.Open();p.w.available=false;p.Step(true);Check(!p.w.shown&&!p.w.steer,"hidden when it turns off");
    }
}
struct Seen {bool answered{},on{},fault{};};
inline Seen Look(std::uintptr_t widget){
    Seen s;
    __try{s.answered=wheel::native::Visibility(widget,s.on);}__except(EXCEPTION_EXECUTE_HANDLER){s.fault=true;}
    return s;
}
inline void Query(){
    static bool answer;static bool throws;
    using Fn=bool(__fastcall*)(std::uintptr_t);
    static const Fn query=[](std::uintptr_t){if(throws)RaiseException(0xe0000001,0,0,nullptr);return answer;};
    std::array<std::uintptr_t,0x300/8> table{};table[0x2f0/8]=reinterpret_cast<std::uintptr_t>(query);
    std::uintptr_t widget=reinterpret_cast<std::uintptr_t>(table.data());
    const auto at=reinterpret_cast<std::uintptr_t>(&widget);
    throws=false;answer=true;auto s=Look(at);Check(s.answered&&s.on&&!s.fault,"visible");
    answer=false;s=Look(at);Check(s.answered&&!s.on&&!s.fault,"hidden");
    s=Look(0);Check(!s.answered&&!s.fault,"a missing menu is no fault");
    throws=true;s=Look(at);Check(s.fault&&!s.answered,"a fault in the game's answer is not swallowed");
}
inline void Optional(){
    namespace pm=standalone::pin_match;
    static unsigned failures;failures=0;
    const auto before=pm::startup;
    pm::startup=[](std::uintptr_t,pm::Pin){++failures;return false;};
    Check(!wheel::native::Prepare(1)&&!wheel::native::available&&!failures,"a changed menu function only turns off the wheel");
    Check(!gi::Prepare(1,false,true)&&!failures,"so does a changed input function");
    Check(!gi::Prepare(1,true,true)&&failures==1,"a recorder still reports it");
    pm::startup=before;
}
inline void Run(){
    Table();Choice();Mouse();Frames();Query();Optional();Wire();
    std::cout<<"PASS r836 voice wheel: 12 characters with eight lines, hold and release, mouse kept from the camera, both message forms\n"
        "PASS r837 voice wheel closes for pauses, loads, open pages and faults, uses its menu again and never stops the co-op start\n";
}
}
