#pragma once
namespace punch_routes {
using namespace native_join;
namespace obs=join_observation;
using join_flow::Endpoint;
using join_flow::Datagram;
inline std::wstring Wide(const std::string& text){return {text.begin(),text.end()};}
inline void Run(){
    const auto previous=setup::enabled;
    setup::enabled=true;
    const auto secret=*join_flow::ParseCode("12345-ABCDE");
    const Endpoint publicBase{0x08080808,31000},lan{0x0a000001,32000};
    const Endpoint punch=publicBase.ControlEndpoint();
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
    for(auto now:{100,2300,4500,10099})Check(timeout.Poll(now,{},false,silent)==Failure::None,"punch still live");
    Check(timeout.Poll(10100,{},false,silent)==Failure::NoResponse,"bounded one-code timeout");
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
