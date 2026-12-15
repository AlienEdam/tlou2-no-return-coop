#pragma once
#include "../../join-run/source_rate.hpp"
// The channel between the two PCs: signed datagrams on the port after the bridge's.
// The pairing key stays in memory here. Only a key derived from it signs anything, so
// this channel's messages can never be mistaken for the bridge's, and neither the key
// nor an address is ever written out.
#include <winsock2.h>
#include <ws2tcpip.h>
#include <mswsock.h>
#include <windows.h>
#include <bcrypt.h>
#include "net_sim.hpp" // diagnostics kit: fake network conditions
#include <algorithm>
#include <array>
#include <deque>
#include <stdexcept>
#include <string>
#include "enemy_core.hpp"
#include "friend_core.hpp"

namespace encounter_join {
inline Digest Hmac(std::span<const std::uint8_t> key,std::span<const std::uint8_t> data) {
    // One immutable provider per module; each call still owns its hash state.
    // Provider creation is thread safe and key material is never cached here.
    struct Provider {
        BCRYPT_ALG_HANDLE handle{};
        Provider(){if(BCryptOpenAlgorithmProvider(&handle,BCRYPT_SHA256_ALGORITHM,nullptr,BCRYPT_ALG_HANDLE_HMAC_FLAG)<0)throw std::runtime_error("HMAC provider failed");}
        ~Provider(){if(handle)BCryptCloseAlgorithmProvider(handle,0);}
    };
    static const Provider provider;
    BCRYPT_HASH_HANDLE hash{};Digest out{};
    const auto ok=BCryptCreateHash(provider.handle,&hash,nullptr,0,const_cast<PUCHAR>(key.data()),static_cast<ULONG>(key.size()),0)>=0
        && BCryptHashData(hash,const_cast<PUCHAR>(data.data()),static_cast<ULONG>(data.size()),0)>=0
        && BCryptFinishHash(hash,out.data(),static_cast<ULONG>(out.size()),0)>=0;
    if(hash)BCryptDestroyHash(hash);
    if(!ok)throw std::runtime_error("HMAC failed");
    return out;
}
inline Digest DeriveKey(const Digest& pairingKey) {
    static constexpr char label[]="NoReturnEncounterJoin-v1";
    return Hmac(pairingKey,std::span(reinterpret_cast<const std::uint8_t*>(label),sizeof(label)-1));
}
class Signer {
    Digest key_;
public:
    explicit Signer(const Digest& pairingKey):key_(DeriveKey(pairingKey)) {}
    ~Signer(){SecureZeroMemory(key_.data(),key_.size());}
    Signer(const Signer&)=delete;
    Signer& operator=(const Signer&)=delete;
    std::array<std::uint8_t,WireBytes> Sign(const Message& m) const {
        const auto payload=Encode(m);
        const auto mac=Hmac(key_,payload);
        std::array<std::uint8_t,WireBytes> wire{};
        std::copy(payload.begin(),payload.end(),wire.begin());
        std::copy(mac.begin(),mac.end(),wire.begin()+PayloadBytes);
        return wire;
    }
    std::array<std::uint8_t,RulesWireBytes> SignRules(Role role,std::uint64_t sender,std::uint64_t receiver,const HostRules& rules) const {
        const auto payload=EncodeRules(role,sender,receiver,rules);
        const auto mac=Hmac(key_,payload);
        std::array<std::uint8_t,RulesWireBytes> wire{};
        std::copy(payload.begin(),payload.end(),wire.begin());
        std::copy(mac.begin(),mac.end(),wire.begin()+RulesPayloadBytes);
        return wire;
    }
    std::array<std::uint8_t,EnemyWireBytes> SignEnemies(const EnemyPage& page) const {
        const auto payload=EncodeEnemies(page);
        const auto mac=Hmac(key_,payload);
        std::array<std::uint8_t,EnemyWireBytes> wire{};
        std::copy(payload.begin(),payload.end(),wire.begin());
        std::copy(mac.begin(),mac.end(),wire.begin()+EnemyPayloadBytes);
        return wire;
    }
    std::array<std::uint8_t,FriendWireBytes> SignFriend(const FriendPage& page) const {
        const auto payload=EncodeFriend(page);
        const auto mac=Hmac(key_,payload);
        std::array<std::uint8_t,FriendWireBytes> wire{};
        std::copy(payload.begin(),payload.end(),wire.begin());
        std::copy(mac.begin(),mac.end(),wire.begin()+FriendPayloadBytes);
        return wire;
    }
    Digest ExtensionMac(std::span<const std::uint8_t> payload) const {return Hmac(key_,payload);}
    // Any of the sizes: the signature is the last 32 bytes.
    bool Authentic(std::span<const std::uint8_t> wire) const {
        if(wire.size()!=WireBytes && wire.size()!=RulesWireBytes && wire.size()!=EnemyWireBytes && wire.size()!=FriendWireBytes)return false;
        const auto length=wire.size()-MacBytes;
        const auto mac=Hmac(key_,wire.first(length));
        unsigned difference=0;
        for(std::size_t i=0;i<MacBytes;++i)difference|=static_cast<unsigned>(mac[i]^wire[length+i]);
        return !difference;
    }
};
inline std::uint64_t RandomBoot() {
    std::uint64_t value{};
    do {
        if(BCryptGenRandom(nullptr,reinterpret_cast<PUCHAR>(&value),sizeof(value),BCRYPT_USE_SYSTEM_PREFERRED_RNG)<0)throw std::runtime_error("random");
    } while(!value);
    return value;
}
struct Address {
    sockaddr_in value{};
    bool Same(const sockaddr_in& other) const {return value.sin_addr.s_addr==other.sin_addr.s_addr && value.sin_port==other.sin_port;}
    bool Private() const {
        const auto ip=ntohl(value.sin_addr.s_addr);
        return (ip>>24)==127 || (ip>>24)==10 || (ip>>20)==0xac1 || (ip>>16)==0xc0a8 || (ip>>22)==0x191;
    }
    bool Any() const {return value.sin_addr.s_addr==INADDR_ANY;}
    bool Accept(const sockaddr_in& from,std::span<const std::uint8_t>,const Signer&,const Session&) const {return Same(from);}
};

// Standalone uses one socket for signed rules, starts and encounter traffic. A guest sends its
// first Hello to the host's explicitly selected service. The host may only reply after that
// Hello proves the independently translated return port, which stays fixed until the next pairing.
struct PairedRunAddress : Address {
    bool Configure(std::uint32_t ip,std::uint32_t basePort,Role role) {
        value={};
        const auto first=ip>>24;
        if(!first||first>=224||!basePort||basePort>65533)return false;
        value.sin_family=AF_INET;value.sin_addr.s_addr=htonl(ip);
        if(role==Role::Join)value.sin_port=htons(static_cast<u_short>(basePort+1));
        return true;
    }
    bool Ready() const {return value.sin_port!=0;}
    bool Accept(const sockaddr_in& from,std::span<const std::uint8_t> wire,const Signer& signer,const Session& session) {
        if(value.sin_family!=AF_INET||from.sin_family!=AF_INET||!from.sin_port||from.sin_addr.s_addr!=value.sin_addr.s_addr)return false;
        if(Ready())return value.sin_port==from.sin_port;
        if(session.GetRole()!=Role::Host||wire.size()!=WireBytes||!signer.Authentic(wire))return false;
        Message hello{};
        if(!Decode(wire.first(PayloadBytes),hello)||hello.type!=Type::Hello||hello.role!=Role::Join||
           (hello.receiver&&hello.receiver!=session.Boot()))return false;
        value.sin_port=from.sin_port;
        return true;
    }
};
inline Address MakeAddress(const std::wstring& ip,unsigned port) {
    if(!port || port>65535)throw std::runtime_error("port");
    Address out;
    out.value.sin_family=AF_INET;out.value.sin_port=htons(static_cast<u_short>(port));
    if(InetPtonW(AF_INET,ip.c_str(),&out.value.sin_addr)!=1)throw std::runtime_error("address");
    return out;
}
// The bridge's settings, read and never modified. This channel takes the next port on both
// sides, leaving the movement port alone. The rules match the bridge's: enabled, and
// private addresses only. Exceptions carry no values.
struct Config {
    Address bind{},peer{};
    Digest key{};
    ~Config(){SecureZeroMemory(key.data(),key.size());}
};
inline bool ParseKey(const std::wstring& text,Digest& key) {
    if(text.size()!=64)return false;
    auto digit=[](wchar_t c)->int {
        if(c>=L'0' && c<=L'9')return c-L'0';
        if(c>=L'a' && c<=L'f')return c-L'a'+10;
        if(c>=L'A' && c<=L'F')return c-L'A'+10;
        return -1;
    };
    bool any=false;
    for(std::size_t i=0;i<key.size();++i) {
        const int high=digit(text[i*2]),low=digit(text[i*2+1]);
        if(high<0 || low<0)return false;
        key[i]=static_cast<std::uint8_t>(high*16+low);any|=key[i]!=0;
    }
    return any;
}
inline void ReadConfig(const std::wstring& path,Config& out) {
    auto get=[&](const wchar_t* name,const wchar_t* fallback) {
        std::wstring s(256,L'\0');
        const auto n=GetPrivateProfileStringW(L"NoReturnOnline",name,fallback,s.data(),static_cast<DWORD>(s.size()),path.c_str());
        if(n>=s.size()-1)throw std::runtime_error("value too long");
        s.resize(n);return s;
    };
    if(get(L"Enabled",L"0")!=L"1")throw std::runtime_error("bridge disabled");
    auto port=[&](const wchar_t* name) {
        const auto value=get(name,L"28771");
        if(value.empty() || value.size()>5 || value.find_first_not_of(L"0123456789")!=std::wstring::npos)throw std::runtime_error("port");
        return static_cast<unsigned>(std::stoul(value))+1;
    };
    out.bind=MakeAddress(get(L"BindAddress",L"0.0.0.0"),port(L"BindPort"));
    out.peer=MakeAddress(get(L"PeerAddress",L""),port(L"PeerPort"));
    if((!out.bind.Private() && !out.bind.Any()) || !out.peer.Private())throw std::runtime_error("private addresses only");
    if(!ParseKey(get(L"SessionKey",L""),out.key))throw std::runtime_error("key");
}
class Udp {
    SOCKET socket_{INVALID_SOCKET};
public:
    static constexpr std::size_t KeptMax=4096,KeptBytes=1280; // r66
    struct Kept {sockaddr_in from{};int size{};std::array<std::uint8_t,KeptBytes> bytes{};};
private:
    using DirectFilter=bool(*)(const sockaddr_in&,std::span<const std::uint8_t>);
    DirectFilter directFilter_{};
    std::array<std::uint8_t,8192> directBuffer_{};
    WSAEVENT readable_{WSA_INVALID_EVENT};
    std::deque<Kept> kept_;
    native_join::ingress::SourceRate rates_;
    sockaddr_in admitted_{};
    bool gated_{};
public:
    SOCKET NativeSocket() const {return socket_;}
    void DirectFilterForSocket(DirectFilter fn){directFilter_=fn;}
    void Ingress(const Address* peer) {
        gated_=true;
        const auto next=peer?peer->value:sockaddr_in{};
        if(next.sin_addr.s_addr!=admitted_.sin_addr.s_addr||next.sin_port!=admitted_.sin_port)kept_.clear();
        admitted_=next;
    }
    explicit Udp(const Address& bindTo) {
        socket_=socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);
        if(socket_==INVALID_SOCKET)throw std::runtime_error("socket");
        // r97 reserves room for bursts of pending frame, action and spawn datagrams.
        const int receiveBytes=1024*1024;
        if(setsockopt(socket_,SOL_SOCKET,SO_RCVBUF,reinterpret_cast<const char*>(&receiveBytes),sizeof(receiveBytes))){
            closesocket(socket_);socket_=INVALID_SOCKET;throw std::runtime_error("receive buffer");
        }
        BOOL exclusive=TRUE;u_long nonblocking=1;BOOL reset=FALSE;DWORD returned{};
        if(setsockopt(socket_,SOL_SOCKET,SO_EXCLUSIVEADDRUSE,reinterpret_cast<const char*>(&exclusive),sizeof(exclusive))
            || bind(socket_,reinterpret_cast<const sockaddr*>(&bindTo.value),sizeof(bindTo.value))
            || ioctlsocket(socket_,FIONBIO,&nonblocking)
            || WSAIoctl(socket_,SIO_UDP_CONNRESET,&reset,sizeof(reset),nullptr,0,&returned,nullptr,nullptr)) {
            closesocket(socket_);socket_=INVALID_SOCKET;
            throw std::runtime_error("bind");
        }
    }
    ~Udp(){if(readable_!=WSA_INVALID_EVENT)WSACloseEvent(readable_);if(socket_!=INVALID_SOCKET)closesocket(socket_);}
    Udp(const Udp&)=delete;
    Udp& operator=(const Udp&)=delete;
    unsigned short Port() const {
        sockaddr_in local{};int size=sizeof(local);
        return getsockname(socket_,reinterpret_cast<sockaddr*>(&local),&size)?0:ntohs(local.sin_port);
    }
    bool Send(const Address& peer,std::span<const std::uint8_t> wire) {
        if(!peer.value.sin_port){WSASetLastError(WSAEDESTADDRREQ);return false;}
        const auto size=static_cast<int>(wire.size());
        const int written=sendto(socket_,reinterpret_cast<const char*>(wire.data()),size,0,
            reinterpret_cast<const sockaddr*>(&peer.value),sizeof(peer.value));
        if(written==size)return true;
        if(written!=SOCKET_ERROR)WSASetLastError(WSAEMSGSIZE);
        return false;
    }
    // -1 nothing waiting; otherwise the datagram's size, or WireBytes+1 if it was longer.
    // diagnostics kit: with NetDelayMs / NetJitterMs / NetLossPct set, datagrams pass through the fake network queue.
    int Receive(sockaddr_in& from,std::span<std::uint8_t> buffer) {
        if(!kept_.empty()){ // r66: datagrams the idle wait read first, in arrival order
            const auto& k=kept_.front();from=k.from;int size=k.size;
            if(size>static_cast<int>(buffer.size()))size=0;
            else std::copy_n(k.bytes.data(),size,buffer.data());
            kept_.pop_front();return size;
        }
        if(nr_netsim::On())return nr_netsim::queue.Receive(from,buffer,[&](sockaddr_in& f,std::span<std::uint8_t> b){return ReceiveNow(f,b);});
        return ReceiveNow(from,buffer);
    }
    // r66: the Join loop's idle wait reads datagrams as they arrive. The other player's animation lists (NPLR) go to
    // onPlayer at once; every other datagram is kept, in order, for the next Pump (Receive returns kept datagrams first).
    HANDLE ReadEvent() {
        if(readable_==WSA_INVALID_EVENT){
            readable_=WSACreateEvent();
            if(readable_!=WSA_INVALID_EVENT&&WSAEventSelect(socket_,readable_,FD_READ|FD_WRITE)!=0){WSACloseEvent(readable_);readable_=WSA_INVALID_EVENT;}
        }
        return readable_==WSA_INVALID_EVENT?nullptr:readable_;
    }
    // r68: onFast(wire, from) returns true when it handled the datagram now (the other player's lists; with
    // EnemySendEveryFrame also P1's infected roots and lists); the rest is kept, in order, for the next Pump.
    template<class OnFast> unsigned DrainFast(OnFast&& onFast,bool* writable=nullptr) {
        WSANETWORKEVENTS events{};
        if(readable_!=WSA_INVALID_EVENT)WSAEnumNetworkEvents(socket_,readable_,&events);
        if(writable)*writable=(events.lNetworkEvents&FD_WRITE)&&!events.iErrorCode[FD_WRITE_BIT];
        unsigned handled=0;
        for(unsigned read=0;read<256&&kept_.size()<KeptMax;++read) {
            Kept k{};const int size=ReceiveNow(k.from,k.bytes);
            if(size<0)break;
            if(size<4||size>static_cast<int>(k.bytes.size()))continue;
            k.size=size;
            if(size>=4&&size<=static_cast<int>(KeptBytes)&&onFast(std::span<const std::uint8_t>(k.bytes.data(),static_cast<std::size_t>(size)),k.from)){++handled;continue;}
            kept_.push_back(k);
        }
        return handled;
    }
    static bool IsPlayerList(std::span<const std::uint8_t> wire){return wire.size()>=4&&wire[0]=='N'&&wire[1]=='P'&&wire[2]=='L'&&wire[3]=='R';}
    template<class OnPlayer> unsigned DrainPlayer(OnPlayer&& onPlayer) {
        return DrainFast([&](std::span<const std::uint8_t> wire,const sockaddr_in& from){if(!IsPlayerList(wire))return false;onPlayer(wire,from);return true;});
    }
    std::size_t KeptCount() const {return kept_.size();}
    int ReceiveNow(sockaddr_in& from,std::span<std::uint8_t> buffer) {
        // Control frames on a punched path can exceed the gameplay MTU. Consume them
        // on this same socket before applying the ordinary signed gameplay source gate.
        auto storage=directFilter_?std::span<std::uint8_t>(directBuffer_):buffer;
        int size=sizeof(from),n{};
        for(unsigned consumed=0;;++consumed){
            size=sizeof(from);
            n=recvfrom(socket_,reinterpret_cast<char*>(storage.data()),static_cast<int>(storage.size()),0,
                       reinterpret_cast<sockaddr*>(&from),&size);
            if(n<0||!directFilter_)break;
            const auto bytes=static_cast<std::size_t>(n);
            if(size==sizeof(from)&&from.sin_family==AF_INET&&directFilter_(from,storage.first(bytes))){
                if(consumed>=31)return -1;
                continue;
            }
            if(bytes>buffer.size())return 0;
            std::copy_n(storage.begin(),bytes,buffer.begin());break;
        }
        if(n==SOCKET_ERROR) {
            const auto error=WSAGetLastError();
            if(error==WSAEMSGSIZE||error==WSAECONNRESET)return 0;
            return -1;
        }
        if(gated_){
            const bool sameIp=admitted_.sin_family==AF_INET&&from.sin_addr.s_addr==admitted_.sin_addr.s_addr;
            const bool pinned=sameIp&&admitted_.sin_port&&from.sin_port==admitted_.sin_port;
            if(n<4||size!=sizeof(from)||from.sin_family!=AF_INET||!from.sin_port||
               !rates_.Allow(ntohl(from.sin_addr.s_addr),GetTickCount64(),pinned)||!sameIp||
               (admitted_.sin_port?!pinned:n!=static_cast<int>(WireBytes)))return 0;
        }
        return n;
    }
};
struct IgnoreRules {void operator()(const HostRules&) const {}};
struct IgnoreExtra {bool operator()(std::span<const std::uint8_t>,const sockaddr_in&) const {return false;}};
// One pass of the network loop. Reads are bounded so a flood can't hold the thread.
template<class Fresh,class Transmit,class OnRules=IgnoreRules,class OnExtra=IgnoreExtra,class Peer=const Address&> void Pump(Udp& udp,const Signer& signer,Peer&& peer,Session& session,JoinLatch* latch,NetCounters& net,
    std::uint64_t now,bool active,const BoardState& board,Fresh&& fresh,Transmit&& transmit,const Progress& progress={},const HostRules* offer=nullptr,OnRules&& onRules=OnRules{},EnemyBook* enemies=nullptr,FriendBook* friends=nullptr,OnExtra&& onExtra=OnExtra{}) {
    auto send=[&](const Message& m) {
        const auto wire=signer.Sign(m);
        if(transmit(std::span<const std::uint8_t>(wire)))net.sent.fetch_add(1);
        else net.sendFailed.fetch_add(1);
    };
    std::array<std::uint8_t,(std::max)(RulesWireBytes+1,std::size_t{1280})> buffer{};
    constexpr int receiveBudget=256;
    for(int i=0;i<receiveBudget;++i) {
        sockaddr_in from{};
        const int size=udp.Receive(from,buffer);
        if(size<0)break;
        const auto bytes=static_cast<std::size_t>(size);
        if(bytes<4||bytes>buffer.size()){net.badSize.fetch_add(1);continue;}
        const std::span<const std::uint8_t> wire(buffer.data(),bytes);
        if(!peer.Accept(from,wire,signer,session)){net.wrongPeer.fetch_add(1);continue;}
        if(onExtra(wire,from))continue;
        if(bytes!=WireBytes && bytes!=RulesWireBytes && bytes!=EnemyWireBytes && bytes!=FriendWireBytes){net.badSize.fetch_add(1);continue;}
        if(!signer.Authentic(wire)){net.badMac.fetch_add(1);continue;}
        if(bytes==RulesWireBytes) {
            std::uint64_t sender{},receiver{},id{};
            HostRules rules;
            if(!DecodeRules(wire.first(RulesPayloadBytes),sender,receiver,id,rules)){net.badForm.fetch_add(1);continue;}
            net.received.fetch_add(1);
            if(session.AcceptRules(sender,receiver,id))onRules(rules);
            continue;
        }
        if(bytes==EnemyWireBytes) {
            EnemyPage page;
            if(!DecodeEnemies(wire.first(EnemyPayloadBytes),page)){net.badForm.fetch_add(1);continue;}
            net.received.fetch_add(1);
            if(page.receiver!=session.Boot() || page.sender!=session.PeerBoot()){++session.stale;continue;}
            if(enemies)enemies->Receive(page,now);
            continue;
        }
        if(bytes==FriendWireBytes) {
            FriendPage page;
            if(!DecodeFriend(wire.first(FriendPayloadBytes),page)){net.badForm.fetch_add(1);continue;}
            net.received.fetch_add(1);
            if(page.receiver!=session.Boot() || page.sender!=session.PeerBoot()){++session.stale;continue;}
            if(friends)friends->Receive(page,now);
            continue;
        }
        Message m;
        if(!Decode(wire.first(PayloadBytes),m)){net.badForm.fetch_add(1);continue;}
        net.received.fetch_add(1);
        session.Receive(m,now,latch,fresh,send);
    }
    if(!peer.value.sin_port)return;
    session.Tick(now,active,board,latch,send,progress);
    if(offer && session.RulesDue(now)) {
        const auto wire=signer.SignRules(session.GetRole(),session.Boot(),session.PeerBoot(),*offer);
        if(transmit(std::span<const std::uint8_t>(wire)))net.sent.fetch_add(1);
        else net.sendFailed.fetch_add(1);
    }
    EnemyPage page,guestDeaths;
    if(enemies && enemies->Build(now,session.PeerPresent(now) && !session.SameRole(),session.Boot(),session.PeerBoot(),page,&guestDeaths)) {
        const auto wire=signer.SignEnemies(page);
        if(transmit(std::span<const std::uint8_t>(wire)))net.sent.fetch_add(1);
        else net.sendFailed.fetch_add(1);
        if(guestDeaths.count){
            const auto proof=signer.SignEnemies(guestDeaths);
            if(transmit(std::span<const std::uint8_t>(proof)))net.sent.fetch_add(1);
            else net.sendFailed.fetch_add(1);
        }
    }
    FriendPage friendPage;
    if(friends && friends->Build(now,session.PeerPresent(now) && !session.SameRole(),session.Boot(),session.PeerBoot(),friendPage)) {
        const auto wire=signer.SignFriend(friendPage);
        if(transmit(std::span<const std::uint8_t>(wire)))net.sent.fetch_add(1);
        else net.sendFailed.fetch_add(1);
    }
}
}
