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
            Check(host.controlled&&host.times==hp::Times{20000-250*(i+1)+spent,20000-spent,hold,false},
                  "two independent time budgets under loss");
            auto packet=p.Send(true);
            if(!packet.empty()&&(mask&8)){
                Check(p.Receive(false,packet)&&!p.Receive(false,packet),"ordered authoritative snapshot");
                Check(p.g.Frame(false,0,0,0,other,p.now).times==host.times,"mirror both clocks together");
            }
        }
        // Reliable tail after every combination of lost state and receipt.
        for(unsigned i=0;i<10;++i){p.now+=125;p.Exchange();}
        const auto final=p.h.Frame(false,0,0,0,-1,p.now);
        Check(final.times.held==((bits>>12&3)!=0)&&p.g.Frame(false,0,0,0,-1,p.now).times==final.times,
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
    Check(!p.g.Frame(false,0,0,0,-1,p.now).times.held,"silent host releases pause");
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
        });
        Check(tested,"send changed Hello");
    }
    std::puts("PASS r764 preparation requires compatible peers and keeps the original board count");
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
            auto action=ctl.Step(&page,live,scriptedHold,press,shown?page.top:0,shown,100+j*16);
            auto expected=!live||scriptedHold?Action::Stock:press&&!prior?(shown?Action::Pop:Action::Push):
                shown?Action::Navigate:Action::Disable;
            Check(action==expected,"online page edges through waves, grabs, downed and cinematics");
            if(live&&!scriptedHold&&press&&!prior)shown=!shown;
            prior=press;
            // Model the separate world consumers. Only the pre-existing cinematic
            // hold may stop a co-op frame. Menu ownership never spends a grab or down.
            if(live&&!scriptedHold&&action!=Action::Stock){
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
    Controller c;
    Check(c.Step(&page,true,false,true,0,false,1)==Action::Push&&
          c.Step(&page,true,false,false,42,true,2)==Action::Navigate&&
          c.Step(&page,true,false,true,42,true,3)==Action::Navigate,"do not pop a child page");
    Check(c.Step(&page,true,true,true,page.top,true,4)==Action::Stock&&
          c.Step(&page,true,false,true,page.top,true,5)==Action::Navigate&&
          c.Step(&page,true,false,false,page.top,true,6)==Action::Navigate&&
          c.Step(&page,true,false,true,page.top,true,7)==Action::Pop,"pause held across a cinematic needs a fresh edge");
    Check(c.Step(&page,true,false,false,page.top,true,8)==Action::Disable,"leave unowned page controls alone");
    Check(c.Step(&page,true,true,true,0,false,9)==Action::Stock&&
          c.Step(nullptr,true,false,true,0,false,10)==Action::Stock,"external hold or missing page is stock");
    Check(c.Step(&page,true,false,true,0,false,20)==Action::Push&&
          c.Step(&page,true,false,false,0,false,770)==Action::Stock,"refused push restores original menu");
    std::puts("PASS r764 online pause controller, stock fallback, child pages, refusal and external holds");
}
inline void Run(){
    nr_enemy::Signer signer(encounter_join::Digest{});
    Capability();Boundaries(signer);Reconnect(signer);Schedules(signer);Menu();
}
} // namespace coop_time_tests
