#pragma once
#include "../src/lib/join-run/lobby_worker.hpp"
namespace punch_routes {
using namespace native_join;
namespace obs=join_observation;
using join_flow::Endpoint;
using join_flow::Datagram;
inline std::wstring Wide(const std::string& text){return {text.begin(),text.end()};}
inline void SlowDiscovery(const join_flow::Code& secret,Endpoint observed){
    direct::Service svc; // No socket. Drive only the resolver result and worker clock.
    const direct::Code code{false,{},setup::MenuCapability(secret)};
    Check(svc.InitialCheckPending(1000,8499)&&!svc.InitialCheckPending(1000,8500),
          "zero generation is not a pickup");
    svc.Begin(false,code,1,1000,true);
    auto batch=std::make_shared<direct::Resolution>();
    batch->generation=svc.dns.generation;
    batch->endpoints[2]={0x01010101,443};
    svc.dns.result.store(batch);
    svc.Tick(6700);
    lobby::CopyIntent automatic{true};
    const bool pending=svc.InitialCheckPending(1000,8500);
    Check(!automatic.Ready(pending),"third server has not sent its first probe yet");
    svc.Tick(8700);
    svc.path.advertised=observed;
    Check(automatic.Ready(svc.InitialCheckPending(1000,8750)),"first public reply releases copy");

    svc.Begin(false,code,2,10000,true);
    svc.Tick(15700);
    Check(!svc.path.advertised.port&&svc.InitialCheckPending(10000,17499)&&!svc.InitialCheckPending(10000,17500),
          "old resolver result cannot extend a new HOST");
    svc.dns.started.store({svc.dns.generation-1,11699});
    Check(!svc.InitialCheckPending(10000,17500),"obsolete lookup cannot extend pickup");
    svc.dns.started.store({svc.dns.generation,11700});
    Check(svc.InitialCheckPending(10000,17500)&&svc.InitialCheckPending(10000,19199)&&
          !svc.InitialCheckPending(10000,19200),"full lookup window after queued HOST and bounded fallback");
    svc.Begin(false,code,3,20000,true);
    batch=std::make_shared<direct::Resolution>(*batch);
    batch->generation=svc.dns.generation;
    svc.dns.result.store(batch);
    Check(svc.InitialCheckPending(20000,27500),"published batch awaits worker");
    Check(!svc.InitialCheckPending(20000,35000),"network worker stalled after publication");
    svc.Tick(27500);
    svc.Tick(34999);
    Check(svc.InitialCheckPending(20000,34999),"DNS did not spend the STUN timeout");
    Check(!svc.InitialCheckPending(20000,35000),"network worker stalled after starting probes");
    svc.Tick(35000);
    Check(!svc.InitialCheckPending(20000,35000),"lost probes release copy on worker completion");
    batch=std::make_shared<direct::Resolution>(*batch);
    batch->generation=svc.dns.generation;
    svc.dns.result.store(batch);
    svc.Tick(42500);
    Check(!svc.InitialCheckPending(20000,42500),"later cycle cannot reopen the initial check");
    svc.Begin(false,code,4,43000,true);
    Check(svc.InitialCheckPending(43000,43001),"fresh HOST starts pending");
    svc.dns.started.store({svc.dns.generation,50499});
    Check(svc.InitialCheckPending(43000,57998)&&!svc.InitialCheckPending(43000,57999),"pickup just inside deadline");
    svc.dns.started.store({svc.dns.generation,50500});
    Check(svc.InitialCheckPending(43000,57999)&&!svc.InitialCheckPending(43000,58000),"pickup at deadline");
    svc.dns.started.store({svc.dns.generation,50501});
    Check(!svc.InitialCheckPending(43000,50501),"pickup past deadline cannot reopen the wait");
    std::cout<<"PASS r741 cancelled lookup cannot spend the new HOST lookup or probe window\n";
    svc.dns.unavailable=true;
    Check(!svc.InitialCheckPending(43000,43002),"resolver unavailable");
    std::cout<<"PASS r741 automatic copy waits for the first STUN cycle after slow DNS\n";
}
inline void Waiting(const join_flow::Code& secret,Endpoint lan,Endpoint outside,Endpoint observed){
    struct Clipboard {
        mutable unsigned writes{};
        mutable std::string text;
        bool Copy(std::string_view value)const{++writes;text=value;return true;}
    } clipboard;
    auto show=[&](lobby::CopyIntent& copy,const internet::Snapshot& m){
        const auto invite=setup::Advertise(lan.ip,lan.port,m,secret,observed,31);
        Check(invite.inside==lan&&setup::Invite::Read(Wide(invite.Text()))==invite,"LAN during discovery");
        if(copy.Ready(m.state==internet::State::Waiting))copy.Show(invite.Text(),clipboard);
    };
    lobby::CopyIntent copy{true};
    internet::Snapshot m;
    show(copy,m);
    Check(copy.requested&&!clipboard.writes,"do not auto-copy a partial code");
    m.state=internet::State::Ready;m.port=outside.port;m.routerWan=outside.ip;
    m.gameplay=m.control=internet::PortCheck::Match;
    show(copy,m);show(copy,m);
    Check(clipboard.writes==1&&clipboard.text==setup::Advertise(lan.ip,lan.port,m,secret,observed,31).Text(),
          "one automatic copy with all routes");
    copy={true};
    const auto local=setup::Advertise(lan.ip,lan.port,{},secret,observed,31).Text();
    Check(copy.Press(local,clipboard)&&clipboard.text==local,"copy the visible code now");
    show(copy,m);
    Check(clipboard.writes==2&&!copy.requested,"explicit early copy is not overwritten");

    direct::Path path;
    path.Begin(true,setup::MenuCapability(secret),100);
    path.peer=observed;
    setup::Session session;
    session.Join(8,lan.port,setup::Invite{outside,lan,secret,false,observed,31},100);
    session.directStarted=true;
    join_flow::Bytes32 key{};key[0]=8;
    session.link.Bind(true,observed,lan.port,key,600000);
    session.link.punched=true;
    session.targets.confirmBy=601000;
    auto ignore=[](auto,const auto&){};
    KeepSetupRoute(session,path,8);
    Check(path.expires==600100,"an unconfirmed direct acceptance does not renew");
    auto unused=path;unused.ExpireAttempt(600100);
    Check(!unused.active,"unused guest route expires");
    const auto beat=setup::Encode(key,setup::Message{setup::Kind::Here,false,1});
    Check(session.Receive(observed,beat,600050,ignore,true)==Failure::None&&session.link.verified,"verified heartbeat");
    KeepSetupRoute(session,path,7);
    Check(path.expires==600100,"ignore another attempt");
    KeepSetupRoute(session,path,8);
    path.ExpireAttempt(600100);
    Check(path.Verified(observed)&&!path.paired&&path.expires==605050,"keep verified setup without promoting");
    session.Receive(observed,beat,604900,ignore,true);
    KeepSetupRoute(session,path,8);
    Check(path.expires==605050&&session.Poll(605050,{},false,ignore)==Failure::Disconnected,
          "replay cannot defer silent disconnect");

    stun::Discovery d;
    const Endpoint first{0x08080808,3478},second{0x09090909,19302},third{0x01010101,443};
    d.Begin({first,second,third},100);
    d.probes[0].mapped=observed;
    Check(!d.Refresh(third)&&d.Refresh(first),"single reply needs original observer");
    d.probes[1].mapped=observed;
    Check(d.Refresh(third)&&d.Refresh(third)->mapped==observed,"two new observers replace the third");
    ++d.probes[1].mapped.port;
    Check(!d.Refresh(first)&&!d.Refresh(third),"disagreement keeps published endpoint");
    d.probes[1].mapped=observed;d.probes[1].server.ip=first.ip;
    Check(!d.Refresh(third),"two ports on one server cannot replace the observer");
    std::cout<<"PASS r741 pending LAN, single copy, authenticated setup lifetime and STUN observer changes\n";
}
// Six ordered events include presses on either side of the first LAN and
// public displays. A time of six means the result never arrives.
inline void CopySchedules(){
    struct Clipboard {
        mutable std::string_view text="initial";
        mutable unsigned writes{};
        bool changed{},automatic{},available{true};
        bool Copy(std::string_view value)const{
            if(!available||(automatic&&changed))return false;
            ++writes;text=value;return true;
        }
    };
    unsigned schedules{};
    for(unsigned lan=0;lan<=6;++lan)for(unsigned lookup=0;lookup<=6;++lookup)
    for(unsigned presses=0;presses<64;++presses)for(unsigned changes=0;changes<64;++changes)
    for(bool before:{false,true}){
        Clipboard clip;
        lobby::CopyIntent request{true};
        std::string_view shown,expected="initial";
        unsigned writes{};
        bool user=false,spent=false;
        for(unsigned i=0;i<6;++i){
            const bool press=(presses&(1u<<i))!=0;
            const bool change=(changes&(1u<<i))!=0;
            auto verify=[&]{
                Check(clip.text==expected&&clip.writes==writes&&request.requested!=spent,
                      "HOST clipboard differs from event model");
            };
            auto external=[&]{
                clip.changed=user=true;
                clip.text=expected="user";
                verify();
            };
            if(change&&before)external();
            if(press){
                clip.automatic=false;
                const bool copied=request.Press(shown,clip);
                // The last paint was tick i-1. New results are still invisible.
                Check(copied==(i>lan),"only a visible code is copied");
                if(i>lan){expected=i>lookup?"public":"local";spent=true;++writes;}
                verify();
            }
            if(change&&!before)external();
            if(i>=lan)shown=i>=lookup?"public":"local";
            clip.automatic=true;
            if(request.Ready(i<lookup))request.Show(shown,clip);
            if(!spent&&i>=lan&&i>=lookup){
                spent=true;
                if(!user){expected="public";++writes;}
            }
            verify();
        }
        ++schedules;
    }
    Clipboard busy;busy.available=false;
    lobby::CopyIntent request{true};
    Check(!request.Press("local",busy)&&!request.requested,"failed button copy is never retried by refresh");
    busy.available=true;
    Check(!request.Show("public",busy)&&request.Press("public",busy)&&busy.writes==1&&busy.text=="public",
          "retry only on a fresh press");
    Check(schedules==401408,"all HOST copy schedules");
    std::cout<<"PASS r741 401408 HOST press, lookup and user clipboard schedules match the event model\n";
}
inline void Run(){
    CopySchedules();
    const auto previous=setup::enabled;
    setup::enabled=true;
    const auto secret=*join_flow::ParseCode("12345-ABCDE");
    const Endpoint publicBase{0x08080808,31000},lan{0x0a000001,32000};
    const Endpoint punch=publicBase.ControlEndpoint();
    SlowDiscovery(secret,punch);
    Waiting(secret,lan,publicBase,punch);
    for(unsigned mask=0;mask<4;++mask){
        setup::Invite invite{mask&1?publicBase:Endpoint{},mask&2?lan:Endpoint{},secret,false,{punch.ip,65535},32767};
        auto text=invite.Text();
        Check(text.size()<=51&&setup::Invite::Read(Wide(text))==invite,"compact invite roundtrip");
        for(std::size_t i=5;i<text.size()-10;++i){
            auto bad=text;bad[i]=bad[i]=='A'?'B':'A';
            Check(!setup::Invite::Read(Wide(bad)),"endpoint checksum");
        }
        Check(!setup::Invite::Read(Wide(text+"X")),"extra data");
        setup::enabled=false;Check(!setup::Invite::Read(Wide(text)),"off parser");setup::enabled=true;
        invite.observed=lan;Check(invite.Text().empty(),"no private punch");
    }
    setup::Invite invite{publicBase,lan,secret,false,punch,31};
    internet::Snapshot m;m.state=internet::State::Ready;m.routerWan=publicBase.ip;m.port=publicBase.port;
    m.gameplay=m.control=internet::PortCheck::Match;
    const auto mapped=setup::Advertise(lan.ip,lan.port,m,secret,{},31);
    Check(mapped.Text().size()==39&&setup::Invite::Read(Wide(mapped.Text()))==mapped,"tag without STUN");
    Check(setup::HostAdvice(m,invite,lan.port,true).find("No partner connected")!=std::string::npos,"silent host warning");
    m.control=internet::PortCheck::Missing;
    auto checked=setup::Advertise(lan.ip,lan.port,m,secret,punch,31);
    Check(!checked.outside.port&&checked.observed==punch&&checked.inside==lan&&
          setup::HostAdvice(m,checked,lan.port,false).find("32001 and 32002")!=std::string::npos,"missing control");
    m.control=internet::PortCheck::Match;m.gameplay=internet::PortCheck::Mismatch;
    Check(!setup::Advertise(lan.ip,lan.port,m,secret,punch,31).outside.port,"wrong gameplay entry");
    for(auto wan:{0x64400001u,0x0a000001u,0x09090909u}){
        m.routerWan=wan;
        const auto advice=setup::HostAdvice(m,checked,lan.port,false);
        Check(advice.find(wan==0x64400001?"CGNAT":wan==0x0a000001?"Double NAT":"differ")!=std::string::npos,"upstream warning");
    }
    for(bool punchedFirst:{true,false}){
        setup::Session guest;
        guest.Join(7,30000,invite,100);
        guest.targets.verifiedPeer=punch;
        Availability a{},b{};
        unsigned hello{};
        auto send=[&](auto to,const auto& wire,obs::Route route,bool){
            if(route==obs::Local){Check(to==lan.ControlEndpoint(),"LAN also attempted");return;}
            Check(to==punch,"same port for both routes");
            if(direct::Prefix(wire,"NRJP")){
                Check((route==obs::Punch)==(hello==0?punchedFirst:!punchedFirst),"independent handshakes");++hello;
            }else Check(ReadProbe(wire,route==obs::Punch?b:a),"availability");
        };
        Check(guest.Poll(100,{},false,send)==Failure::None&&a.nonce&&b.nonce&&a.build!=b.build,"independent probes");
        a.reply=b.reply=a.available=b.available=true;
        auto reply=[&](bool direct,const Availability& p){return guest.Receive(punch,ProbeWire(p),101,send,direct);};
        Check(reply(true,a)==Failure::None&&reply(false,b)==Failure::None&&!hello,"wrong lane");
        Check(reply(punchedFirst,punchedFirst?b:a)==Failure::None&&reply(!punchedFirst,punchedFirst?a:b)==Failure::None&&hello==2&&!guest.link.Bound(),
              "availability alone cannot win");
        guest.Stop(Failure::Cancelled);
        Check(!guest.Active()&&!guest.targets.until&&!guest.targets.verifiedPeer.port,"stop clears both routes");
    }
    setup::Session timeout;
    timeout.Join(8,30000,invite,100);
    auto silent=[](auto,const auto&){};
    for(auto now:{100,2300,4500,10099,int(99+setup::RaceMs)})Check(timeout.Poll(now,{},false,silent)==Failure::None,"punch still live");
    Check(timeout.Poll(100+setup::RaceMs,{},false,silent)==Failure::NoResponse,"bounded one-code timeout");
    direct::Path host,guest;
    const auto capability=setup::MenuCapability(secret);
    host.Begin(false,capability,100);guest.Begin(true,capability,100);
    auto* route=host.Track(punch,101);route->verified=true;
    const auto menu=setup::Encode({},setup::Message{setup::Kind::Here,true,1});
    auto wire=guest.Wrap(menu,true);
    Check(host.Unwrap(punch,wire).empty()&&host.Unwrap(punch,wire,true).size()==menu.size(),"opt-in envelope");
    wire.back()^=1;
    Check(host.Unwrap(punch,wire,true).empty(),"bad envelope");
    for(auto trace:{true,false}){
        obs::enabled=trace;obs::Context(7,31);
        WSASetLastError(WSAENETUNREACH);
        obs::Note(obs::Public,"send",publicBase.ip,31002,32,WSAENETUNREACH);
        Check(WSAGetLastError()==WSAENETUNREACH,"recorder preserves send error");
        if(trace){
            std::ostringstream output;
            for(unsigned i=0;i<1100;++i)obs::Note(obs::Local,"drop_test",i+1);
            obs::journal.Write(output);
            Check(output.str().find("\"overwritten\":77")!=std::string::npos&&
                  output.str().find("\"errors\":1")!=std::string::npos&&
                  output.str().find("\"drops\":1100")!=std::string::npos,"bounded recorder and loss counters");
        }
        obs::Context(0);
    }
    std::cout<<"PASS r741 one-code routes, concurrent probes, same-port isolation, expiry, router warnings and recorder bounds\n";
    setup::enabled=previous;
}
}
