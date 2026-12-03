#pragma once
#include "src/r97_command_wire.hpp"

namespace r58_twin_native {
void Begin(bool host,std::uint64_t enemy);
std::array<standalone::r97_commands::Record,6> Capture();
void Replay(const std::array<standalone::r97_commands::Record,6>&);
void OpeningFrames(const std::array<standalone::r97_commands::Record,6>&);
}
namespace r73_enemy_layers {std::string Evaluate(const standalone::r97_commands::Record&);}
namespace r58_twin_tests {
inline void Endpoint(bool guest,unsigned port,std::string_view mode){
    constexpr std::string_view prefix="twin-skeleton-";
    const auto profile=mode.substr(prefix.size());
    Check(profile=="58866"||profile=="58884"||profile=="human"||profile=="layers"||profile=="opening","known enemy skeleton case");
    const auto enemy=profile=="human"?70001ull:(profile=="layers"||profile=="opening")?58866ull:std::stoull(std::string(profile));
    namespace wire=standalone::command_wire;
    namespace cmd=standalone::r97_commands;
    namespace net=encounter_join;
    WSADATA ws{};Check(!WSAStartup(MAKEWORD(2,2),&ws),"open skeleton comparison sockets");
    net::Udp udp(net::MakeAddress(L"127.0.0.1",port+(guest?2:1)));
    const auto peer=net::MakeAddress(L"127.0.0.1",port+(guest?1:2));
    net::Digest key{};key[2]=58;
    auto sign=[&](auto message){return net::Hmac(key,message);};
    auto verify=[&](auto message,auto digest){const auto mac=sign(message);return std::equal(mac.begin(),mac.end(),digest.begin());};
    auto send=[&](auto message){return udp.Send(peer,message);};
    r58_twin_native::Begin(!guest,enemy);
    std::array<cmd::Record,6> tape{};std::array<bool,6> arrived{};
    if(!guest)tape=r58_twin_native::Capture();
    const std::array<std::uint8_t,1> request{1},done{2};
    const auto start=GetTickCount64();std::uint64_t last{};bool finished=false;
    std::string clips,opening;
    while(!finished&&GetTickCount64()-start<5000){
        const auto now=GetTickCount64();const nr_enemy::Link link{815,819,15,2,now,true,!guest,true};
        if(guest&&(!last||now-last>=100)){Check(send(request),"request signed host commands");last=now;}
        std::array<std::uint8_t,1500> buffer{};sockaddr_in from{};
        for(int n=udp.Receive(from,buffer);n>=0;n=udp.Receive(from,buffer)){
            if(!peer.Same(from))continue;
            if(!guest&&n==1){
                if(buffer[0]==2){finished=true;break;}
                if(buffer[0]==1)for(const auto& frame:tape)Check(wire::Emit(frame,link,sign,send),"send host capture on the ordinary authenticated stream");
            }else if(guest){
                const auto bytes=std::span(buffer).first(n);
                Check(wire::Read(bytes,link,now,verify,[&](const cmd::Record& r){
                    const auto i=(r.captureUs-3120000u)/16000u;
                    Check(i<tape.size()&&r.captureUs==3120000u+i*16000u,"known ordered Jackson skeleton fixture");
                    tape[i]=r;arrived[i]=true;return true;
                }),"guest dispatches the signed animation record");
            }
        }
        if(guest&&std::all_of(arrived.begin(),arrived.end(),[](bool v){return v;})){
            if(profile=="layers")clips=r73_enemy_layers::Evaluate(tape.front());
            else if(profile=="opening"){r58_twin_native::OpeningFrames(tape);opening=cmd::Status();}
            else r58_twin_native::Replay(tape);
            Check(send(done),"acknowledge receiver assertions");finished=true;
        }
        if(!finished)Sleep(1);
    }
    Check(finished,"signed skeleton test endpoints completed");
    std::cout<<"{\"enemy\":"<<enemy<<",\"captures\":"<<tape.size()<<",\"guest\":"<<(guest?"true":"false");
    if(!clips.empty())std::cout<<",\"clipChoices\":"<<clips;
    if(!opening.empty())std::cout<<",\"animation\":"<<opening;
    std::cout<<"}\n";
}
}
