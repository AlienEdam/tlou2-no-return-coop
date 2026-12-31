#pragma once
#include "../../coop_profile.hpp"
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
// JoinFlow=3, the default: the same join, with a lobby page around it. Never set without enabled.
inline bool lobby{};
inline bool internetAllowed=true;
inline const char* OtherMode(){
    // An older version defaults to the other mode, so a code alone cannot tell
    // these apart. Matching versions come first.
    return "The mod versions or join modes may differ, or this code may be old. Install the same version on both PCs, use the same JoinFlow setting, and get a new code.";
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
inline unsigned Flow(const wchar_t* ini) {
    return GetPrivateProfileIntW(coop_profile::Section(ini),L"JoinFlow",3,ini);
}
inline bool Enabled(const wchar_t* ini) {const auto flow=Flow(ini);return flow==2||flow==3;}
inline bool Lobby(const wchar_t* ini) {return Flow(ini)==3;}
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
    // An observation is a gameplay endpoint, never a bridge base.
    Endpoint observed{};
    unsigned tag{}; // Independent, non-secret correlation value.
    static std::string Compact(Endpoint e){
        auto text=join_code::Encode(e.ip,e.port);
        std::erase(text,'-');
        return text;
    }
    bool operator==(const Invite&)const=default;
    Endpoint First()const{return outside.port?outside:inside.port?inside:observed;}
    bool MenuExchange()const{return enabled&&internetAllowed&&tag&&!typed&&secret!=join_flow::OpenCode;}
    std::string Text()const{
        if(typed||(!inside.port&&!outside.port&&!observed.port)||(inside.port&&!Local(inside))||
           (outside.port&&!Public(outside))||secret==join_flow::OpenCode)return {};
        if(observed.port||tag){
            if((observed.port&&!stun::Public(observed))||tag>32767)return {};
            // 2 + 3 + 3*12 + 10 fits the unmodified 51-character stock editor.
            std::string text=observed.port?"P2":"M2";
            for(int shift:{10,5,0})text+=join_code::Alphabet[(tag>>shift)&31];
            for(auto e:{observed,outside,inside})if(e.port)text+=Compact(e);
            return text+std::string(secret.begin(),secret.end());
        }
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
        if(enabled&&(input.size()==27||input.size()==39||input.size()==51)){
            std::string text;
            for(auto c:input){
                if(c>127)return {};
                text+=static_cast<char>(c>=L'a'&&c<=L'z'?c-32:c);
            }
            const bool direct=text.starts_with("P2");
            if(!direct&&!text.starts_with("M2"))return {};
            for(auto c:std::string_view(text).substr(2,3)){
                const auto index=join_code::Alphabet.find(c);
                if(index==join_code::Alphabet.npos)return {};
                result.tag=result.tag*32+static_cast<unsigned>(index);
            }
            for(std::size_t i=5;i<input.size()-10;i+=12){
                Endpoint e{};
                if(!join_code::Decode(input.substr(i,12),e.ip,e.port))return {};
                if(i==5&&direct){
                    if(!stun::Public(e))return {};
                    result.observed=e;
                }
                else if(Public(e)&&!result.outside.port&&!result.inside.port)result.outside=e;
                else if(Local(e)&&!result.inside.port)result.inside=e;
                else return {};
            }
            const auto code=join_flow::ParseCode(std::string_view(text).substr(text.size()-10));
            if(!code||*code==join_flow::OpenCode)return {};
            result.secret=*code;
            if(result.Text()!=text)return {};
        }else if(input.size()==30||input.size()==45){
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

inline Invite Advertise(std::uint32_t address,std::uint16_t base,const internet::Snapshot& mapping,Code code,Endpoint observed={},unsigned tag=0){
    Invite invite;
    invite.secret=code;
    invite.tag=tag;
    if(stun::Public(observed))invite.observed=observed;
    const Endpoint adapter{address,base},external{mapping.routerWan,mapping.port};
    if(Local(adapter))invite.inside=adapter;
    if(mapping.state==internet::State::Ready&&!mapping.InvalidPair()&&Public(external)&&(Local(adapter)||Public(adapter)))invite.outside=external;
    else if(Public(adapter))invite.outside=adapter;
    return invite;
}

// With no arrival a listener cannot distinguish a blocked guest from one
// who has not tried yet. Keep listening and give instructions in either case.
inline constexpr Tick NoContactMs=10000;
inline std::string HostAdvice(const internet::Snapshot& m,const Invite& invite,unsigned base,bool quiet){
    const bool direct=invite.observed.port!=0;
    const bool adapter=invite.outside.port&&!invite.inside.port&&m.state!=internet::State::Ready;
    const bool upstream=m.routerWan&&direct&&m.routerWan!=invite.observed.ip;
    const bool shared=internet::ProviderShared(m.routerWan);
    std::string body;
    if(!internetAllowed)return "Internet joining is off. Local network only.";
    if(shared)body=(m.routerWan>>22)==0x191?"Shared carrier address. CGNAT likely.":"Private router address. Double NAT likely.";
    else if(upstream)body="Router and STUN addresses differ. Check upstream NAT.";
    else if(m.InvalidPair())body="Router did not open both UDP ports correctly.";
    else if(adapter)body="Using this PC's public address.";
    else if(m.state==internet::State::Refused)body="Router refused the UDP port request.";
    else if(m.state!=internet::State::Ready)body="UPnP could not confirm a port forward.";
    else if(!m.CheckedPair())body="Router accepted UDP. Readback incomplete.";
    else body="Both UDP forwards listed. Delivery untested.";
    if(quiet)body+="<br>No partner connected. If JOIN failed, check UDP.";
    if(shared||upstream)body+="<br>Check the upstream router or ask your ISP for public IPv4.";
    else if(quiet&&m.CheckedPair()&&m.port!=base){
        body+="<br>Check the firewall and forward UDP "+std::to_string(m.port+1)+" and "+std::to_string(m.port+2)+
              " to this PC's "+std::to_string(base+1)+" and "+std::to_string(base+2)+".";
    }else if(quiet||(!adapter&&!m.CheckedPair())){
        body+="<br>Enable UPnP or forward UDP "+std::to_string(base+1)+" and "+std::to_string(base+2);
        body+=" to this PC.";
    }
    if(!direct&&!invite.outside.port)body+="<br>Local network only. No public route.";
    else if(direct&&!quiet)body+="<br>Direct UDP is listening.";
    return body;
}
}
