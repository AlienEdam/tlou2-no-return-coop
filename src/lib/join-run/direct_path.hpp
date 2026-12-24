#pragma once
#include "stun.hpp"
#include "join_observation.hpp"
#include "join_code.hpp"
#include "../../nhp_wire.hpp"

namespace native_join::direct {
using join_flow::Bytes32;
using join_flow::Datagram;
using join_flow::Endpoint;
using join_flow::Nonce;
using join_flow::Span;
inline bool Prefix(Span data,const char* magic) {return data.size()>=4 && std::memcmp(data.data(),magic,4)==0;}
inline bool Setup(Span d) {return Prefix(d,"NRJP")||Prefix(d,"NJA2");}
struct Code {
    bool reply{};
    Endpoint endpoint{};
    Nonce value{}; // Invite capability, or a MAC over the guest's answer endpoint.
    std::string Text() const {
        static constexpr char hex[]="0123456789ABCDEF";
        std::string s=reply?"DR1-":"DH1-";
        s+=join_code::Encode(endpoint.ip,endpoint.port)+"-";
        for(auto b:value){s+=hex[b>>4];s+=hex[b&15];}
        return s;
    }
    static std::optional<Code> Read(std::wstring_view s) {
        if(s.size()!=51||s[2]!=L'1'||s[3]!=L'-'||s[18]!=L'-')return {};
        const auto upper=[](wchar_t c){return c>=L'a'&&c<=L'z'?c-L'a'+L'A':int(c);};
        Code c;
        if(upper(s[0])!='D'||(upper(s[1])!='H'&&upper(s[1])!='R'))return {};
        c.reply=upper(s[1])=='R';
        if(!join_code::Decode(s.substr(4,14),c.endpoint.ip,c.endpoint.port)||!stun::Public(c.endpoint))return {};
        for(std::size_t i=19;i<s.size();++i){
            const int ch=upper(s[i]);
            int digit=ch>='0'&&ch<='9'?ch-'0':ch>='A'&&ch<='F'?ch-'A'+10:-1;
            if(digit<0)return {};
            auto& byte=c.value[(i-19)/2];
            byte=static_cast<std::uint8_t>((byte<<4)|digit);
        }
        return c;
    }
};
inline Nonce ReplyTag(const Nonce& secret,Endpoint ep) {
    const auto code=join_code::Encode(ep.ip,ep.port);
    auto mac=join_flow::Sha(secret,{join_flow::Text("direct-answer-v1"),join_flow::Text(code)});
    Nonce tag{};std::copy_n(mac.begin(),tag.size(),tag.begin());return tag;
}
inline bool Equal(const Nonce& a,const Nonce& b) {
    unsigned diff=0;for(std::size_t i=0;i<a.size();++i)diff|=a[i]^b[i];return !diff;
}
struct Path {
    bool guest{},active{},paired{},setupPinned{};
    Endpoint advertised{},candidate{},peer{};
    Nonce secret{};
    struct Proof {
        Endpoint source{};
        Nonce token{};
        std::uint64_t issued{},sent{};
    } proof;
    struct Route {
        Endpoint endpoint{};
        Proof proof{};
        std::uint64_t until{},start{},due{};
        bool probing{},verified{};
        bool shortReply{},punchLogged{};
        std::uint64_t shortAttempt{};
    };
    // Only authenticated replies and tagged UDP probes reach this bounded list.
    // A verified route is not exclusive until the session handshake succeeds.
    static constexpr std::size_t MaxRoutes=64;
    std::vector<Route> routes;
    Route* Find(Endpoint ep){
        for(auto& route:routes)if(route.endpoint==ep)return &route;
        return nullptr;
    }
    Route* Track(Endpoint ep,std::uint64_t now){
        if(auto* route=Find(ep))return route;
        if(routes.size()>=MaxRoutes)return nullptr;
        routes.push_back({ep,{},now+90000,now,now});
        return &routes.back();
    }
    bool Verified(Endpoint ep) const {
        if(!active||!ep.port)return false;
        if(guest||paired||setupPinned)return peer==ep;
        for(const auto& route:routes)if(route.endpoint==ep)return route.verified;
        return false;
    }
    Bytes32 pathKey{};
    std::uint64_t expires{},punchUntil{},started{},next{},lastProbe{};
    void Clear(){SecureZeroMemory(secret.data(),secret.size());SecureZeroMemory(pathKey.data(),pathKey.size());*this={};}
    void Begin(bool asGuest,Nonce capability,std::uint64_t now) {
        Clear();active=true;guest=asGuest;secret=capability;expires=asGuest?now+600000:0;
        pathKey=join_flow::Sha(secret,{join_flow::Text("direct-probe-v1")});
    }
    void Target(Endpoint ep,std::uint64_t now) {
        candidate=ep;started=now;next=now;punchUntil=now+90000;
    }
    // Keep the host capability and public address, discard all per-connection state.
    void Listen(std::uint64_t now) {
        const auto endpoint=advertised;
        Begin(false,secret,now);
        advertised=endpoint;
    }
    void ExpireAttempt(std::uint64_t now) {
        if(!active||paired)return;
        if(guest||setupPinned){
            if(now>=expires||(!peer.port&&punchUntil&&now>=punchUntil))Clear();
        }else if(!routes.empty()){
            std::erase_if(routes,[now](const Route& r){return now>=r.until;});
            if(peer.port&&!Find(peer))peer={};
            if(candidate.port&&!Find(candidate))candidate={};
        }
    }
    bool NeedsReply(std::uint64_t now) const {
        return active&&guest&&!peer.port&&punchUntil&&now>=started+6000&&now<punchUntil;
    }
    bool Answer(const Code& c,std::uint64_t now) {
        if(!active||guest||paired||setupPinned||!c.reply)return false;
        ExpireAttempt(now);
        // Capacity retries need no repeated MAC work until a route is available.
        if(routes.size()>=MaxRoutes&&!Find(c.endpoint))return false;
        if(!Equal(c.value,ReplyTag(secret,c.endpoint)))return false;
        auto* route=Track(c.endpoint,now);
        if(!route)return false;
        route->probing=true;route->until=now+90000;route->start=route->due=now;
        candidate=c.endpoint;return true;
    }
    Bytes32 AppKey(const Bytes32& exchangeKey) const {
        return join_flow::Sha(exchangeKey,{join_flow::Text("direct-session-v1"),secret});
    }
    // The signed menu exchange chooses the peer. Keep the invitation key
    // until both sides can promote.
    void KeepSetup(Endpoint selected,std::uint64_t deadline){
        if(paired||!Verified(selected))return;
        if(!setupPinned){
            peer=candidate=selected;
            routes.clear();proof={};setupPinned=true;
        }
        expires=deadline;
    }
    void Bind(const Bytes32& app,std::uint64_t now,Endpoint selected={}){
        if(selected.port)peer=selected;
        routes.clear();candidate=peer;proof={};
        setupPinned=false;paired=true;pathKey=join_flow::Sha(app,{join_flow::Text("direct-rebind-v1")});next=now;
    }
    Datagram Packet(unsigned kind,const Nonce& token) const {
        Datagram d{'N','H','P','1',static_cast<std::uint8_t>(guest),static_cast<std::uint8_t>(kind)};
        d.insert(d.end(),token.begin(),token.end());
        const auto mac=join_flow::Sha(pathKey,{d});d.insert(d.end(),mac.begin(),mac.end());return d;
    }
    static bool Tagged(Span wire,Span key) {
        if(wire.size()<32)return false;
        Bytes32 tag{};std::copy_n(wire.end()-32,32,tag.begin());
        return join_flow::Same(tag,join_flow::Sha(key,{wire.first(wire.size()-32)}));
    }
    template<class Send> void Tick(std::uint64_t now,Send send) {
        ExpireAttempt(now);
        if(!active)return;
        if(!guest&&!paired&&!setupPinned){
            for(auto& route:routes)if(route.probing&&now>=route.due){
                send(route.endpoint,Packet(1,{}));lastProbe=now;
                route.due=now+(now-route.start<5000?250:1000);
            }
            return;
        }
        if(now<next)return;
        const auto to=peer.port?peer:candidate;
        if(!to.port)return;
        send(to,Packet(1,{}));lastProbe=now;
        next=now+(paired?15000:now-started<5000?250:1000);
    }
    template<class Send> void Receive(Endpoint from,Span wire,std::uint64_t now,Send send,
                                     join_observation::SetupTraffic* traffic=nullptr) {
        // An earlier setup snapshot may still be waiting in the socket queue.
        // A later punch cannot retire its route or extend its deadline.
        if(setupPinned&&now>=expires)return join_observation::Drop(join_observation::Punch,"drop_expired",from.ip,from.port);
        ExpireAttempt(now);
        const auto drop=[&](const char* why){join_observation::Drop(join_observation::Punch,why,from.ip,from.port);};
        if(!active||!stun::Public(from))return drop("drop_punch_source");
        if(standalone::nhp_wire::Classify(wire)!=standalone::nhp_wire::Kind::Punch)return drop("drop_punch_shape");
        if(wire[4]!=static_cast<unsigned>(!guest)||wire[5]<1||wire[5]>3)return drop("drop_punch_role");
        if(!Tagged(wire,pathKey))return drop("drop_punch_tag");
        if(traffic)++traffic->punchAuthenticated;
        Nonce token{};std::copy_n(wire.begin()+6,token.size(),token.begin());
        if(setupPinned&&from!=peer)return drop("drop_other_route");
        const bool listening=!guest&&!paired&&!setupPinned;
        auto* route=listening?(wire[5]==3?Find(from):Track(from,now)):nullptr;
        if(listening&&!route)return drop(wire[5]==3?"drop_no_challenge":"drop_route_capacity");
        auto& check=route?route->proof:proof;
        if(wire[5]==3){
            if(from==check.source&&now-check.issued<3000&&Equal(token,check.token)){
                if(join_observation::attempt)join_observation::Note(join_observation::Punch,"verified",from.ip,from.port);
                if(traffic)++traffic->punchVerified;
                peer=from;candidate=from;check={};
                if(route){
                    route->verified=route->probing=true;
                    route->until=now+90000;
                }
            }else drop("drop_challenge");
            return;
        }
        if(wire[5]==2)send(from,Packet(3,token));
        if(wire[5]==2&&Verified(from))return;
        if(from!=check.source||now-check.issued>=3000){
            join_flow::Random(check.token.data(),check.token.size());
            check.source=from;check.issued=now;
        }else if(now-check.sent<200)return drop("drop_challenge_rate");
        check.sent=now;
        send(from,Packet(2,check.token));
    }
    // The invitation MAC covers the entire pre-pair ECDH transcript on this lane. Post-pair
    // control messages already carry their native session MAC. Gameplay never uses this envelope.
    Datagram Wrap(Span data,bool menu=false) const {
        const bool setup=Setup(data)||(menu&&Prefix(data,"NRJS"));
        Datagram d{'N','D',static_cast<std::uint8_t>(setup?'A':'J'),'1',static_cast<std::uint8_t>(guest)};
        d.insert(d.end(),data.begin(),data.end());
        if(setup){auto mac=join_flow::Sha(secret,{d});d.insert(d.end(),mac.begin(),mac.end());}
        return d;
    }
    Span Unwrap(Endpoint from,Span wire,bool menu=false) const {
        if(!Verified(from)||wire.size()<9||wire[4]!=static_cast<unsigned>(!guest))return {};
        if(Prefix(wire,"NDA1")&&wire.size()>=41&&wire.size()<=180&&Tagged(wire,secret)){
            const auto data=wire.subspan(5,wire.size()-37);if(Setup(data)||(menu&&Prefix(data,"NRJS")))return data;
        }
        if(Prefix(wire,"NDJ1")&&paired&&!Setup(wire.subspan(5))&&(!menu||!Prefix(wire.subspan(5),"NRJS")))return wire.subspan(5);
        return {};
    }
};
}
