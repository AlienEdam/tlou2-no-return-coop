#pragma once
#include "join_code.hpp"
#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <stop_token>
#include <string>

namespace native_join::internet {
enum class State { Waiting, Ready, Unavailable, Refused, Shared };
inline const char* Name(State state) {
    switch(state) {
    case State::Ready: return "ready";
    case State::Unavailable: return "upnp_unavailable";
    case State::Refused: return "port_refused";
    case State::Shared: return "provider_shared";
    default: return "waiting";
    }
}
inline bool ProviderShared(std::uint32_t ip) {
    return (ip >> 24) == 10 || (ip >> 20) == 0xac1 ||
           (ip >> 16) == 0xc0a8 || (ip >> 22) == 0x191;
}
inline bool Routable(std::uint32_t ip) {
    return (ip >> 24) != 0 && (ip >> 24) != 127 && (ip >> 24) < 224 && (ip >> 16) != 0xa9fe;
}
inline std::string Code(std::uint32_t ip, unsigned port) {
    if (!Routable(ip) || port == 0 || port > 65533) return {};
    return join_code::Encode(ip, static_cast<std::uint16_t>(port));
}
enum class PortCheck { Unknown, Match, Missing, Mismatch };
inline bool Broken(PortCheck check){return check==PortCheck::Missing||check==PortCheck::Mismatch;}
struct Snapshot {
    State state{State::Waiting};
    std::uint16_t port{}, refusedPort{};
    unsigned lease{};
    std::string field;  // RAM only. The diagnostics serializer takes no address.
    std::uint32_t routerWan{}; // Observed by the IGD worker, never serialized.
    PortCheck gameplay{},control{};
    bool InvalidPair()const{return Broken(gameplay)||Broken(control);}
    bool CheckedPair()const{return gameplay==PortCheck::Match&&control==PortCheck::Match;}
    std::string Message(bool copied = true) const {
        switch(state) {
        case State::Ready: return copied ? "Join code copied!" : "Press Ctrl+C to copy the join code.";
        case State::Unavailable: return "UPnP is off. This code works on LAN only.";
        case State::Refused: return "Router refused the port. LAN code only.";
        case State::Shared: return "Shared IP. Try INVITE.";
        default: return "Opening your router port...";
        }
    }
    std::string Status() const {
        return std::string("{\"state\":\"") + Name(state) + "\",\"externalPort\":" +
               std::to_string(port) + ",\"leaseSeconds\":" + std::to_string(lease) + "}";
    }
};
inline std::atomic<std::shared_ptr<const Snapshot>> published;
inline std::atomic<bool> menuOpen{},hosted{};
inline std::wstring leaseFile;
// The gateway worker publishes the adapter address for local display only.
// No private endpoint goes into a rendezvous offer, status or clipboard.
inline std::atomic<std::uint32_t> localAddress{};
inline std::atomic<bool> refreshAddress{};
inline void RequestAddress(){
    localAddress.store(0);
    refreshAddress.store(true);
}
template<class Detect> void RefreshAddress(Detect detect){
    if(refreshAddress.exchange(false))localAddress.store(detect());
}
inline std::string InviteAddress(std::uint32_t ip) {
    if((ip>>24)!=10&&(ip>>20)!=0xac1&&(ip>>16)!=0xc0a8)return {};
    return "Local IP: "+std::to_string(ip>>24)+"."+std::to_string((ip>>16)&255)+"."+
           std::to_string((ip>>8)&255)+"."+std::to_string(ip&255);
}
void Serve(std::stop_token stop, std::uint16_t base, bool enabled, const std::atomic<bool>& hostBoard,
           const std::atomic<bool>& canHost,const std::atomic<std::uint64_t>* cleanupDeadline);
inline Snapshot Current() {
    auto value = published.load();
    return value ? *value : Snapshot{};
}
inline constexpr unsigned LeaseSeconds = 3600, HostLeaseSeconds = 600;
inline constexpr std::uint64_t RetryMs = 60000;
// Relabeled: the rule still reaches this PC and port, but its label differs.
enum class AddResult { Ok, Conflict, Refused, LeaseRefused, Relabeled };

template<class Router> bool ClearPorts(Router& router,unsigned base,bool verify){
    bool control{},game{};
    for(unsigned i=0;i<(verify?3u:1u);++i){
        if(!control)control=router.Remove(base+2);
        if(!game)game=router.Remove(base+1);
        if(!verify||(control&&game))return true;
    }
    return false;
}
// JOIN RUN takes a base port. Both actual listeners must forward before a guest can use the code.
// Keep the previous lease on a transient renewal failure and retry before its expiration.
template<class Router> class Mapping {
    Router& router_;
    const std::uint16_t local_;
    const bool enabled_,verify_;
    bool attempted_{}, owned_{};
    std::uint16_t mapped_{}, refused_{}, nextCandidate_{};
    std::uint64_t next_{}, expires_{};
    std::uint32_t lan_{};
    Snapshot result_{};
    unsigned lifetime_{};
    AddResult Add(unsigned external,unsigned internal,unsigned& seconds){
        seconds=verify_?HostLeaseSeconds:LeaseSeconds;
        const auto result=router_.Add(external,internal,seconds);
        // Only a pair this HOST already opened may outlive a rewritten label.
        if(result==AddResult::Relabeled)return verify_&&owned_?result:AddResult::Conflict;
        if(!verify_||result!=AddResult::LeaseRefused)return result;
        // Retry only a lease refusal, through the same ownership check. Never request a permanent rule.
        seconds=LeaseSeconds;
        return router_.Add(external,internal,seconds);
    }
    bool RemovePair(){
        if(!ClearPorts(router_,mapped_,verify_))return false;
        if(verify_)router_.Forget();
        mapped_=0;return true;
    }
    void Show(State state, std::uint32_t wan = 0) {
        result_ = {state, static_cast<std::uint16_t>(state == State::Ready ? mapped_ : 0), refused_,
                   state == State::Ready ? lifetime_ : 0,
                   state == State::Ready ? Code(wan, mapped_) :
                   state == State::Refused || state == State::Unavailable ? Code(lan_, local_) : std::string{}, wan};
    }
    void Attempt(std::uint64_t now) {
        attempted_ = true;
        next_ = now + RetryMs;
        if (!owned_) {
            if(mapped_&&!Release()){Show(State::Refused);return;}
            lan_ = router_.Lan();
            if (!enabled_ || !router_.Discover(lan_)) { Show(State::Unavailable); return; }
        }
        const auto wan = router_.External();
        if (ProviderShared(wan)) { Release(); Show(State::Shared,wan); return; }
        if (!Routable(wan)) {
            if (!owned_ || now >= expires_) { Release(); Show(State::Unavailable); }
            return;
        }
        const unsigned first = owned_ ? mapped_ : nextCandidate_;
        // A contiguous pair is required. A conflicting reservation is rolled back before trying the successor.
        for (unsigned base = first; base <= 65533 && base < first + 16; ++base) {
            if(verify_&&!owned_&&!router_.Remember(base)){Show(State::Refused,wan);return;}
            if(verify_)mapped_=static_cast<std::uint16_t>(base); // An Add may succeed without a reply.
            unsigned gameLease{},controlLease{};
            const auto game = Add(base + 1, local_ + 1, gameLease);
            auto control = AddResult::Refused;
            if (game == AddResult::Ok) control = Add(base + 2, local_ + 2, controlLease);
            if (game == AddResult::Ok && control == AddResult::Ok) {
                mapped_ = static_cast<std::uint16_t>(base); owned_ = true; nextCandidate_ = local_;
                lifetime_ = gameLease < controlLease ? gameLease : controlLease;
                expires_ = now + lifetime_ * 1000ULL; next_ = now + lifetime_ * 500ULL;
                Show(State::Ready, wan); return;
            }
            if (owned_ && now < expires_ && (game == AddResult::Relabeled ||
                (game == AddResult::Ok && control == AddResult::Relabeled))) {
                // The router rewrote our label. Nothing may be renewed or deleted, but the
                // route works until its lease ends. Tick then asks for the same ports again.
                next_ = expires_; return;
            }
            refused_ = static_cast<std::uint16_t>(base + (game == AddResult::Ok ? 2 : 1));
            if (owned_) {
                if (now >= expires_ || game == AddResult::Conflict || control == AddResult::Conflict) {
                    Release(); Show(State::Refused,wan);
                }
                return;
            }
            if(verify_){if(!RemovePair()){Show(State::Refused,wan);return;}}
            else if (game == AddResult::Ok) router_.Remove(base + 1);
            if ((game == AddResult::Ok ? control : game) != AddResult::Conflict || router_.Stopping()) { nextCandidate_ = local_; break; }
            nextCandidate_ = base < 65533 ? static_cast<std::uint16_t>(base + 1) : local_;
        }
        router_.Close(); Show(State::Refused,wan);
    }
public:
    Mapping(Router& router, std::uint16_t local, bool enabled,bool verify=false)
        : router_(router), local_(local), enabled_(enabled), verify_(verify), nextCandidate_(local) {}
    Mapping(const Mapping&) = delete;
    ~Mapping() { Release(); }
    bool Release(){
        owned_=false;
        if(mapped_&&!RemovePair())return false;
        router_.Close();return true;
    }
    const Snapshot& Get() const { return result_; }
    bool Tick(std::uint64_t now, bool board, bool canHost=true) {
        if (!canHost) {
            if (!owned_) return false;
            Release(); Show(State::Waiting); next_ = now + RetryMs; return true;
        }
        bool expired=owned_ && now >= expires_;
        if (expired) { Release(); Show(State::Waiting); }
        if ((owned_ || board) && (!attempted_ || (enabled_ && now >= next_))) {
            Attempt(now);
            return true;
        }
        return expired;
    }
};
}

