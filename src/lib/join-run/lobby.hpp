#pragma once
#include "network_activity.hpp"
#include "lobby_trace.hpp"
#include "direct_path.hpp"
#include <mutex>

namespace native_join::lobby {
using join_flow::Code;
using join_flow::Nonce;
using join_flow::Bytes32;
using join_flow::Span;
using join_flow::Text;
using join_flow::Sha;
using join_flow::Random;
using join_flow::CryptoError;

inline std::optional<Code> Parse(std::string_view text) {
    if(text.size()!=10 && !(text.size()==11&&text[5]=='-'))return {};
    return join_flow::ParseCode(text);
}

// A bare 10-character prefix could still be a legacy 12-symbol code.
inline bool Typed(std::string_view text) {
    return text.size()==11&&text[5]=='-'&&Parse(text).has_value();
}

struct AttemptLimit {
    std::array<std::uint64_t,6> next{};
    std::size_t index{};
    bool Allow(std::uint64_t now) {
        if(now<next[index])return false;
        next[index]=now+60000;index=(index+1)%next.size();
        return true;
    }
};

inline constexpr std::uint64_t RequestMs=4000,LookupMs=60000;
inline std::atomic<bool> workerUnavailable{};
enum class Phase {Off,Publishing,Ready,Fallback,Lookup,Joining};
struct State {
    Phase phase{};
    Code code{};
    bool degraded{},notifyHost{},atCapacity{};
    unsigned menuTag{}; // P2/M2 only. Zero keeps the original INVITE protocol.
    std::uint64_t generation{},pairEpoch{},deadline{},ticket{},publishBy{};
    trace::Context Trace()const{return {generation,ticket,pairEpoch,Automatic()};}
    void Stop() {
        ++generation;pairEpoch=0;
        SecureZeroMemory(code.data(),code.size());
        phase=Phase::Off;deadline=ticket=publishBy=0;degraded=notifyHost=atCapacity=false;menuTag=0;
    }
    // The menu already has its own code, ticket and clock. It never waits for
    // a publication beacon or enters the JOIN RUN address confirmation flow.
    void Menu(bool guest,Code input,unsigned tag,std::uint64_t attempt,std::uint64_t now,std::uint64_t until){
        Stop();code=input;menuTag=tag;ticket=attempt;deadline=until;
        phase=guest?Phase::Lookup:Phase::Ready;
        trace::Record(Trace(),now,guest?"menu_join":"menu_host");
    }
    void Host(std::uint64_t now) {
        networkActivity.Begin();
        Stop();code=join_flow::NewCode();phase=Phase::Publishing;
        deadline=now+4*60*60*1000;publishBy=now+18000;
        trace::Record(Trace(),now,"invite_created");
    }
    void Lookup(Code input,std::uint64_t attempt,std::uint64_t now) {
        networkActivity.Begin();
        Stop();code=input;ticket=attempt;phase=Phase::Lookup;deadline=now+LookupMs;
        trace::Record(Trace(),now,"code_entered");
    }
    bool NoOffer(std::uint64_t now)const{return phase==Phase::Lookup&&now>=deadline;}
    bool Automatic() const {return phase==Phase::Lookup||phase==Phase::Joining;}
    bool MenuUnavailable()const{return menuTag&&(degraded||workerUnavailable.load());}
    bool Expired(std::uint64_t now) const {
        return !menuTag&&(phase==Phase::Ready||phase==Phase::Publishing)&&now>=deadline;
    }
    void Fallback(){
        Stop();phase=Phase::Fallback;notifyHost=true;
    }
    std::string Display(const std::string& full,bool showFull=false) const {
        if(phase==Phase::Publishing||full.empty())return {};
        return phase==Phase::Ready&&!degraded&&!atCapacity&&!showFull?join_flow::ShowCode(code):full;
    }
};

// Only the rendezvous worker performs password stretching and authenticated encryption.
inline std::string Hex(Span bytes) {
    constexpr char digits[]="0123456789abcdef";
    std::string result;
    result.reserve(bytes.size()*2);
    for(auto b:bytes){result+=digits[b>>4];result+=digits[b&15];}
    return result;
}
enum class Kind : std::uint8_t {Ready,Request,Offer,Reply};
struct Message {
    Kind kind{};
    Nonce id{},answerTo{};
    std::string payload;
    Nonce instance{};
    std::uint64_t attempt{};
};

// Allocated once per lookup on the worker, before the first POST. A menu
// reset, cancellation or new exchange must not restart this launch's count.
inline Message GuestRequest(){
    static const auto instance=[]{
        Nonce id{};
        Random(id.data(),id.size());
        return id;
    }();
    static std::mutex mutex;
    static std::uint64_t last{};
    Message m{Kind::Request,{},{},{}};
    Random(m.id.data(),m.id.size());
    m.instance=instance;
    std::lock_guard lock(mutex);
    if(last==UINT64_MAX)throw CryptoError("join attempt limit");
    m.attempt=++last;
    return m;
}
class Cipher {
    BCRYPT_KEY_HANDLE key_{};
    static constexpr std::size_t Body=1+8+16+16+51;
    // Older guests leave the entire encrypted request payload zero.
    static constexpr std::uint8_t Sequenced=1;
    using Buffer=std::array<std::uint8_t,Body>;
    using Packet=std::array<std::uint8_t,12+Body+16>;
    static int Digit(char c) {
        if(c>='0'&&c<='9')return c-'0';
        if(c>='a'&&c<='f')return c-'a'+10;
        return -1;
    }
    static void Parameters(Packet& bytes,BCRYPT_AUTHENTICATED_CIPHER_MODE_INFO& info) {
        BCRYPT_INIT_AUTH_MODE_INFO(info);
        info.pbNonce=bytes.data();info.cbNonce=12;
        info.pbTag=bytes.data()+12+Body;info.cbTag=16;
    }
public:
    std::string topic;
    explicit Cipher(Code code,unsigned menuTag=0) {
        Bytes32 root{};
        // A pasted menu secret cannot also name a legacy short-code lobby.
        std::string salt=menuTag?"menu-lobby-v1/"+std::to_string(menuTag):"direct-lobby-v1";
        if(BCryptDeriveKeyPBKDF2(BCRYPT_HMAC_SHA256_ALG_HANDLE,reinterpret_cast<PUCHAR>(code.data()),
            static_cast<ULONG>(code.size()),reinterpret_cast<PUCHAR>(salt.data()),static_cast<ULONG>(salt.size()),
            200000,root.data(),32,0)<0)throw CryptoError("lobby KDF");
        topic=Hex(Sha(root,{Text("topic")}));
        auto key=Sha(root,{Text("AES-256-GCM")});
        SecureZeroMemory(root.data(),root.size());
        const auto status=BCryptGenerateSymmetricKey(BCRYPT_AES_GCM_ALG_HANDLE,&key_,nullptr,0,key.data(),32,0);
        SecureZeroMemory(key.data(),key.size());
        if(status<0)throw CryptoError("lobby key");
    }
    Cipher(const Cipher&)=delete;
    Cipher& operator=(const Cipher&)=delete;
    ~Cipher(){if(key_)BCryptDestroyKey(key_);}
    std::string Seal(const Message& message,std::uint64_t seconds) const {
        Buffer plain{};
        plain[0]=static_cast<std::uint8_t>(message.kind);
        std::memcpy(plain.data()+1,&seconds,8);
        std::memcpy(plain.data()+9,message.id.data(),16);
        std::memcpy(plain.data()+25,message.answerTo.data(),16);
        if(message.kind==Kind::Request&&message.attempt){
            plain[41]=Sequenced;
            std::memcpy(plain.data()+42,message.instance.data(),16);
            std::memcpy(plain.data()+58,&message.attempt,8);
        }else if(!message.payload.empty()){
            if(message.payload.size()!=51)throw CryptoError("invalid lobby payload");
            std::memcpy(plain.data()+41,message.payload.data(),51);
        }
        Packet bytes{};
        Random(bytes.data(),12);
        BCRYPT_AUTHENTICATED_CIPHER_MODE_INFO info;
        Parameters(bytes,info);
        ULONG written{};
        if(BCryptEncrypt(key_,plain.data(),Body,&info,nullptr,0,bytes.data()+12,Body,&written,0)<0||written!=Body)
            throw CryptoError("lobby encryption");
        return Hex(bytes);
    }
    std::optional<Message> Open(std::string_view line,std::uint64_t seconds) const {
        Packet bytes{};
        if(line.size()!=2*bytes.size())return {};
        for(std::size_t i=0;i<bytes.size();++i){
            const int hi=Digit(line[2*i]),lo=Digit(line[2*i+1]);
            if(hi<0||lo<0)return {};
            bytes[i]=static_cast<std::uint8_t>(hi*16+lo);
        }
        BCRYPT_AUTHENTICATED_CIPHER_MODE_INFO info;
        Parameters(bytes,info);
        Buffer plain{};
        ULONG written{};
        if(BCryptDecrypt(key_,bytes.data()+12,Body,&info,nullptr,0,plain.data(),Body,&written,0)<0||written!=Body)return {};
        std::uint64_t sent{};
        std::memcpy(&sent,plain.data()+1,8);
        if(sent>seconds+30||seconds>sent+90||plain[0]>static_cast<unsigned>(Kind::Reply))return {};
        Message message;
        message.kind=static_cast<Kind>(plain[0]);
        std::memcpy(message.id.data(),plain.data()+9,16);
        std::memcpy(message.answerTo.data(),plain.data()+25,16);
        if(message.kind==Kind::Request&&plain[41]){
            if(plain[41]!=Sequenced)return {};
            std::memcpy(message.instance.data(),plain.data()+42,16);
            std::memcpy(&message.attempt,plain.data()+58,8);
            if(!message.attempt)return {};
        }
        if(message.kind==Kind::Offer||message.kind==Kind::Reply)
            message.payload.assign(reinterpret_cast<const char*>(plain.data()+41),51);
        return message;
    }
};
}
