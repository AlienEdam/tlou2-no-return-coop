#pragma once
#include "../src/hunted_adapter.hpp"
#include "../src/coop_pause.hpp"

namespace coop_time_tests {
namespace hp=standalone::hunted_prep;
namespace menu=standalone::coop_pause;
using Id=hp::Id;
using Packet=std::vector<std::uint8_t>;
constexpr hp::Room room{33,44,55,1,1};
struct Pair {
    hp::Channel h,g;
    nr_enemy::Signer& auth;
    Id now=100;
    explicit Pair(nr_enemy::Signer& signer):auth(signer){Route(true);Begin();}
    void Route(bool connected){
        h.Route(room,true,true,connected);g.Route(room,false,true,connected);
    }
    void Begin(){
        h.Frame(true,20000,20000,0,0,now);g.Frame(true,20000,20000,0,0,now);
    }
    hp::Link Link(bool host)const{return {33,44,1,1,now,true,host,true};}
    Packet Send(bool host){
        Packet p;
        (host?h:g).SendDue(Link(host),now,[&](hp::Bytes b){return auth.Mac(b);},
            [&](hp::Bytes b){p.assign(b.begin(),b.end());return true;});
        return p;
    }
    bool Receive(bool host,const Packet& p){
        return (host?h:g).Receive(p,Link(host),now,[&](hp::Bytes b,hp::Bytes mac){
            const auto expected=auth.Mac(b);return std::equal(expected.begin(),expected.end(),mac.begin(),mac.end());
        });
    }
    void Exchange(){
        for(unsigned i=0;i<4;++i){
            for(bool host:{false,true}){
                auto p=Send(host);if(!p.empty())Check(Receive(!host,p),"signed preparation exchange");
            }
            h.Frame(false,0,0,0,-1,now);g.Frame(false,0,0,0,-1,now);
        }
    }
};
inline void Schedules(nr_enemy::Signer& signer){
    // Independent reference. Integrate wall slices classified by the last
    // delivered physical level. No calls to Times::Advance or the VM adapter.
    constexpr unsigned slots=4;
    for(unsigned bits=0;bits<(1u<<(slots*4));++bits){
        Pair p(signer);p.Exchange();
        bool remote=false,hold=false;unsigned spent=0;
        Packet previous;
        hp::Times expected{20000,20000};
        for(unsigned i=0;i<slots;++i){
            const auto mask=bits>>(i*4);
            const bool local=(mask&1)!=0,other=(mask&2)!=0;
            p.now+=250;
            if(hold)spent+=250;
            p.g.Frame(false,0,0,250,other,p.now);
            auto claim=p.Send(false);
            if(!claim.empty()&&(mask&4)){
                Check(p.Receive(true,claim)&&!p.Receive(true,claim),"accept once including renewals");
                if(!previous.empty())Check(!p.Receive(true,previous),"delayed older edge refused");
                previous=claim;remote=other;
            }
            const auto host=p.h.Frame(false,0,0,250,local,p.now);
            hold=local||remote;
            const auto bucket=[](unsigned ms){return (ms+999)/1000;};
            const unsigned main=20000-250*(i+1)+spent,extra=20000-spent;
            if(hold!=expected.held||bucket(main)!=bucket(expected.hunt)||bucket(extra)!=bucket(expected.allowance))
                expected={main,extra,hold,false};
            Check(host.controlled&&host.times==hp::Times{20000-250*(i+1)+spent,20000-spent,hold,false},
                  "two independent time budgets under loss");
            auto packet=p.Send(true);
            if(!packet.empty()&&(mask&8)){
                Check(p.Receive(false,packet)&&!p.Receive(false,packet),"ordered authoritative snapshot");
                Check(p.g.Frame(false,0,0,0,other,p.now).times==expected,"mirror both clocks together");
            }
        }
        // Reliable tail after every combination of lost state and receipt.
        for(unsigned i=0;i<10;++i){p.now+=125;p.Exchange();}
        const auto final=p.h.Frame(false,0,0,0,-1,p.now);
        expected.held=(bits>>12&3)!=0;
        if(expected.held!=hold)expected={19000+spent,20000-spent,expected.held,false};
        Check(final.times.held==expected.held&&p.g.Frame(false,0,0,0,-1,p.now).times==expected,
              "both clock values converge after loss");
    }
    std::puts("PASS r764 65536 four-slot backpack and bidirectional loss schedules, duplicates, reordering and recovery");
}
inline void Boundaries(nr_enemy::Signer& signer){
    Pair p(signer);p.Exchange();
    Check(p.Send(true).empty()&&p.Send(false).empty(),"quiet after ack");
    auto tick=[&](unsigned delay){
        p.now+=delay;p.g.Frame(false,0,0,0,-1,p.now);return p.h.Frame(false,0,0,0,-1,p.now);
    };
    tick(999);Check(p.Send(true).empty()&&p.Send(false).empty(),"no early keepalive");
    tick(1);Check(!p.Send(true).empty()&&!p.Send(false).empty(),"one second refresh");
    p.g.Edge(true,p.now);auto open=p.Send(false);Check(!open.empty(),"immediate guest edge");
    auto bad=open;bad.back()^=1;
    Check(!p.Receive(true,bad)&&!p.Receive(false,open),"bad authentication and reflection");
    tick(124);Check(p.Send(false).empty(),"no early retry");tick(1);
    Check(p.Receive(true,p.Send(false))&&tick(0).times.held,"125 ms repeat");
    auto old=p.Send(true);Check(p.Receive(false,old),"guest sees pause");
    Check(tick(2499).times.held&&!p.Receive(true,open)&&!tick(1).times.held,"expiry not extended by duplicate");
    Check(p.g.Frame(false,0,0,60000,-1,p.now).times==hp::Times{20000,20000,true,false},
          "host silence cannot spend guest time or clear its hold");
    p.Exchange();Check(tick(0).times.held,"fresh reconnect renews still open");
    p.Route(false);Check(!tick(0).times.held&&p.Send(false).empty(),"disconnect removes guest influence");
    p.Route(true);p.Exchange();Check(tick(0).times.held,"same room recovers");
    p.g.Edge(false,p.now);p.Exchange();Check(!tick(0).times.held,"last close");
    p.h.Edge(true,p.now);Check(tick(0).times.held,"host only");
    Check(p.h.Frame(false,0,0,20500,1,p.now).times==hp::Times{19500,0,false,false},"exhaust allowance, carry excess");
    Check(p.h.Frame(false,0,0,19500,1,p.now).times.done,"host timer ends once");
    auto terminal=p.Send(true);Check(!terminal.empty(),"send terminal snapshot");
    p.now+=125;auto retry=p.Send(true);
    Check(p.Receive(false,retry)&&p.g.Frame(false,0,0,0,-1,p.now).times.done,"lost terminal retried");
    Check(!p.Receive(false,terminal)&&!p.g.Frame(false,0,0,0,-1,p.now).controlled,"terminal cannot replay");
    p.h.End();p.g.End();p.Begin();
    Check(!p.Receive(false,old)&&!p.Receive(true,open),"new period rejects old snapshots and claims");
    p.Exchange();
    p.h.Route({33,44,56,1,1},true,true,true);
    Check(!p.h.Frame(false,0,0,0,1,p.now).controlled&&!p.Receive(true,open),"different map retires timer");
    p.g.Route({},false,false,false);Check(!p.g.Frame(true,20000,20000,0,1,p.now).controlled,"stock solo and unnegotiated");
    // If the guest enters the next preparation first, the old host still
    // has a terminal message awaiting delivery. Never relabel that message.
    Pair early(signer);early.Exchange();
    early.h.Frame(false,0,0,20000,0,early.now);
    early.g.End();early.g.Frame(true,20000,20000,0,1,early.now);
    const auto next=early.Send(false);
    Check(!next.empty()&&!early.Receive(true,next),"new introduction cannot retarget the old host result");
    const auto prior=early.Send(true);
    Check(!prior.empty()&&!early.Receive(false,prior),"old host cannot release the new guest");
    early.h.End();early.h.Frame(true,20000,20000,0,0,early.now);
    early.now+=125;early.Exchange();
    Check(early.g.Frame(false,0,0,0,-1,early.now).times==hp::Times{20000,20000,true,false},
          "staggered restart keeps both new clocks");
    hp::ScriptClock adapter;
    hp::Channel c;c.Route(room,true,true,true);
    Check(adapter.Frame(c,true,2,1,10,0,100)==1&&adapter.fields[0]==1,"retail first debit");
    Check(adapter.Frame(c,false,0,0,10,1,101)==1&&adapter.fields[2]&&adapter.fields[1]==1,"switch without elapsed game time");
    Check(adapter.Frame(c,false,0,0,11,1,1101)==1&&!adapter.fields[2]&&!adapter.fields[1],"separate finite allowance");
    Check(adapter.Frame(c,false,0,0,13,0,3101)==2&&adapter.fields[0]==UINT32_MAX,"retail terminal sentinel");
    Check(!adapter.Frame(c,false,0,0,14,0,4101),"terminal released exactly once");
    std::puts("PASS r764 retry, receipt, silence, disconnect, reconnect, terminal, expiry, script debit and scope boundaries");
}
inline void Reconnect(nr_enemy::Signer& signer){
    // All three-slot physical states, link edges and optional encounter cuts.
    // Replaying any pre-cut datagram must not select the new preparation.
    for(unsigned bits=0;bits<512;++bits)for(unsigned cut=0;cut<=3;++cut){
        Pair p(signer);p.Exchange();
        bool held=false;unsigned main=20000,extra=20000;
        for(unsigned j=0;j<3;++j){
            const auto s=bits>>(3*j);
            const bool up=(s&4)!=0,host=(s&1)!=0,guest=(s&2)!=0;
            p.now+=125;
            if(held)extra-=125;else main-=125;
            p.h.Frame(false,0,0,125,host,p.now);p.g.Frame(false,0,0,125,guest,p.now);
            p.Route(up);
            if(j==cut){
                const auto late=p.Send(false),old=p.Send(true);
                p.h.End();p.g.End();p.Route(true);p.Begin();main=extra=20000;
                Check(!p.Receive(true,late)&&!p.Receive(false,old),"old packets cannot cross an encounter cut");
                p.Route(up);
            }
            p.h.Frame(false,0,0,0,host,p.now);p.g.Frame(false,0,0,0,guest,p.now);
            p.Exchange();held=host||(up&&guest);
            const auto v=p.h.Frame(false,0,0,0,host,p.now);
            Check(v.times==hp::Times{main,extra,held,false},"disconnect, return and end against independent budgets");
            if(up)Check(p.g.Frame(false,0,0,0,guest,p.now).times.held==held,"return sends current open state");
        }
    }
    std::puts("PASS r764 2048 three-slot reconnect and encounter-end schedules");
}
inline void Capability(){
    namespace ej=encounter_join;
    ej::Session host(ej::Role::Host,1),guest(ej::Role::Join,2);
    ej::BoardState board{true,{},6};auto fresh=[&]{return board;};auto sink=[](const auto&){};
    ej::Message intro{};intro.sender=1;intro.receiver=2;intro.index=6;
    guest.Receive(intro,1,nullptr,fresh,sink);host.AdvertisePreparation(true);
    host.BeginStart(0,false,board,2);
    for(bool allowed:{false,true,false}){
        guest.AdvertisePreparation(allowed);
        bool tested=false;
        guest.Tick(3,true,board,nullptr,[&](const ej::Message& msg){
            if(msg.type!=ej::Type::Hello)return;
            ej::Message parsed;
            Check(ej::Decode(ej::Encode(msg),parsed),"compatible Hello");
            host.Receive(parsed,4,nullptr,fresh,sink);tested=true;
            Check(host.PeerBoard().encounters==6&&host.SupportsPreparation()==allowed,"board count and matching capability");
            parsed.index=0;host.Receive(parsed,5,nullptr,fresh,sink);
            Check(host.SupportsPreparation()==allowed,"board-less refresh cannot change a boot's choice");
        });
        Check(tested,"send changed Hello");
    }
    std::puts("PASS r764 preparation requires compatible peers and keeps the original board count");
}
inline void Authority(nr_enemy::Signer& signer){
    // All paths through five delivery slots. The oracle is derived from the
    // physical interval [1,2) and 3+1 seconds, independent of packet contents.
    constexpr hp::Times expected[]={{3000,1000},{2000,1000,true},{2000,0},{1000,0},{0,0,false,true}};
    for(unsigned entry=0;entry<4;++entry)for(unsigned bits=0;bits<1024;++bits){
        Pair p(signer);
        hp::ScriptClock h,g;
        p.h.Route(room,true,true,!(entry&1));p.g.Route(room,false,true,!(entry&2));
        Check(h.Frame(p.h,true,3,1,0,0,p.now)==1&&g.Frame(p.g,true,3,1,0,0,p.now)==3,
              "missing presence still starts both actions, guest waits");
        p.now+=25;p.Route(true);
        const auto request=p.Send(false);
        Check(p.Receive(true,request),"first contact after preparation starts");
        Packet late;
        int delayed=-1,seen=-1;
        bool done=false;
        for(int i=0;i<6&&!done;++i){
            if(i){p.now+=1000;if(i<=4)h.Frame(p.h,false,0,0,float(i),i==1,p.now);}
            if(i==4)p.h.End();
            auto msg=p.Send(true);
            Check(!msg.empty(),"resend newest full state through loss and End");
            const unsigned delivery=i==5?1:(bits>>(2*i))&3;
            const int slot=(std::min)(i,4);
            const auto deliver=[&](const Packet& packet,int sample){
                const bool fresh=sample>seen;
                Check(p.Receive(false,packet)==fresh,"late old revisions never supersede newer ones");
                if(fresh)seen=sample;
            };
            if(delivery==1||delivery==3)deliver(msg,slot);
            if((delivery==3||i==5)&&delayed>=0){deliver(late,delayed);delayed=-1;}
            if(delivery==2){late=msg;delayed=slot;}
            // Disconnected and wildly faster guest clocks must produce the
            // same result as losing the update without any game-time change.
            if(i&1)p.g.Route(room,false,true,false);
            unsigned status=g.Frame(p.g,false,0,0,i&1?5000.f:0.f,0,p.now);
            p.g.Route(room,false,true,true);
            if(seen<0){Check(status==3,"no guest debit before host agreement");continue;}
            const auto& state=expected[seen];
            const auto& f=g.fields;
            Check(f[0]==(state.done?UINT32_MAX:state.hunt/1000-1)&&f[1]==state.allowance/1000&&
                  f[2]==Id(state.held)&&std::bit_cast<float>(unsigned(f[3]))==float(state.hunt)/1000&&
                  std::bit_cast<float>(unsigned(f[4]))==float(state.allowance)/1000,
                  "manager and both HUD arguments follow last delivered physical interval");
            done=state.done;
            Check((status==2)==done,"only delivered host completion releases the guest");
            if(!done)Check(g.Frame(p.g,false,0,0,9999.f,0,p.now)==3,"no extra guest write on local time");
        }
        Check(done,"reliable tail releases both actions");
        p.g.End();
        Check(p.Receive(true,p.Send(false)),"ack after completion");
        p.now+=2000;Check(p.Send(true).empty(),"terminal acknowledgement stops retries");
    }
    // A later transmission serial cannot authorize an older or rewritten revision.
    Pair q(signer);q.Exchange();
    q.h.Frame(false,0,0,1000,0,q.now);
    const auto first=q.Send(true);
    Check(q.Receive(false,first),"first debit accepted");
    hp::Packet packet;
    Check(hp::Decode(hp::Bytes(first).first(hp::BodyBytes),packet),"read signed sample");
    auto resend=[&](){
        ++packet.serial;
        auto bytes=hp::Encode(packet);const auto mac=signer.Mac(bytes);
        bytes.insert(bytes.end(),mac.begin(),mac.end());return q.Receive(false,bytes);
    };
    packet.times.hunt=100;
    Check(!resend(),"one revision cannot change its values");
    --packet.revision;Check(!resend(),"later serial with older revision");
    std::puts("PASS r764 4096 missed starts, delayed states, reordered retries and terminal receipts against host budgets");
}
inline void RoomReadings(nr_enemy::Signer& signer){
    // Independently choose present, missing task, unreadable scene or a new
    // map for each seat at every second. The host bag is open only on [1,2).
    // Expected seconds come from that physical interval, not the wire or the
    // production timer. A changed room retires that action permanently.
    constexpr hp::Times clock[]={{3000,1000},{2000,1000,true},{2000,0},{1000,0},{0,0,false,true}};
    for(unsigned bits=0;bits<65536;++bits){
        Pair p(signer);
        p.h.Frame(true,3000,1000,0,0,p.now);p.g.Frame(true,3000,1000,0,0,p.now);
        p.Exchange();
        bool host=true,guest=true,reapply=false,finished=false;
        unsigned accepted=0,shown=0;
        for(unsigned i=1;i<=5;++i){
            // A final reliable poll must deliver any outstanding completion,
            // including one that the host sent before its script returned.
            p.now+=i==5?125:1000;
            const unsigned faults=i==5?0:bits>>(4*(i-1));
            const auto observe=[](hp::Channel& c,bool owner,unsigned kind,bool& active){
                auto seen=room;
                if(kind==1)seen.map=0;
                if(kind==3){++seen.map;active=false;}
                c.Route(seen,owner,true,kind!=1,kind==2?hp::Reading::Missing:hp::Reading::Present);
                return active&&kind==0;
            };
            const bool send=observe(p.h,true,faults&3,host);
            const bool receive=observe(p.g,false,(faults>>2)&3,guest);
            if(i<5){
                const auto v=p.h.Frame(false,0,0,1000,i==1,p.now);
                Check(v.controlled==host&&(!host||(v.publish&&v.times==clock[i])),
                      "host spends each physical interval once, until a confirmed cut");
                if(i==4)p.h.End();
            }
            auto update=p.Send(true);
            Check((!update.empty())==(send&&!finished),"only a known room sends, including after End");
            if(!update.empty()){
                Check(p.Receive(false,update)==receive,"unknown or replaced guest refuses host state");
                if(receive)accepted=(std::min)(i,4u);
            }
            if(!finished){
                const auto v=p.g.Frame(false,0,0,60000,0,p.now);
                Check(v.controlled==guest,"a gap preserves guest ownership, a new room retires it");
                Check(v.publish==(receive&&(accepted!=shown||reapply)),"first restored poll reapplies latest accepted revision");
                if(receive){
                    Check(v.times==clock[accepted],"guest follows delivered physical interval only");
                    shown=accepted;finished=shown==4;
                    if(finished)p.g.End();
                }
                reapply=!receive;
            }
            auto ack=p.Send(false);
            if(!receive)Check(ack.empty(),"no traffic from unknown or changed guest");
            if(!ack.empty())Check(p.Receive(true,ack)==send,"no claim or receipt crosses a gap or cut");
        }
        Check(finished==(host&&guest),"reliable tail completes every surviving action and no retired one");
        p.now+=1000;
        Check(p.Send(true).empty()==(!host||finished),"only a live unacknowledged host retries");
    }
    std::puts("PASS r764 65536 paired room schedules against physical intervals, delivery order and confirmed changes");
}
inline void RoomBoundaries(nr_enemy::Signer& signer){
    const hp::Room missing{33,44,0,1,1};
    for(unsigned seats=1;seats<=3;++seats)for(unsigned at:{0u,5000u,20000u}){
        Pair p(signer);
        hp::ScriptClock h,g;
        unsigned ended=0;
        for(unsigned t=0;t<=20500&&!ended;t+=25){
            p.now=100+t;
            const bool a=t==at&&(seats&1),b=t==at&&(seats&2);
            p.h.Route(a?missing:room,true,true,!a);p.g.Route(b?missing:room,false,true,!b);
            const unsigned host=t>20000?3:h.Frame(p.h,t==0,20,20,float(t)/1000,0,p.now);
            Check(host&&((host==2)==(t==20000)),"20 second host never returns to stock or debits twice");
            if(host==2)p.h.End();
            if(!t)Check(g.Frame(p.g,true,20,20,0,0,p.now)==3,"guest starts even with no local task");
            auto u=p.Send(true);
            if(!u.empty())Check(p.Receive(false,u)==!b,"review case state delivery");
            auto receipt=p.Send(false);
            if(!receipt.empty())Check(p.Receive(true,receipt)==!a,"review case receipt delivery");
            const unsigned guest=g.Frame(p.g,false,0,0,9999.f,0,p.now);
            Check(guest&&(!b||guest==3),"missing room waits without a guest clock decision");
            if(guest==2)ended=t;
            if(t==5025&&(seats&2)&&at==5000)Check(guest==1,"apply cached state immediately, even between retries");
        }
        Check(ended==(at==20000?(seats==2?20125u:20025u):20000u),"first accepted terminal completes the guest");
    }
    for(bool ackFirst:{false,true}){
        Pair p(signer);p.Exchange();
        p.h.Frame(false,0,0,20000,0,p.now);p.h.End();
        Check(p.Receive(false,p.Send(true)),"completion accepted before script poll");
        if(ackFirst)Check(p.Receive(true,p.Send(false)),"terminal receipt before gap");
        p.g.Route(missing,false,false,false);
        Check(!p.g.Frame(false,0,0,0,0,p.now).publish&&p.Send(false).empty(),"hold pending terminal and receipt");
        p.now+=5000;p.Route(true);
        const auto v=p.g.Frame(false,0,0,0,0,p.now);
        Check(v.publish&&v.times.done,"restore completion even after host stopped retrying");
        p.g.End();
        if(!ackFirst)Check(p.Receive(true,p.Send(false)),"pending terminal receipt survives gap and End");
        Check(p.Send(true).empty(),"acknowledged completion remains quiet");
    }
    Pair lease(signer);lease.Exchange();
    lease.g.Edge(true,lease.now);lease.Exchange();
    lease.h.Route(missing,true,false,false);
    lease.now+=2499;
    Check(lease.h.Frame(false,0,0,2499,0,lease.now).times==hp::Times{20000,17501,true,false},
          "missing task does not release the guest bag early");
    ++lease.now;
    Check(!lease.h.Frame(false,0,0,1,0,lease.now).times.held,"missing task does not extend a silent claim");
    for(bool host:{false,true})for(unsigned change=0;change<7;++change){
        Pair p(signer);p.Exchange();
        p.now+=1000;
        p.h.Frame(false,0,0,1000,1,p.now);p.g.Frame(false,0,0,0,1,p.now);
        const auto prior=p.Send(!host);
        auto& c=host?p.h:p.g;
        c.Route(missing,host,false,false);
        auto next=missing;
        if(change==0)++next.host;
        if(change==1)++next.guest;
        if(change==2)++next.start;
        if(change==3)++next.encounter;
        if(change==4)next.map=56;
        c.Route(next,change==5?!host:host,true,true,change==6?hp::Reading::Left:hp::Reading::Missing);
        p.Route(true);
        Check(!prior.empty()&&!p.Receive(host,prior)&&!c.Frame(false,0,0,0,0,p.now).controlled,
              "known change during an incomplete reading retires the old preparation");
        p.Begin();
        Check(!p.Receive(host,prior),"old addressed message cannot cross a new Begin in the same room");
        p.Exchange();
    }
    std::puts("PASS r764 20 second review gaps, missing Begin, pending and acknowledged completion, claim expiry and room cuts");
}
inline void Menu(){
    using namespace menu;
    using native_join::menu::Container;
    using native_join::menu::Sid;
    Id key=Sid("name"),nodesKey=native_join::menu::NodesKey;
    Id label1=reinterpret_cast<Id>("buttonResume"),label2=reinterpret_cast<Id>("buttonOptions");
    std::uint8_t text=4,array=5,object=6,types[]={6,6};
    Container first{6,{},1,&label1,&text,&key},second{6,{},1,&label2,&text,&key};
    Id items[]={reinterpret_cast<Id>(&first),reinterpret_cast<Id>(&second)};
    Container nodes{5,{},2,items,types,{}};
    Id base=reinterpret_cast<Id>(&nodes);
    Container root{6,{},1,&base,&array,&nodesKey};
    Id addr=reinterpret_cast<Id>(&root);Container doc{5,{},1,&addr,&object,{}};
    Page page{};
    Check(!Identify("menu/pause-card",&doc,page)&&Identify("menu/page-pause.widget",&doc,page)&&
          page.top==Sid("canvas.hudRoot.hudMenuStack.menu/page-pause"),"recognize a loaded pause document");
    Catalogue cat;cat.Loaded(&root,page);
    Page other{};Check(Identify("pc/page-pause",&doc,other),"second loaded candidate");
    cat.Loaded(&doc,other);Check(!cat.current.load(),"ambiguous page stays stock");cat.Unloaded(&doc);
    Check(cat.current.load()&&cat.current.load()->name==page.name,"unload resolves ambiguity");
    for(bool live:{true,false})for(unsigned phase=0;phase<4;++phase)for(unsigned mask=0;mask<256;++mask){
        Controller ctl;bool shown=false,prior=false;
        unsigned wave=0,grab=0,downed=800,movie=0,world=0;
        for(unsigned j=0;j<8;++j){
            bool press=(mask&(1u<<j))!=0;
            const bool scriptedHold=phase==3&&j<2;
            auto action=ctl.Step(&page,live,scriptedHold,press,shown?page.top:0,shown);
            auto expected=!live||scriptedHold?Action::Stock:press&&!prior?(shown?Action::Pop:Action::Push):
                shown?Action::Navigate:Action::Stock;
            Check(action==expected,"online page edges through waves, grabs, downed and cinematics");
            if(live&&!scriptedHold&&press&&!prior){
                if(!shown)Check(ctl.Request(&page,page.name,live)==page.path,"resolved push");
                shown=!shown;
                Check(ctl.ResultOf(page.name,shown?page.top:0,shown)==(shown?Action::Navigate:Action::Disable),
                      "stack confirms press");
            }
            prior=press;
            // Model the separate world consumers. Only the pre-existing cinematic
            // hold may stop a co-op frame. Menu ownership never spends a grab or down.
            if(live&&!scriptedHold){
                ++world;
                if(!phase)++wave;
                if(phase==1)grab+=16;
                if(phase==2)downed-=16;
                if(phase==3)movie+=16;
            }
        }
        if(live)Check(world==(phase==3?6u:8u)&&wave==(phase==0?8u:0u)&&grab==(phase==1?128u:0u)&&
            downed==(phase==2?672u:800u)&&movie==(phase==3?96u:0u),"menu preserves independent simulation progress");
    }
    // The stack is the oracle. Each slot independently selects normal,
    // missing, ambiguous or disconnected discovery. A child may cover the
    // page at any slot. Pop can fail, and the first push can arrive late.
    for(unsigned mask=0;mask<4096;++mask)for(unsigned delay=0;delay<4;++delay)for(bool fails:{false,true}){
        Controller c;
        Check(c.Step(&page,true,false,true,0,false)==Action::Push&&
              c.Request(&page,page.name,true)==page.path,"attempt one push");
        Check(c.ResultOf(page.name,delay?0:page.top,!delay)==(delay?Action::Stock:Action::Navigate),
              "missing page leaves both input paths stock");
        bool removed=false;
        for(unsigned i=0;i<4&&!removed;++i){
            const unsigned fault=(mask>>(3*i))&7;
            const bool live=(fault&3)!=3,child=(fault&4)!=0,down=i%2!=0,shown=i>=delay;
            const Page* available=(fault&3)==1?nullptr:(fault&3)==2?&other:&page;
            Check(c.Probe(available,live,down)==&page,"remember requested identity across discovery gaps");
            const auto action=c.Step(available,live,false,down,shown?(child?42:page.top):0,shown);
            const auto expected=!shown?Action::Stock:down&&!child?Action::Pop:Action::Navigate;
            Check(action==expected,"keep controls while visible, never pop a child or suppress a failed push");
            if(expected==Action::Pop){
                removed=!fails;
                Check(c.ResultOf(page.name,fails?page.top:0,fails)==(fails?Action::Navigate:Action::Disable),
                      "failed pop retains navigation and ownership");
            }
        }
        if(!removed){
            Check(c.Step(nullptr,false,false,false,page.top,true)==Action::Navigate&&
                  c.Step(nullptr,false,false,true,page.top,true)==Action::Pop&&
                  c.ResultOf(page.name,0,false)==Action::Disable,"fresh press closes the same page");
        }
        Check(!c.target&&!c.owned&&c.Step(&page,true,false,false,page.top,true)==Action::Stock,
              "unrelated page remains stock");
    }
    Controller c;
    Check(c.Step(&page,true,false,true,0,false)==Action::Push&&
          !c.Request(nullptr,page.name,true)&&!c.Request(&other,page.name,true)&&
          !c.Request(&page,page.name,false)&&!c.target,"failed path lookup cannot claim a page");
    Check(!c.Probe(nullptr,true,true)&&c.Step(&page,true,false,true,0,false)==Action::Stock,
          "held stock input cannot open the newly discovered page");
    Check(c.Request(&page,page.name,true)&&c.ResultOf(page.name,page.top,true)==Action::Navigate&&
          c.Step(&page,true,true,true,page.top,true)==Action::Stock&&
          c.Step(&page,true,false,true,page.top,true)==Action::Navigate&&
          c.Step(&page,true,false,false,0,false)==Action::Stock&&!c.target,"cinematic, release and native Back");
    std::puts("PASS r764 online pause controller, stock fallback, child pages, refusal and external holds");
    std::puts("PASS r764 32768 menu schedules against visible stack, delayed push, failed pop and control gaps");
}
inline void Run(){
    nr_enemy::Signer signer(encounter_join::Digest{});
    Capability();Boundaries(signer);Reconnect(signer);Schedules(signer);Authority(signer);
    RoomReadings(signer);RoomBoundaries(signer);Menu();
}
} // namespace coop_time_tests
