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
struct Snapshot {
    State state{State::Waiting};
    std::uint16_t port{}, refusedPort{};
    unsigned lease{};
    std::string field;  // RAM only. The diagnostics serializer takes no address.
    std::string Message(bool copied = true) const {
        switch(state) {
        case State::Ready: return copied ? "Join code copied. A direct connection reveals your IP to your partner." :
            "Select the join code and press Ctrl+C. A direct connection reveals your IP to your partner.";
        case State::Waiting: return "Opening your router's port…";
        case State::Shared: return "Your internet provider shares your public IP, so partners can't reach you directly. Use a VPN such as Tailscale, or let your partner host.";
        default: {
            std::string text = "Your router didn't allow automatic port forwarding (UPnP may be off).";
            if (!field.empty()) text += copied ? " This code only works on the same network." :
                " Select the code and press Ctrl+C. It only works on the same network.";
            if (state == State::Refused) text += " Refused UDP port " + std::to_string(refusedPort) + ".";
            return text;
        }
        }
    }
    std::string Status() const {
        return std::string("{\"state\":\"") + Name(state) + "\",\"externalPort\":" +
               std::to_string(port) + ",\"leaseSeconds\":" + std::to_string(lease) + "}";
    }
};
inline std::atomic<std::shared_ptr<const Snapshot>> published;
inline std::atomic<bool> menuOpen{};
void Serve(std::stop_token stop, std::uint16_t base, bool enabled, const std::atomic<bool>& hostBoard,
           const std::atomic<bool>& canHost);
inline Snapshot Current() {
    auto value = published.load();
    return value ? *value : Snapshot{};
}
inline constexpr unsigned LeaseSeconds = 3600;
inline constexpr std::uint64_t RetryMs = 60000, RenewMs = 1800000;
enum class AddResult { Ok, Conflict, Refused };

// JOIN RUN takes a base port. Both actual listeners must forward before a guest can use the code.
// Keep the previous lease on a transient renewal failure and retry before its expiration.
template<class Router> class Mapping {
    Router& router_;
    const std::uint16_t local_;
    const bool enabled_;
    bool attempted_{}, owned_{};
    std::uint16_t mapped_{}, refused_{}, nextCandidate_{};
    std::uint64_t next_{}, expires_{};
    std::uint32_t lan_{};
    Snapshot result_{};
    void Release() {
        if (owned_) {
            router_.Remove(mapped_ + 2);
            router_.Remove(mapped_ + 1);
            owned_ = false;
        }
        router_.Close();
    }
    void Show(State state, std::uint32_t wan = 0) {
        result_ = {state, static_cast<std::uint16_t>(state == State::Ready ? mapped_ : 0), refused_,
                   state == State::Ready ? LeaseSeconds : 0,
                   state == State::Ready ? Code(wan, mapped_) :
                   state == State::Refused || state == State::Unavailable ? Code(lan_, local_) : std::string{}};
    }
    void Attempt(std::uint64_t now) {
        attempted_ = true;
        next_ = now + RetryMs;
        if (!owned_) {
            lan_ = router_.Lan();
            if (!enabled_ || !router_.Discover(lan_)) { Show(State::Unavailable); return; }
        }
        const auto wan = router_.External();
        if (ProviderShared(wan)) { Release(); Show(State::Shared); return; }
        if (!Routable(wan)) {
            if (!owned_ || now >= expires_) { Release(); Show(State::Unavailable); }
            return;
        }
        const unsigned first = owned_ ? mapped_ : nextCandidate_;
        // A contiguous pair is required. A conflicting reservation is rolled back before trying the successor.
        for (unsigned base = first; base <= 65533 && base < first + 16; ++base) {
            const auto game = router_.Add(base + 1, local_ + 1, LeaseSeconds);
            auto control = AddResult::Refused;
            if (game == AddResult::Ok) control = router_.Add(base + 2, local_ + 2, LeaseSeconds);
            if (game == AddResult::Ok && control == AddResult::Ok) {
                mapped_ = static_cast<std::uint16_t>(base); owned_ = true; nextCandidate_ = local_;
                expires_ = now + LeaseSeconds * 1000ULL; next_ = now + RenewMs;
                Show(State::Ready, wan); return;
            }
            refused_ = static_cast<std::uint16_t>(base + (game == AddResult::Ok ? 2 : 1));
            if (owned_) {
                if (now >= expires_ || game == AddResult::Conflict || control == AddResult::Conflict) {
                    Release(); Show(State::Refused);
                }
                return;
            }
            if (game == AddResult::Ok) router_.Remove(base + 1);
            if ((game == AddResult::Ok ? control : game) != AddResult::Conflict || router_.Stopping()) { nextCandidate_ = local_; break; }
            nextCandidate_ = base < 65533 ? static_cast<std::uint16_t>(base + 1) : local_;
        }
        router_.Close(); Show(State::Refused);
    }
public:
    Mapping(Router& router, std::uint16_t local, bool enabled)
        : router_(router), local_(local), enabled_(enabled), nextCandidate_(local) {}
    Mapping(const Mapping&) = delete;
    ~Mapping() { Release(); }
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

