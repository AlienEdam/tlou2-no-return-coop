#pragma once
#include "stun.hpp"
#include <ws2tcpip.h>
#include <optional>

namespace native_join::setup {
using join_flow::Endpoint;
using join_flow::Code;
using join_flow::Datagram;
using join_flow::Span;
using join_flow::Bytes32;
using Tick=std::uint64_t;

// Written once before installing the menu hooks and starting network workers.
inline bool enabled{};
inline const char* OtherMode(){
    return enabled?"The other player uses the other join mode. Set JoinFlow=1 on both PCs.":
                   "The other player uses the other join mode. Set JoinFlow=2 on both PCs.";
}
// A cancelled discovery must never publish into a later HOST dialog.
struct GatewayResult {
    Tick ticket{};
    std::uint32_t address{};
    internet::Snapshot mapping;
};
inline std::atomic<Tick> requested{};
inline std::atomic<std::shared_ptr<const GatewayResult>> gateway;
inline std::atomic<bool> gatewayFailed{};
inline bool Enabled(const wchar_t* ini) {
    return GetPrivateProfileIntW(L"NoReturnStandalone",L"JoinFlow",1,ini)==2;
}
inline bool Local(Endpoint e) {
    return e.JoinTarget() && (e.Loopback() || e.ip>>24==10 || e.ip>>20==0xac1 || e.ip>>16==0xc0a8);
}
inline bool Public(Endpoint e) { return e.JoinTarget()&&stun::Public(e); }
inline std::string Display(Endpoint e) {
    return std::to_string(e.ip>>24)+"."+std::to_string((e.ip>>16)&255)+"."+
        std::to_string((e.ip>>8)&255)+"."+std::to_string(e.ip&255)+":"+std::to_string(e.port);
}

struct Invite {
    Endpoint outside{},inside{};
    Code secret{};
    bool typed{};
    bool operator==(const Invite&)const=default;
    Endpoint First()const{return outside.port?outside:inside;}
    std::string Text()const{
        if(typed||(!inside.port&&!outside.port)||(inside.port&&!Local(inside))||
           (outside.port&&!Public(outside))||secret==join_flow::OpenCode)return {};
        std::string result="NR2-";
        for(auto e:{outside,inside})if(e.port)result+=join_code::Encode(e.ip,e.port)+"-";
        return result+join_flow::ShowCode(secret);
    }
    static std::optional<Invite> Read(std::wstring_view input){
        const auto first=input.find_first_not_of(L" \t\r\n");
        if(first==input.npos||input.size()>64)return {};
        input=input.substr(first,input.find_last_not_of(L" \t\r\n")-first+1);
        if(input.size()>51||input.find(L'\0')!=input.npos)return {};
        Invite result;
        if(input.size()==30||input.size()==45){
            std::wstring s(input);
            for(auto& c:s){
                if(c>127)return {};
                if(c>=L'a'&&c<=L'z')c=static_cast<wchar_t>(c-L'a'+L'A');
            }
            if(!s.starts_with(L"NR2-"))return {};
            auto tail=std::wstring_view(s).substr(4);
            while(tail.size()>11){
                Endpoint e{};
                if(tail[14]!=L'-'||!join_code::Decode(tail.substr(0,14),e.ip,e.port))return {};
                const auto canonical=join_code::Encode(e.ip,e.port);
                if(!std::equal(canonical.begin(),canonical.end(),tail.begin()))return {};
                if(Public(e)&&!result.outside.port&&!result.inside.port)result.outside=e;
                else if(Local(e)&&tail.size()==26)result.inside=e;
                else return {};
                tail.remove_prefix(15);
            }
            std::string ascii;
            for(auto c:tail)ascii.push_back(static_cast<char>(c)); // Checked as ASCII above.
            const auto code=join_flow::ParseCode(ascii);
            if(!code||*code==join_flow::OpenCode)return {};
            result.secret=*code;
            const auto canonical=result.Text();
            if(canonical.size()!=s.size()||!std::equal(canonical.begin(),canonical.end(),s.begin()))return {};
        }else{
            // A manually typed address has no invite secret. Only a local peer may use it.
            const auto colon=input.find(L':');
            if(colon==input.npos||colon==0||colon>15||colon+1==input.size()||input.size()>colon+6)return {};
            IN_ADDR address{};
            if(InetPtonW(AF_INET,std::wstring(input.substr(0,colon)).c_str(),&address)!=1)return {};
            unsigned port{};
            for(wchar_t c:input.substr(colon+1)){
                if(c<L'0'||c>L'9')return {};
                port=10*port+(c-L'0');
            }
            if(!port||port>65533)return {};
            result.inside={ntohl(address.s_addr),static_cast<std::uint16_t>(port)};
            if(!Local(result.inside))return {};
            result.secret=join_flow::OpenCode;
            result.typed=true;
        }
        return result;
    }
};

inline Invite Advertise(std::uint32_t address,std::uint16_t base,const internet::Snapshot& mapping,Code code){
    Invite invite;
    invite.secret=code;
    const Endpoint adapter{address,base},external{mapping.routerWan,mapping.port};
    if(Local(adapter))invite.inside=adapter;
    if(mapping.state==internet::State::Ready&&Public(external)&&(Local(adapter)||Public(adapter)))invite.outside=external;
    else if(Public(adapter))invite.outside=adapter;
    return invite;
}
}
