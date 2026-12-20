#pragma once
// Combined dev16 join-code handshake (research/join-flow FINDINGS.md C.4; proven in the solo probe on 2026-11-09):
// ephemeral ECDH P-256 bound to a 10-character code through HKDF-SHA256. The joiner proves the code first; the host
// answers only a correct proof, rate-limits wrong ones and changes the code after ten. dev15 adds each side's bridge
// port to Hello and Challenge (inside the transcript) and accepts only private addresses (LAN, Tailscale, loopback).
// Pure logic over byte buffers and an injected clock, so the tests drive it without sockets. Windows CNG only.
#include <winsock2.h>
#include <windows.h>
#include <bcrypt.h>
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <deque>
#include <initializer_list>
#include <memory>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace join_flow {
using Bytes32=std::array<std::uint8_t,32>;
using Nonce=std::array<std::uint8_t,16>;
using PublicKey=std::array<std::uint8_t,64>;
using Code=std::array<char,10>;
using Span=std::span<const std::uint8_t>;

inline constexpr std::uint32_t ProbeBuild=0x3631564a; // "JV16": Combined dev16; another build is refused with a clear reason
inline constexpr char CodeAlphabet[]="0123456789ABCDEFGHJKMNPQRSTVWXYZ"; // Crockford base32
inline constexpr std::uint64_t CodeLifetimeMs=10*60*1000,PendingMs=5000,FailureWindowMs=60*1000;
inline constexpr std::size_t FailuresPerWindow=3,FailuresBeforeNewCode=10;
// dev16, JoinCode=off (testing only): both sides use this fixed code and the host's never expires. The exchange still
// makes a fresh session key, but anyone on the private network who knows the code is off can pair.
inline constexpr Code OpenCode{'0','0','0','0','0','0','0','0','0','0'};
inline constexpr std::uint64_t RetransmitMs=500,ClientTimeoutMs=5000;

struct CryptoError:std::runtime_error {using std::runtime_error::runtime_error;};

inline Span Text(std::string_view s) {return {reinterpret_cast<const std::uint8_t*>(s.data()),s.size()};}
inline void Random(void* out,std::size_t n) {
    if(BCryptGenRandom(nullptr,static_cast<PUCHAR>(out),static_cast<ULONG>(n),BCRYPT_USE_SYSTEM_PREFERRED_RNG)<0)
        throw CryptoError("random");
}
// SHA-256 when key is empty, HMAC-SHA256 otherwise.
inline Bytes32 Sha(Span key,std::initializer_list<Span> parts) {
    // Windows provides these immutable algorithm handles. Each packet has a private hash.
    const auto algorithm=key.empty()?BCRYPT_SHA256_ALG_HANDLE:BCRYPT_HMAC_SHA256_ALG_HANDLE;
    BCRYPT_HASH_HANDLE hash{};Bytes32 out{};
    bool ok=BCryptCreateHash(algorithm,&hash,nullptr,0,key.empty()?nullptr:const_cast<PUCHAR>(key.data()),static_cast<ULONG>(key.size()),0)>=0;
    for(const auto part:parts)
        if(!part.empty()) ok=ok && BCryptHashData(hash,const_cast<PUCHAR>(part.data()),static_cast<ULONG>(part.size()),0)>=0;
    ok=ok && BCryptFinishHash(hash,out.data(),static_cast<ULONG>(out.size()),0)>=0;
    if(hash) BCryptDestroyHash(hash);
    if(!ok) throw CryptoError("sha256");
    return out;
}
inline bool Same(const Bytes32& a,const Bytes32& b) {
    std::uint8_t difference=0;
    for(std::size_t i=0;i<a.size();++i) difference|=static_cast<std::uint8_t>(a[i]^b[i]);
    return difference==0;
}

// One ephemeral P-256 key. Agree() returns the shared x coordinate big-endian.
class Ephemeral {
    BCRYPT_ALG_HANDLE algorithm_{};BCRYPT_KEY_HANDLE key_{};PublicKey public_{};
    void Close() {if(key_) BCryptDestroyKey(key_);if(algorithm_) BCryptCloseAlgorithmProvider(algorithm_,0);key_={};algorithm_={};}
public:
    Ephemeral() {
        std::array<std::uint8_t,sizeof(BCRYPT_ECCKEY_BLOB)+64> blob{};ULONG written=0;
        const bool ok=BCryptOpenAlgorithmProvider(&algorithm_,BCRYPT_ECDH_P256_ALGORITHM,nullptr,0)>=0
            && BCryptGenerateKeyPair(algorithm_,&key_,256,0)>=0 && BCryptFinalizeKeyPair(key_,0)>=0
            && BCryptExportKey(key_,nullptr,BCRYPT_ECCPUBLIC_BLOB,blob.data(),static_cast<ULONG>(blob.size()),&written,0)>=0
            && written==blob.size();
        BCRYPT_ECCKEY_BLOB header{};
        if(ok) std::memcpy(&header,blob.data(),sizeof(header));
        if(!ok || header.dwMagic!=BCRYPT_ECDH_PUBLIC_P256_MAGIC || header.cbKey!=32) {Close();throw CryptoError("ecdh key");}
        std::memcpy(public_.data(),blob.data()+sizeof(header),public_.size());
    }
    ~Ephemeral() {Close();}
    Ephemeral(const Ephemeral&)=delete;
    Ephemeral& operator=(const Ephemeral&)=delete;
    const PublicKey& Public() const {return public_;}
    bool Agree(const PublicKey& peer,Bytes32& shared) const {
        std::array<std::uint8_t,sizeof(BCRYPT_ECCKEY_BLOB)+64> blob{};
        const BCRYPT_ECCKEY_BLOB header{BCRYPT_ECDH_PUBLIC_P256_MAGIC,32};
        std::memcpy(blob.data(),&header,sizeof(header));std::memcpy(blob.data()+sizeof(header),peer.data(),peer.size());
        BCRYPT_KEY_HANDLE other{};BCRYPT_SECRET_HANDLE secret{};ULONG written=0;
        // Import rejects points that are not on the curve.
        bool ok=BCryptImportKeyPair(algorithm_,nullptr,BCRYPT_ECCPUBLIC_BLOB,&other,blob.data(),static_cast<ULONG>(blob.size()),0)>=0
            && BCryptSecretAgreement(key_,other,&secret,0)>=0
            && BCryptDeriveKey(secret,BCRYPT_KDF_RAW_SECRET,nullptr,shared.data(),static_cast<ULONG>(shared.size()),&written,0)>=0
            && written==shared.size();
        if(secret) BCryptDestroySecret(secret);
        if(other) BCryptDestroyKey(other);
        if(ok) std::reverse(shared.begin(),shared.end()); // CNG hands the raw secret back little-endian
        return ok;
    }
};

inline Code NewCode() {
    std::array<std::uint8_t,10> random{};Random(random.data(),random.size());
    Code code{};
    for(std::size_t i=0;i<code.size();++i) code[i]=CodeAlphabet[random[i]&31]; // 256/32: every symbol equally likely
    return code;
}
inline std::string ShowCode(const Code& code) {
    return std::string(code.begin(),code.begin()+5)+"-"+std::string(code.begin()+5,code.end());
}
// Accepts lower case, dashes and spaces; reads O as 0 and I/L as 1 (Crockford).
inline std::optional<Code> ParseCode(std::string_view text) {
    Code code{};std::size_t n=0;
    for(char c:text) {
        if(c=='-' || c==' ') continue;
        if(c>='a' && c<='z') c=static_cast<char>(c-'a'+'A');
        if(c=='O') c='0';
        if(c=='I' || c=='L') c='1';
        if(!std::strchr(CodeAlphabet,c) || c=='\0' || n>=code.size()) return std::nullopt;
        code[n++]=c;
    }
    if(n!=code.size()) return std::nullopt;
    return code;
}

enum class PeerScope { PrivateNetwork, DirectUnicast };

struct Endpoint {
    std::uint32_t ip{};std::uint16_t port{}; // host byte order
    bool operator==(const Endpoint&) const=default;
    bool Loopback() const {return (ip>>24)==127;}
    // Legacy bridge, configuration and address listings keep their original private-network scope.
    bool Private() const {return (ip>>24)==127||(ip>>24)==10||(ip>>20)==0xac1||(ip>>16)==0xc0a8||(ip>>22)==0x191;}
    bool Unicast() const {const auto first=ip>>24;return port && first>0 && first<224;}
    bool Allowed(PeerScope scope) const {return scope==PeerScope::DirectUnicast?Unicast():port&&Private();}
    bool JoinTarget() const {return Unicast() && port<=65533;}
    Endpoint ControlEndpoint() const {return JoinTarget()?Endpoint{ip,static_cast<std::uint16_t>(port+2)}:Endpoint{};}
};

enum class Type:std::uint8_t {Hello=1,Challenge=2,Proof=3,Accept=4,Reject=5};
enum class Reason:std::uint8_t {None=0,WrongCode=1,RateLimited=2,Busy=3,BuildMismatch=4,NotHosting=5};
inline const char* ReasonText(Reason r) {
    switch(r) {
    case Reason::WrongCode:return "wrong code";
    case Reason::RateLimited:return "too many wrong codes, wait a minute";
    case Reason::Busy:return "the host is busy with another friend";
    case Reason::BuildMismatch:return "different probe builds";
    case Reason::NotHosting:return "the host is not hosting (or the code expired)";
    default:return "rejected";
    }
}
struct Hello {std::uint32_t build{};std::uint16_t bridgePort{};Nonce clientNonce{};PublicKey clientKey{};};
struct Challenge {std::uint64_t session{};std::uint16_t bridgePort{};Nonce clientNonce{},hostNonce{};PublicKey hostKey{};};
struct Proof {std::uint64_t session{};Bytes32 mac{};};
struct Accept {std::uint64_t session{};Bytes32 mac{};};
struct Reject {std::uint64_t session{};Reason reason{};std::uint32_t retryAfterSeconds{};};
using Message=std::variant<Hello,Challenge,Proof,Accept,Reject>;
using Datagram=std::vector<std::uint8_t>;

namespace wire {
inline constexpr std::uint8_t Magic[4]={'N','R','J','P'};
inline constexpr std::uint8_t Version=2; // dev15: bridge ports
inline constexpr std::size_t HelloSize=8+4+4+16+64,ChallengeSize=8+8+4+16+16+64,ProofSize=8+8+32,AcceptSize=8+8+32,RejectSize=8+8+4+4;
struct Writer {
    Datagram out;
    explicit Writer(Type t) {out.insert(out.end(),Magic,Magic+4);out.push_back(Version);out.push_back(static_cast<std::uint8_t>(t));out.push_back(0);out.push_back(0);}
    template<std::size_t N> void Put(const std::array<std::uint8_t,N>& a) {out.insert(out.end(),a.begin(),a.end());}
    void Put(std::uint64_t v,int bytes) {for(int i=0;i<bytes;++i) out.push_back(static_cast<std::uint8_t>(v>>(8*i)));}
};
struct Reader {
    Span in;std::size_t at=8;
    template<std::size_t N> void Get(std::array<std::uint8_t,N>& a) {std::memcpy(a.data(),in.data()+at,N);at+=N;}
    std::uint64_t Get(int bytes) {std::uint64_t v=0;for(int i=0;i<bytes;++i) v|=static_cast<std::uint64_t>(in[at+i])<<(8*i);at+=bytes;return v;}
};
}
inline Datagram Encode(const Message& message) {
    return std::visit([](const auto& m) {
        using T=std::decay_t<decltype(m)>;
        if constexpr(std::is_same_v<T,Hello>) {wire::Writer w(Type::Hello);w.Put(m.build,4);w.Put(m.bridgePort,2);w.Put(0,2);w.Put(m.clientNonce);w.Put(m.clientKey);return w.out;}
        else if constexpr(std::is_same_v<T,Challenge>) {wire::Writer w(Type::Challenge);w.Put(m.session,8);w.Put(m.bridgePort,2);w.Put(0,2);w.Put(m.clientNonce);w.Put(m.hostNonce);w.Put(m.hostKey);return w.out;}
        else if constexpr(std::is_same_v<T,Proof>) {wire::Writer w(Type::Proof);w.Put(m.session,8);w.Put(m.mac);return w.out;}
        else if constexpr(std::is_same_v<T,Accept>) {wire::Writer w(Type::Accept);w.Put(m.session,8);w.Put(m.mac);return w.out;}
        else {wire::Writer w(Type::Reject);w.Put(m.session,8);w.Put(static_cast<std::uint8_t>(m.reason),1);w.Put(0,3);w.Put(m.retryAfterSeconds,4);return w.out;}
    },message);
}
inline std::optional<Message> Decode(Span in) {
    if(in.size()<8 || std::memcmp(in.data(),wire::Magic,4)!=0 || in[4]!=wire::Version || in[6] || in[7]) return std::nullopt;
    wire::Reader r{in};
    switch(static_cast<Type>(in[5])) {
    case Type::Hello: {if(in.size()!=wire::HelloSize) return std::nullopt;Hello m;m.build=static_cast<std::uint32_t>(r.Get(4));m.bridgePort=static_cast<std::uint16_t>(r.Get(2));if(r.Get(2)) return std::nullopt;r.Get(m.clientNonce);r.Get(m.clientKey);return m;}
    case Type::Challenge: {if(in.size()!=wire::ChallengeSize) return std::nullopt;Challenge m;m.session=r.Get(8);m.bridgePort=static_cast<std::uint16_t>(r.Get(2));if(r.Get(2)) return std::nullopt;r.Get(m.clientNonce);r.Get(m.hostNonce);r.Get(m.hostKey);return m;}
    case Type::Proof: {if(in.size()!=wire::ProofSize) return std::nullopt;Proof m;m.session=r.Get(8);r.Get(m.mac);return m;}
    case Type::Accept: {if(in.size()!=wire::AcceptSize) return std::nullopt;Accept m;m.session=r.Get(8);r.Get(m.mac);return m;}
    case Type::Reject: {
        if(in.size()!=wire::RejectSize) return std::nullopt;
        Reject m;m.session=r.Get(8);const auto reason=r.Get(1);if(r.Get(3)) return std::nullopt;m.retryAfterSeconds=static_cast<std::uint32_t>(r.Get(4));
        if(reason<1 || reason>5) return std::nullopt;m.reason=static_cast<Reason>(reason);return m;
    }
    default:return std::nullopt;
    }
}

struct Keys {Bytes32 client{},host{},session{};};
inline Bytes32 Transcript(std::uint32_t build,const Nonce& clientNonce,const PublicKey& clientKey,const Nonce& hostNonce,
                          const PublicKey& hostKey,std::uint64_t session,std::uint16_t clientPort,std::uint16_t hostPort) {
    std::array<std::uint8_t,4> b{},ports{};std::array<std::uint8_t,8> s{};
    for(int i=0;i<4;++i) b[i]=static_cast<std::uint8_t>(build>>(8*i));
    for(int i=0;i<8;++i) s[i]=static_cast<std::uint8_t>(session>>(8*i));
    ports={static_cast<std::uint8_t>(clientPort),static_cast<std::uint8_t>(clientPort>>8),static_cast<std::uint8_t>(hostPort),static_cast<std::uint8_t>(hostPort>>8)};
    return Sha({},{Text("NRJ-join-v2"),b,clientNonce,clientKey,hostNonce,hostKey,s,ports});
}
// The bridge's 16-byte encounter tag, derived from the session key (the INI used to carry it).
inline std::array<std::uint8_t,16> EncounterTag(const Bytes32& session) {
    const auto d=Sha(session,{Text("NoReturnOnline-encounter-tag-v1")});
    std::array<std::uint8_t,16> tag{};std::memcpy(tag.data(),d.data(),tag.size());return tag;
}
// HKDF-SHA256: salt bound to the code, input key material the ECDH secret, info the transcript hash.
inline Keys Derive(const Code& code,const Bytes32& shared,const Bytes32& info) {
    const auto salt=Sha({},{Text("NRJ-join-v1/code"),Text(std::string_view(code.data(),code.size()))});
    const auto prk=Sha(salt,{shared});
    const std::uint8_t one=1,two=2,three=3;
    Keys k;
    k.client=Sha(prk,{info,Span(&one,1)});
    k.host=Sha(prk,{k.client,info,Span(&two,1)});
    k.session=Sha(prk,{k.host,info,Span(&three,1)});
    return k;
}
inline Bytes32 ClientMac(const Keys& k,const Bytes32& info) {return Sha(k.client,{Text("client-proof"),info});}
inline Bytes32 HostMac(const Keys& k,const Bytes32& info) {return Sha(k.host,{Text("host-accept"),info});}
// A short value both screens can show; it reveals nothing useful about the key.
inline std::string Fingerprint(const Bytes32& session) {
    const auto d=Sha({},{Text("NRJ-fingerprint"),session});
    static constexpr char hex[]="0123456789abcdef";
    std::string out;
    for(int i=0;i<4;++i) {if(i==2) out+='-';out+=hex[d[i]>>4];out+=hex[d[i]&15];}
    return out;
}

class HostSession {
public:
    enum class State:std::uint8_t {Idle,Waiting,Connected,Expired};
    struct View {
        State state=State::Idle;std::string code,fingerprint,last;Endpoint peer{};
        std::size_t recentFailures=0,totalFailures=0,codesIssued=0,malformed=0;bool rateLimited=false;std::uint64_t retryAfterMs=0;
    };
    explicit HostSession(std::uint16_t bridgePort,std::uint32_t build=ProbeBuild,PeerScope scope=PeerScope::PrivateNetwork)
        :build_(build),bridgePort_(bridgePort),scope_(scope) {}
    void Start(std::uint64_t now) {Issue(now);state_=State::Waiting;view_.last="waiting for a friend";connected_={};}
    // Concurrent invite paths use the same private code and independent pending challenges.
    void Start(std::uint64_t now,const Code& invite) {Start(now);code_=invite;}
    void Stop() {state_=State::Idle;pending_.reset();code_={};view_.last="stopped";}
    void NewCode(std::uint64_t now) {if(state_!=State::Idle) Start(now);}
    void Tick(std::uint64_t now) {
        Prune(now);
        if(pending_ && now-pending_->at>=PendingMs) pending_.reset();
        if(state_==State::Waiting && now>=codeExpires_) {state_=State::Expired;pending_.reset();view_.last="code expired: press New code";}
    }
    std::optional<Datagram> OnDatagram(std::uint64_t now,Endpoint from,Span data) {
        Tick(now);
        const auto message=Decode(data);
        if(!message || !from.Allowed(scope_)) {++view_.malformed;return std::nullopt;}
        if(const auto* hello=std::get_if<Hello>(&*message)) return OnHello(now,from,*hello);
        if(const auto* proof=std::get_if<Proof>(&*message)) return OnProof(now,from,*proof);
        return std::nullopt;
    }
    View Status(std::uint64_t now) {
        Tick(now);
        View v=view_;v.state=state_;v.code=state_==State::Waiting?ShowCode(code_):std::string();
        v.recentFailures=failures_.size();v.rateLimited=Limited(now);
        v.retryAfterMs=v.rateLimited?failures_.front()+FailureWindowMs-now:0;
        if(state_==State::Connected) {v.peer=connected_.peer;v.fingerprint=Fingerprint(connected_.key);}
        return v;
    }
    bool SessionKey(Bytes32& out) const {if(state_!=State::Connected) return false;out=connected_.key;return true;}
    Endpoint PeerEndpoint() const {return connected_.peer;}
    std::uint16_t PeerBridgePort() const {return connected_.peerBridgePort;}
    const Code& CurrentCode() const {return code_;} // tests only
    void UseOpenCode(bool on) {open_=on;}            // JoinCode=off
    // Setup queues outstanding challenges outside the listener. All attempts
    // still use this listener's code lifetime and wrong-code limits.
    struct Pending {
        Endpoint from{};std::uint64_t at{};Challenge challenge{};Hello hello{};
    private:
        friend class HostSession;
        Keys keys{};Bytes32 info{};
    };
    std::optional<Pending> TakePending(){return std::exchange(pending_,std::nullopt);}
    std::optional<Datagram> Resume(std::uint64_t now,const Pending& p,const Proof& proof){
        Tick(now);
        if(state_!=State::Waiting||p.hello.build!=build_||now-p.at>=PendingMs)return std::nullopt;
        if(Limited(now))return Refuse(proof.session,Reason::RateLimited);
        pending_=p;
        return OnProof(now,p.from,proof);
    }
private:
    struct Connected {Endpoint peer{};std::uint64_t session=0;Bytes32 key{};Datagram accept;std::uint16_t peerBridgePort=0;};
    std::uint32_t build_;std::uint16_t bridgePort_;PeerScope scope_;State state_=State::Idle;Code code_{};std::uint64_t codeExpires_=0;bool open_=false;
    std::optional<Pending> pending_;Connected connected_{};std::deque<std::uint64_t> failures_;View view_{};
    void Issue(std::uint64_t now) {
        code_=open_?OpenCode:join_flow::NewCode();codeExpires_=open_?~std::uint64_t{}:now+CodeLifetimeMs;
        pending_.reset();view_.totalFailures=0;++view_.codesIssued;
    }
    void Prune(std::uint64_t now) {while(!failures_.empty() && now-failures_.front()>=FailureWindowMs) failures_.pop_front();}
    bool Limited(std::uint64_t now) {Prune(now);return failures_.size()>=FailuresPerWindow;}
    static Datagram Refuse(std::uint64_t session,Reason reason,std::uint32_t retry=0) {return Encode(Reject{session,reason,retry});}
    std::optional<Datagram> OnHello(std::uint64_t now,Endpoint from,const Hello& hello) {
        if(state_==State::Connected) return Refuse(0,Reason::Busy);
        if(state_!=State::Waiting) return Refuse(0,Reason::NotHosting);
        if(hello.build!=build_) return Refuse(0,Reason::BuildMismatch);
        if(!hello.bridgePort || hello.bridgePort>65533) {++view_.malformed;return std::nullopt;}
        if(Limited(now)) return Refuse(0,Reason::RateLimited,static_cast<std::uint32_t>((failures_.front()+FailureWindowMs-now+999)/1000));
        if(pending_) {
            if(pending_->from==from && pending_->challenge.clientNonce==hello.clientNonce) return Encode(pending_->challenge); // lost reply
            return Refuse(0,Reason::Busy);
        }
        Pending p;p.from=from;p.at=now;p.hello=hello;p.challenge.bridgePort=bridgePort_;
        Ephemeral mine;Bytes32 shared{};
        if(!mine.Agree(hello.clientKey,shared)) {++view_.malformed;return std::nullopt;}
        Random(&p.challenge.session,sizeof(p.challenge.session));Random(p.challenge.hostNonce.data(),p.challenge.hostNonce.size());
        p.challenge.clientNonce=hello.clientNonce;p.challenge.hostKey=mine.Public();
        p.info=Transcript(hello.build,hello.clientNonce,hello.clientKey,p.challenge.hostNonce,p.challenge.hostKey,p.challenge.session,hello.bridgePort,bridgePort_);
        p.keys=Derive(code_,shared,p.info);
        SecureZeroMemory(shared.data(),shared.size());
        pending_=p;
        return Encode(pending_->challenge);
    }
    std::optional<Datagram> OnProof(std::uint64_t now,Endpoint from,const Proof& proof) {
        if(state_==State::Connected && from==connected_.peer && proof.session==connected_.session) return connected_.accept; // lost Accept
        if(!pending_ || !(pending_->from==from) || proof.session!=pending_->challenge.session) return std::nullopt;
        const auto p=*pending_;pending_.reset();
        if(Same(proof.mac,ClientMac(p.keys,p.info))) {
            state_=State::Connected;
            connected_={from,p.challenge.session,p.keys.session,Encode(Accept{p.challenge.session,HostMac(p.keys,p.info)}),p.hello.bridgePort};
            view_.last="friend connected";
            return connected_.accept;
        }
        failures_.push_back(now);++view_.totalFailures;view_.last="wrong code tried";
        if(view_.totalFailures>=FailuresBeforeNewCode) {Issue(now);view_.last="10 wrong codes: a new code was made";}
        return Refuse(p.challenge.session,Reason::WrongCode);
    }
};

class ClientSession {
public:
    enum class State:std::uint8_t {Idle,Hello,Proving,Connected,Failed};
    struct View {State state=State::Idle;std::string last,fingerprint;};
    explicit ClientSession(std::uint16_t bridgePort,std::uint32_t build=ProbeBuild):build_(build),bridgePort_(bridgePort) {}
    Datagram Start(std::uint64_t now,Endpoint host,const Code& code,const Nonce* attempt=nullptr,std::shared_ptr<Ephemeral> identity={}) {
        host_=host;code_=code;key_=identity?std::move(identity):std::make_shared<Ephemeral>();
        if(attempt)hello_.clientNonce=*attempt;else Random(hello_.clientNonce.data(),hello_.clientNonce.size());
        hello_.build=build_;hello_.bridgePort=bridgePort_;hello_.clientKey=key_->Public();
        state_=State::Hello;started_=sent_=now;view_.last="contacting the host";view_.fingerprint.clear();
        return Encode(hello_);
    }
    // Retransmissions and the timeout.
    std::optional<Datagram> Poll(std::uint64_t now) {
        if(state_!=State::Hello && state_!=State::Proving) return std::nullopt;
        if(now-started_>=ClientTimeoutMs) {Fail(state_==State::Hello?"no answer from the host":"the host did not confirm");return std::nullopt;}
        if(now-sent_<RetransmitMs) return std::nullopt;
        sent_=now;
        return state_==State::Hello?Encode(hello_):proof_;
    }
    std::optional<Datagram> OnDatagram(std::uint64_t now,Endpoint from,Span data) {
        if(!(from==host_)) return std::nullopt;
        const auto message=Decode(data);
        if(!message) return std::nullopt;
        if(const auto* c=std::get_if<Challenge>(&*message)) {
            if(state_==State::Proving && c->session==challenge_.session) return proof_;
            if(state_!=State::Hello || c->clientNonce!=hello_.clientNonce || !c->bridgePort || c->bridgePort>65533) return std::nullopt;
            Bytes32 shared{};
            if(!key_->Agree(c->hostKey,shared)) {Fail("the host sent an invalid key");return std::nullopt;}
            challenge_=*c;
            info_=Transcript(build_,hello_.clientNonce,hello_.clientKey,c->hostNonce,c->hostKey,c->session,bridgePort_,c->bridgePort);
            keys_=Derive(code_,shared,info_);SecureZeroMemory(shared.data(),shared.size());
            proof_=Encode(Proof{c->session,ClientMac(keys_,info_)});
            state_=State::Proving;started_=sent_=now;view_.last="proving the code";
            return proof_;
        }
        if(const auto* a=std::get_if<Accept>(&*message)) {
            if(state_!=State::Proving || a->session!=challenge_.session) return std::nullopt;
            if(!Same(a->mac,HostMac(keys_,info_))) {Fail("the host could not prove the code");return std::nullopt;}
            state_=State::Connected;view_.last="connected";view_.fingerprint=Fingerprint(keys_.session);key_.reset();
            return std::nullopt;
        }
        if(const auto* r=std::get_if<Reject>(&*message)) {
            if(state_==State::Hello || (state_==State::Proving && (r->session==challenge_.session || r->session==0))) {
                std::string text=ReasonText(r->reason);
                if(r->retryAfterSeconds) text+=" ("+std::to_string(r->retryAfterSeconds)+" s)";
                Fail(text);reason_=r->reason;
            }
        }
        return std::nullopt;
    }
    View Status() const {View v=view_;v.state=state_;return v;}
    Reason LastReason() const {return reason_;}
    bool SessionKey(Bytes32& out) const {if(state_!=State::Connected) return false;out=keys_.session;return true;}
    std::uint16_t PeerBridgePort() const {return challenge_.bridgePort;}
private:
    std::uint32_t build_;std::uint16_t bridgePort_;State state_=State::Idle;Endpoint host_{};Code code_{};std::shared_ptr<Ephemeral> key_;
    Hello hello_{};Challenge challenge_{};Bytes32 info_{};Keys keys_{};Datagram proof_;std::uint64_t started_=0,sent_=0;
    View view_{};Reason reason_=Reason::None;
    void Fail(std::string text) {state_=State::Failed;view_.last=std::move(text);key_.reset();}
};
}
