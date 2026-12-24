#pragma once
#include "../../join-run/source_rate.hpp"
#include "../../join-run/join_observation.hpp"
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
#include "run_socket_trace.hpp"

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
    bool Accept(const sockaddr_in& from,std::span<const std::uint8_t>,const Signer&,const Session&,RunSocketTrace::Row* row=nullptr) const {
        if(Same(from))return true;
        if(row)row->Reject(RunSocketTrace::Source);
        return false;
    }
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
    bool Accept(const sockaddr_in& from,std::span<const std::uint8_t> wire,const Signer& signer,const Session& session,
                RunSocketTrace::Row* row=nullptr) {
        using T=RunSocketTrace;
        const auto reject=[&](T::Reason why){if(row)row->Reject(why);return false;};
        if(value.sin_family!=AF_INET||from.sin_family!=AF_INET||!from.sin_port||from.sin_addr.s_addr!=value.sin_addr.s_addr)
            return reject(T::Source);
        if(Ready())return value.sin_port==from.sin_port||reject(T::Port);
        if(session.GetRole()!=Role::Host)return reject(T::RoleMismatch);
        if(wire.size()!=WireBytes)return reject(T::Size);
        if(!signer.Authentic(wire))return reject(T::Mac);
        Message hello{};
        if(!Decode(wire.first(PayloadBytes),hello))return reject(T::Form);
        if(hello.type!=Type::Hello)return reject(T::NeedHello);
        if(hello.role!=Role::Join)return reject(T::RoleMismatch);
        if(hello.receiver&&hello.receiver!=session.Boot())return reject(T::Receiver);
        value.sin_port=from.sin_port;
        return true;
    }
};
inline Address AnyAddress(unsigned port){
    if(!port||port>65535)throw std::runtime_error("port");
    Address out;
    out.value.sin_family=AF_INET;out.value.sin_port=htons(static_cast<u_short>(port));
    out.value.sin_addr.s_addr=INADDR_ANY;
    return out;
}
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
    decltype(&GetTickCount64) readClock_;
public:
    static constexpr std::size_t KeptMax=4096,KeptBytes=1280; // r66
    struct Kept {std::uint64_t readAt{};sockaddr_in from{};int size{};std::array<std::uint8_t,KeptBytes> bytes{};};
private:
    using DirectFilter=bool(*)(const sockaddr_in&,std::span<const std::uint8_t>,std::uint64_t);
    DirectFilter directFilter_{};
    std::array<std::uint8_t,8192> directBuffer_{};
    WSAEVENT readable_{WSA_INVALID_EVENT};
    std::deque<Kept> kept_;
    native_join::ingress::SourceRate rates_;
    sockaddr_in admitted_{};
    bool gated_{};
    std::uint64_t OldestPendingRead()const{
        auto oldest=kept_.empty()?0ull:kept_.front().readAt;
        if(nr_netsim::On()){
            const auto delayed=nr_netsim::queue.OldestRead();
            if(delayed&&(!oldest||delayed<oldest))oldest=delayed;
        }
        return oldest;
    }
public:
    // Only the network worker calls this, after Pump returns. Another read
    // can still share this tick. A bounded pass may also leave older reads
    // in either queue, including several with the same timestamp.
    std::uint64_t ProcessedThrough()const{
        const auto now=readClock_(),pending=OldestPendingRead();
        const auto firstOpen=pending&&pending<now?pending:now;
        return firstOpen?firstOpen-1:0;
    }
    // Cover the read itself, the idle queue and the entire authentication
    // pass. A subsequent pass cannot move an older queued read past expiry.
    struct ReceivePass {
        Udp& udp;
        EnemyBook* book;
        ReceivePass(Udp& socket,EnemyBook* roster):udp(socket),book(roster){
            if(book&&!book->pendingReceive.load())book->pendingReceive=GetTickCount64();
        }
        ~ReceivePass(){
            if(!book)return;
            book->pendingReceive=udp.OldestPendingRead();
        }
    };
    RunSocketTrace trace;
    SOCKET NativeSocket() const {return socket_;}
    void DirectFilterForSocket(DirectFilter fn){directFilter_=fn;}
    void DiscardPending(){
        for(const auto& k:kept_)
            trace.Message({k.bytes.data(),static_cast<std::size_t>(k.size)}).Reject(RunSocketTrace::PairReset);
        kept_.clear();
    }
    void SelectIngress(const Address* peer,std::uint32_t epoch,bool paired){
        if(bool(trace.active)!=paired||(paired&&trace.Current().epoch!=epoch))DiscardPending();
        Ingress(peer);
        trace.Select(epoch,paired);
    }
    void Ingress(const Address* peer) {
        gated_=true;
        const auto next=peer?peer->value:sockaddr_in{};
        if(next.sin_addr.s_addr!=admitted_.sin_addr.s_addr||next.sin_port!=admitted_.sin_port)DiscardPending();
        admitted_=next;
    }
    explicit Udp(const Address& bindTo,decltype(&GetTickCount64) clock=GetTickCount64):readClock_(clock) {
        socket_=socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);
        if(socket_==INVALID_SOCKET)throw std::runtime_error("socket");
        // r97 reserves room for bursts of pending frame, action and spawn datagrams.
        const int receiveBytes=1024*1024;
        if(setsockopt(socket_,SOL_SOCKET,SO_RCVBUF,reinterpret_cast<const char*>(&receiveBytes),sizeof(receiveBytes))){
            closesocket(socket_);socket_=INVALID_SOCKET;throw std::runtime_error("receive buffer");
        }
        BOOL exclusive=TRUE;u_long nonblocking=1;BOOL reset=FALSE;DWORD returned{};
        const auto bindGame=[&]{
            const int rc=bind(socket_,reinterpret_cast<const sockaddr*>(&bindTo.value),sizeof(bindTo.value));
            if(native_join::join_observation::enabled)
                native_join::join_observation::Note(native_join::join_observation::Punch,"bind",0,ntohs(bindTo.value.sin_port),0,rc?WSAGetLastError():0);
            return rc;
        };
        if(setsockopt(socket_,SOL_SOCKET,SO_EXCLUSIVEADDRUSE,reinterpret_cast<const char*>(&exclusive),sizeof(exclusive))
            || bindGame()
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
    int Receive(sockaddr_in& from,std::span<std::uint8_t> buffer,std::uint64_t* readAt=nullptr) {
        if(!kept_.empty()){ // r66: datagrams the idle wait read first, in arrival order
            const auto& k=kept_.front();from=k.from;int size=k.size;
            if(size>static_cast<int>(buffer.size()))size=0;
            else std::copy_n(k.bytes.data(),size,buffer.data());
            if(readAt)*readAt=k.readAt;
            kept_.pop_front();return size;
        }
        if(nr_netsim::On()){
            std::uint64_t stamp{};
            const int size=nr_netsim::queue.Receive(from,buffer,[&](sockaddr_in& f,std::span<std::uint8_t> b){
                return ReceiveNow(f,b,&stamp);
            },0,&stamp);
            if(size>=0&&readAt)*readAt=stamp;
            return size;
        }
        return ReceiveNow(from,buffer,readAt);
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
            Kept k{};const int size=ReceiveNow(k.from,k.bytes,&k.readAt);
            if(size<0)break;
            if(size<4||size>static_cast<int>(k.bytes.size()))continue;
            k.size=size;
            if(size>=4&&size<=static_cast<int>(KeptBytes)&&onFast(std::span<const std::uint8_t>(k.bytes.data(),static_cast<std::size_t>(size)),k.from)){++handled;continue;}
            kept_.push_back(k);
        }
        return handled;
    }
    // The ingress gate admits a candidate Hello from the paired IP before we
    // know its return port. Only Pump can authenticate it and pin that port.
    template<class OnFast> unsigned DrainPaired(const PairedRunAddress& peer,OnFast&& onFast,bool* writable=nullptr,EnemyBook* roster=nullptr) {
        const ReceivePass pass(*this,roster);
        return DrainFast([&](auto bytes,const sockaddr_in& from){
            if(!peer.Ready()){++trace.Current().queuedForProof;return false;}
            if(!peer.Same(from)||!onFast(bytes,from))return false;
            ++trace.Message(bytes).routed;return true;
        },writable);
    }
    static bool IsPlayerList(std::span<const std::uint8_t> wire){return wire.size()>=4&&wire[0]=='N'&&wire[1]=='P'&&wire[2]=='L'&&wire[3]=='R';}
    template<class OnPlayer> unsigned DrainPlayer(OnPlayer&& onPlayer) {
        return DrainFast([&](std::span<const std::uint8_t> wire,const sockaddr_in& from){if(!IsPlayerList(wire))return false;onPlayer(wire,from);return true;});
    }
    std::size_t KeptCount() const {return kept_.size();}
    int ReceiveNow(sockaddr_in& from,std::span<std::uint8_t> buffer,std::uint64_t* readAt=nullptr) {
        // Control frames on a punched path can exceed the gameplay MTU. Consume them
        // on this same socket before applying the ordinary signed gameplay source gate.
        auto storage=directFilter_?std::span<std::uint8_t>(directBuffer_):buffer;
        int size=sizeof(from),n{};
        std::uint64_t stamp{};
        for(unsigned consumed=0;;++consumed){
            size=sizeof(from);
            n=recvfrom(socket_,reinterpret_cast<char*>(storage.data()),static_cast<int>(storage.size()),0,
                       reinterpret_cast<sockaddr*>(&from),&size);
            // One stamp per successful read, including every consumed envelope.
            // Logging, classification and the caller's output choice cannot move it.
            stamp=n>=0?readClock_():0;
            native_join::join_observation::Raw(native_join::join_observation::Punch,from,n,stamp);
            if(n<0)break;
            if(readAt)*readAt=stamp;
            auto& row=trace.Message(storage.first(static_cast<std::size_t>(n)));
            ++row.received;
            if(!directFilter_)break;
            const auto bytes=static_cast<std::size_t>(n);
            if(size==sizeof(from)&&from.sin_family==AF_INET&&directFilter_(from,storage.first(bytes),stamp)){
                ++row.routed;
                if(consumed>=31)return -1;
                continue;
            }
            if(bytes>buffer.size()){
                native_join::join_observation::Drop(native_join::join_observation::Punch,"drop_buffer");
                row.Reject(RunSocketTrace::Size);return 0;
            }
            std::copy_n(storage.begin(),bytes,buffer.begin());break;
        }
        if(n==SOCKET_ERROR) {
            const auto error=WSAGetLastError();
            if(error==WSAEMSGSIZE){
                auto& row=trace.Current().rows[RunSocketTrace::Other];++row.received;row.Reject(RunSocketTrace::Size);return 0;
            }
            if(error==WSAECONNRESET)return 0;
            return -1;
        }
        if(gated_){
            const bool sameIp=admitted_.sin_family==AF_INET&&from.sin_addr.s_addr==admitted_.sin_addr.s_addr;
            const bool pinned=sameIp&&admitted_.sin_port&&from.sin_port==admitted_.sin_port;
            using T=RunSocketTrace;
            const auto reject=[&](T::Reason why){
                namespace log=native_join::join_observation;
                if(log::attempt)log::Drop(log::Punch,why==T::Size?"drop_size":why==T::Source?"drop_source":
                    why==T::Rate?"drop_rate":why==T::NoPair?"drop_no_pair":"drop_port",
                    ntohl(from.sin_addr.s_addr),ntohs(from.sin_port));
                trace.Message(storage.first(static_cast<std::size_t>(n))).Reject(why);return 0;
            };
            if(n<4)return reject(T::Size);
            if(size!=sizeof(from)||from.sin_family!=AF_INET||!from.sin_port)return reject(T::Source);
            if(!rates_.Allow(ntohl(from.sin_addr.s_addr),stamp,pinned))return reject(T::Rate);
            if(admitted_.sin_family!=AF_INET)return reject(T::NoPair);
            if(!sameIp)return reject(T::Source);
            if(admitted_.sin_port&&!pinned)return reject(T::Port);
            if(!admitted_.sin_port&&n!=static_cast<int>(WireBytes))return reject(T::Size);
        }
        return n;
    }
};
struct IgnoreRules {void operator()(const HostRules&) const {}};
struct IgnoreExtra {bool operator()(std::span<const std::uint8_t>,const sockaddr_in&,std::uint64_t) const {return false;}};
// One pass of the network loop. Reads are bounded so a flood can't hold the thread.
template<class Fresh,class Transmit,class OnRules=IgnoreRules,class OnExtra=IgnoreExtra,class Peer=const Address&> void Pump(Udp& udp,const Signer& signer,Peer&& peer,Session& session,JoinLatch* latch,NetCounters& net,
    std::uint64_t now,bool active,const BoardState& board,Fresh&& fresh,Transmit&& transmit,const Progress& progress={},const HostRules* offer=nullptr,OnRules&& onRules=OnRules{},EnemyBook* enemies=nullptr,FriendBook* friends=nullptr,OnExtra&& onExtra=OnExtra{}) {
    using T=RunSocketTrace;
    auto sendWire=[&](std::span<const std::uint8_t> wire){
        const bool ok=transmit(wire);
        udp.trace.Message(wire).Sent(ok);
        if(ok)net.sent.fetch_add(1);
        else net.sendFailed.fetch_add(1);
    };
    auto send=[&](const Message& m) {
        const auto wire=signer.Sign(m);
        sendWire(wire);
    };
    std::array<std::uint8_t,(std::max)(RulesWireBytes+1,std::size_t{1280})> buffer{};
    constexpr int receiveBudget=256;
    {
    const Udp::ReceivePass pass(udp,enemies);
    for(int i=0;i<receiveBudget;++i) {
        sockaddr_in from{};
        std::uint64_t readAt{};
        const int size=udp.Receive(from,buffer,&readAt);
        if(size<0)break;
        const auto bytes=static_cast<std::size_t>(size);
        if(bytes<4||bytes>buffer.size()){net.badSize.fetch_add(1);continue;}
        const std::span<const std::uint8_t> wire(buffer.data(),bytes);
        auto& row=udp.trace.Message(wire);
        const bool learning=!peer.value.sin_port;
        if(!peer.Accept(from,wire,signer,session,&row)){net.wrongPeer.fetch_add(1);continue;}
        if(learning&&peer.value.sin_port)++udp.trace.Current().learnedPort;
        if(onExtra(wire,from,readAt)){++row.routed;continue;}
        if(bytes!=WireBytes && bytes!=RulesWireBytes && bytes!=EnemyWireBytes && bytes!=FriendWireBytes){row.Reject(T::Size);net.badSize.fetch_add(1);continue;}
        if(!signer.Authentic(wire)){row.Reject(T::Mac);net.badMac.fetch_add(1);continue;}
        if(bytes==RulesWireBytes) {
            std::uint64_t sender{},receiver{},id{};
            HostRules rules;
            if(!DecodeRules(wire.first(RulesPayloadBytes),sender,receiver,id,rules)){row.Reject(T::Form);net.badForm.fetch_add(1);continue;}
            net.received.fetch_add(1);
            if(session.AcceptRules(sender,receiver,id)){++row.accepted;onRules(rules);}
            else row.Reject(session.GetRole()!=Role::Join?T::RoleMismatch:receiver!=session.Boot()?T::Receiver:T::Stale);
            continue;
        }
        if(bytes==EnemyWireBytes) {
            EnemyPage page;
            if(!DecodeEnemies(wire.first(EnemyPayloadBytes),page)){row.Reject(T::Form);net.badForm.fetch_add(1);continue;}
            net.received.fetch_add(1);
            if(page.receiver!=session.Boot() || page.sender!=session.PeerBoot()){
                row.Reject(page.receiver!=session.Boot()?T::Receiver:T::Stale);++session.stale;continue;
            }
            ++row.accepted;
            if(enemies)enemies->Receive(page,now,readAt);
            continue;
        }
        if(bytes==FriendWireBytes) {
            FriendPage page;
            if(!DecodeFriend(wire.first(FriendPayloadBytes),page)){row.Reject(T::Form);net.badForm.fetch_add(1);continue;}
            net.received.fetch_add(1);
            if(page.receiver!=session.Boot() || page.sender!=session.PeerBoot()){
                row.Reject(page.receiver!=session.Boot()?T::Receiver:T::Stale);++session.stale;continue;
            }
            ++row.accepted;
            if(friends)friends->Receive(page,now);
            continue;
        }
        Message m;
        if(!Decode(wire.first(PayloadBytes),m)){row.Reject(T::Form);net.badForm.fetch_add(1);continue;}
        net.received.fetch_add(1);
        const auto ignored=session.ignored,stale=session.stale,replays=session.replays;
        session.Receive(m,now,latch,fresh,send);
        if(session.ignored!=ignored)row.Reject(m.role==session.GetRole()?T::RoleMismatch:T::Ignored);
        else if(session.stale!=stale)row.Reject(m.receiver!=session.Boot()?T::Receiver:T::Stale);
        else if(session.replays!=replays)row.Reject(T::Replay);
        else ++row.accepted;
    }
    }
    if(!peer.value.sin_port)return;
    session.Tick(now,active,board,latch,send,progress);
    if(offer && session.RulesDue(now)) {
        const auto wire=signer.SignRules(session.GetRole(),session.Boot(),session.PeerBoot(),*offer);
        sendWire(wire);
    }
    EnemyPage page,guestDeaths;
    if(enemies && enemies->Build(now,session.PeerPresent(now) && !session.SameRole(),session.Boot(),session.PeerBoot(),page,&guestDeaths,session.SupportsPairOwner())) {
        const auto wire=signer.SignEnemies(page);
        sendWire(wire);
        if(guestDeaths.count){
            const auto proof=signer.SignEnemies(guestDeaths);
            sendWire(proof);
        }
    }
    FriendPage friendPage;
    if(friends && friends->Build(now,session.PeerPresent(now) && !session.SameRole(),session.Boot(),session.PeerBoot(),friendPage)) {
        const auto wire=signer.SignFriend(friendPage);
        sendWire(wire);
    }
}
}
