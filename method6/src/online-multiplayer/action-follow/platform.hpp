#pragma once
#include <winsock2.h>
#include <ws2tcpip.h>
#include <mswsock.h>
#include <windows.h>
#include <bcrypt.h>
#include <algorithm>
#include <fstream>
#include <string>
#include <stdexcept>
#include <vector>
#include "protocol.hpp"
#include "preparation.hpp"

namespace nr {
inline void Check(NTSTATUS s) { if (s < 0) throw std::runtime_error("Windows cryptography operation failed"); }
class Sha256 {
    BCRYPT_ALG_HANDLE algorithm_{};
public:
    explicit Sha256(bool hmac = false) {
        Check(BCryptOpenAlgorithmProvider(&algorithm_, BCRYPT_SHA256_ALGORITHM, nullptr, hmac ? BCRYPT_ALG_HANDLE_HMAC_FLAG : 0));
    }
    ~Sha256() { if (algorithm_) BCryptCloseAlgorithmProvider(algorithm_, 0); }
    Sha256(const Sha256&) = delete;
    Sha256& operator=(const Sha256&) = delete;
    class Hash {
        BCRYPT_HASH_HANDLE handle_{};
    public:
        Hash(BCRYPT_ALG_HANDLE alg, std::span<const std::uint8_t> key) {
            Check(BCryptCreateHash(alg, &handle_, nullptr, 0, const_cast<PUCHAR>(key.data()), static_cast<ULONG>(key.size()), 0));
        }
        ~Hash() { if (handle_) BCryptDestroyHash(handle_); }
        Hash(const Hash&) = delete;
        Hash& operator=(const Hash&) = delete;
        void Add(std::span<const std::uint8_t> data) {
            Check(BCryptHashData(handle_, const_cast<PUCHAR>(data.data()), static_cast<ULONG>(data.size()), 0));
        }
        Digest Finish() { Digest out{}; Check(BCryptFinishHash(handle_, out.data(), static_cast<ULONG>(out.size()), 0)); return out; }
    };
    Digest Bytes(std::span<const std::uint8_t> data, std::span<const std::uint8_t> key = {}) {
        Hash h(algorithm_, key); h.Add(data); return h.Finish();
    }
    Digest File(const std::wstring& path) {
        // Deny new writers/deletion while hashing the image selected by GetModuleFileNameW.
        HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
        if (file == INVALID_HANDLE_VALUE) throw std::runtime_error("Cannot open loaded image for identity verification");
        try {
            Hash h(algorithm_, {});
            std::vector<std::uint8_t> data(1024 * 1024);
            DWORD read{};
            for (;;) {
                if (!ReadFile(file, data.data(), static_cast<DWORD>(data.size()), &read, nullptr)) throw std::runtime_error("Image hash read failed");
                if (!read) break;
                h.Add(std::span(data.data(), read));
            }
            auto result = h.Finish(); CloseHandle(file); return result;
        } catch (...) { CloseHandle(file); throw; }
    }
};
inline std::uint64_t RandomId() {
    std::uint64_t v{};
    do { Check(BCryptGenRandom(nullptr, reinterpret_cast<PUCHAR>(&v), sizeof(v), BCRYPT_USE_SYSTEM_PREFERRED_RNG)); } while (!v);
    return v;
}
class Authenticator {
    Sha256 hash_{true};
    Digest key_;
public:
    explicit Authenticator(Digest key) : key_(key) {}
    ~Authenticator() { SecureZeroMemory(key_.data(), key_.size()); }
    Wire Sign(const Packet& p) {
        if (!Valid(p)) throw std::runtime_error("Invalid outbound pose packet");
        auto wire = Encode(p);
        const auto mac = hash_.Bytes(std::span(wire.data(), SignedBytes), key_);
        std::copy(mac.begin(), mac.end(), wire.begin() + SignedBytes); return wire;
    }
    bool Read(std::span<const std::uint8_t> wire, Packet& p) {
        if (wire.size() != WireBytes) return false;
        const auto mac = hash_.Bytes(wire.first(SignedBytes), key_);
        unsigned difference = 0;
        for (std::size_t i = 0; i < mac.size(); ++i) difference |= unsigned(mac[i] ^ wire[SignedBytes+i]);
        return !difference && Decode(wire, p);
    }
};
inline std::wstring ModulePath(HMODULE module) {
    std::wstring out(32768, L'\0');
    auto size = GetModuleFileNameW(module, out.data(), static_cast<DWORD>(out.size()));
    if (!size || size >= out.size()) throw std::runtime_error("Cannot resolve loaded module path");
    out.resize(size); return out;
}
inline std::wstring Directory(const std::wstring& path) { return path.substr(0, path.find_last_of(L"\\/")); }
template<std::size_t N> inline std::array<std::uint8_t, N> ParseHex(const std::wstring& text) {
    if (text.size() != N * 2) throw std::runtime_error("Session key or encounter tag has the wrong length");
    std::array<std::uint8_t, N> out{};
    bool any = false;
    for (std::size_t i = 0; i < N; ++i) {
        if (text[i*2] > 127 || text[i*2+1] > 127) throw std::runtime_error("Invalid hexadecimal session configuration");
        const auto a = HexDigit(static_cast<char>(text[i*2])), b = HexDigit(static_cast<char>(text[i*2+1]));
        if (a < 0 || b < 0) throw std::runtime_error("Invalid hexadecimal session configuration");
        out[i] = static_cast<std::uint8_t>((a << 4) | b); any |= out[i] != 0;
    }
    if (!any) throw std::runtime_error("Zero session key or encounter tag is not allowed");
    return out;
}
struct Endpoint {
    sockaddr_in address{};
    Endpoint() = default;
    Endpoint(const std::wstring& ip, unsigned port) {
        if (!port || port > 65535) throw std::runtime_error("UDP port must be 1..65535");
        address.sin_family = AF_INET; address.sin_port = htons(static_cast<u_short>(port));
        if (InetPtonW(AF_INET, ip.c_str(), &address.sin_addr) != 1) throw std::runtime_error("Use a numeric IPv4 address");
    }
    bool operator==(const Endpoint& b) const {
        return address.sin_family == b.address.sin_family && address.sin_addr.s_addr == b.address.sin_addr.s_addr && address.sin_port == b.address.sin_port;
    }
    bool Private() const {
        const auto ip = ntohl(address.sin_addr.s_addr);
        return (ip >> 24) == 127 || (ip >> 24) == 10 || (ip >> 20) == 0xac1 || (ip >> 16) == 0xc0a8 || (ip >> 22) == 0x191;
    }
};
struct Config {
    bool enabled{};
    bool allowWrites{};
    bool prepareMode{};
    bool probeActions{};
    bool guardMeleeCache{};
    bool guardCameraShake{};
    bool trialP2Fire{};
    bool replicateInput{};
    bool replicateAppearance{};
    bool replicateMovement{};
    bool method6FullPose{};
    bool method6TwelveWeeks{true}; // r57: Twelve Weeks state frames (no full skeleton poses) while the player command channel is bound
    bool method6PoseBursts{true}; // r52: 0 = no full skeleton frames for non-ordinary motion / reloads (the copy draws the owner's AnimCmdList)
    bool followMovement{true};
    PreparationOptions preparation{};
    const char* ModeName() const { return allowWrites?"replicate":(prepareMode?"prepare":"observe"); }
    Endpoint bind{}, peer{};
    Digest key{};
    Tag encounterTag{};
#ifdef NR_NATIVE_OWNER_CANDIDATE33
    bool windowPairing{};
#endif
    static Config Read(const std::wstring& path) {
        Config out;
        auto get = [&](const wchar_t* name, const wchar_t* fallback = L"") {
            std::wstring s(256, L'\0');
            auto n = GetPrivateProfileStringW(L"NoReturnOnline", name, fallback, s.data(), static_cast<DWORD>(s.size()), path.c_str());
            if (n >= s.size() - 1) throw std::runtime_error("Configuration value too long");
            s.resize(n); return s;
        };
        auto enabled = get(L"Enabled", L"0");
        if (enabled != L"0" && enabled != L"1") throw std::runtime_error("Enabled must be 0 or 1");
        out.enabled = enabled == L"1";
        if (!out.enabled) return out;
        const auto mode = get(L"Mode",L"observe");
        if (mode != L"observe" && mode != L"prepare" && mode != L"replicate") throw std::runtime_error("Mode must be observe, prepare or replicate");
        out.allowWrites = mode == L"replicate";
        out.prepareMode = mode == L"prepare";
        auto boolean = [&](const wchar_t* name) {
            auto value=get(name,L"0");
            if(value!=L"0" && value!=L"1") throw std::runtime_error("Probe and preparation switches must be 0 or 1");
            return value==L"1";
        };
        out.preparation.probe=boolean(L"ProbePreparation");
        out.probeActions=boolean(L"ProbeActions");
        out.guardMeleeCache=boolean(L"GuardMeleeCache");
        out.guardCameraShake=boolean(L"GuardCameraShake");
        out.trialP2Fire=boolean(L"TrialP2Fire");
        out.replicateInput=boolean(L"ReplicateInput");
        out.replicateAppearance=boolean(L"ReplicateAppearance");
        out.replicateMovement=boolean(L"ReplicateMovement");
        out.method6FullPose=boolean(L"Method6FullPose");
        const auto bursts=get(L"Method6PoseBursts",L"1");
        if(bursts!=L"0" && bursts!=L"1") throw std::runtime_error("Method6PoseBursts must be 0 or 1");
        out.method6PoseBursts=bursts==L"1";
        const auto twelveWeeks=get(L"Method6TwelveWeeksFrames",L"1");
        if(twelveWeeks!=L"0" && twelveWeeks!=L"1") throw std::runtime_error("Method6TwelveWeeksFrames must be 0 or 1");
        out.method6TwelveWeeks=twelveWeeks==L"1";
        const auto follow=get(L"MovementFollow",L"1");
        if(follow!=L"0" && follow!=L"1") throw std::runtime_error("MovementFollow must be 0 or 1");
        out.followMovement=follow==L"1";
        out.preparation.singleView=boolean(L"SingleViewTrial");
        out.preparation.allowChanges=out.allowWrites || out.prepareMode;
        const auto seed=get(L"SharedRunSeed");
        if(!seed.empty()) {
            if(seed.size()>9 || seed.find_first_not_of(L"0123456789")!=std::wstring::npos)
                throw std::runtime_error("SharedRunSeed must be a decimal integer from 0 to 999999999");
            out.preparation.fixedSeed=true; out.preparation.seed=static_cast<std::uint32_t>(std::stoul(seed));
        }
        if((out.preparation.fixedSeed || out.preparation.singleView) && (!out.preparation.probe || !out.preparation.allowChanges))
            throw std::runtime_error("Preparation changes require ProbePreparation=1 and Mode=prepare or replicate");
        if(out.guardMeleeCache && !out.preparation.allowChanges)
            throw std::runtime_error("GuardMeleeCache requires Mode=prepare or replicate");
        if(out.guardCameraShake && !out.preparation.allowChanges)
            throw std::runtime_error("GuardCameraShake requires Mode=prepare or replicate");
        if(out.trialP2Fire && (!out.prepareMode || !out.probeActions))
            throw std::runtime_error("TrialP2Fire requires Mode=prepare and ProbeActions=1");
        if(out.replicateInput && (!out.allowWrites || out.trialP2Fire))
            throw std::runtime_error("ReplicateInput requires Mode=replicate and TrialP2Fire=0");
        if(out.replicateAppearance && (!out.allowWrites || out.trialP2Fire))
            throw std::runtime_error("ReplicateAppearance requires Mode=replicate and TrialP2Fire=0");
        if(out.replicateMovement && (!out.allowWrites || out.trialP2Fire))
            throw std::runtime_error("ReplicateMovement requires Mode=replicate and TrialP2Fire=0");
        if(out.prepareMode && !out.preparation.fixedSeed && !out.preparation.singleView && !out.guardMeleeCache && !out.guardCameraShake && !out.trialP2Fire)
            throw std::runtime_error("Mode=prepare requires an explicit preparation, cache-guard or fire trial");
        auto port = [&](const wchar_t* name) {
            const auto value = get(name, L"28771");
            if (value.empty() || value.size() > 5 || value.find_first_not_of(L"0123456789") != std::wstring::npos) throw std::runtime_error("Invalid UDP port");
            return static_cast<unsigned>(std::stoul(value));
        };
        out.bind = Endpoint(get(L"BindAddress", L"0.0.0.0"), port(L"BindPort"));
#ifdef NR_NATIVE_OWNER_CANDIDATE33
        // Combined dev15: Pairing=window (default) takes the friend's address and the key from the join code at run time
        // (the join ASI's NoReturnJoinPairing). Until then: no peer and a throwaway key. Pairing=ini works as before.
        const auto pairing = get(L"Pairing", L"window");
        if (pairing != L"window" && pairing != L"ini") throw std::runtime_error("Pairing must be window or ini");
        out.windowPairing = pairing == L"window";
        if (out.windowPairing) {
            if (!out.bind.Private() && out.bind.address.sin_addr.s_addr != INADDR_ANY) throw std::runtime_error("Use LAN, loopback, or private VPN addresses");
            Check(BCryptGenRandom(nullptr, out.key.data(), static_cast<ULONG>(out.key.size()), BCRYPT_USE_SYSTEM_PREFERRED_RNG));
            Check(BCryptGenRandom(nullptr, out.encounterTag.data(), static_cast<ULONG>(out.encounterTag.size()), BCRYPT_USE_SYSTEM_PREFERRED_RNG));
            return out;
        }
#endif
        out.peer = Endpoint(get(L"PeerAddress"), port(L"PeerPort"));
        if ((!out.bind.Private() && out.bind.address.sin_addr.s_addr != INADDR_ANY) || !out.peer.Private())
            throw std::runtime_error("Use LAN, loopback, or private VPN addresses");
        out.key = ParseHex<32>(get(L"SessionKey")); out.encounterTag = ParseHex<16>(get(L"EncounterTag"));
        return out;
    }
};
struct Winsock {
    Winsock() { WSADATA data{}; if (WSAStartup(MAKEWORD(2,2), &data)) throw std::runtime_error("Winsock initialization failed"); }
    ~Winsock() { WSACleanup(); }
};
class Udp {
    SOCKET socket_ = INVALID_SOCKET;
public:
    explicit Udp(const Endpoint& bindTo) {
        socket_ = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        if (socket_ == INVALID_SOCKET) throw std::runtime_error("Cannot create UDP socket");
        BOOL exclusive = TRUE; u_long nonblocking = 1;
        if (setsockopt(socket_, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, reinterpret_cast<const char*>(&exclusive), sizeof(exclusive))
            || bind(socket_, reinterpret_cast<const sockaddr*>(&bindTo.address), sizeof(bindTo.address))
            || ioctlsocket(socket_, FIONBIO, &nonblocking)) {
            closesocket(socket_); socket_ = INVALID_SOCKET; throw std::runtime_error("Cannot bind exclusive nonblocking UDP socket");
        }
        BOOL reset = FALSE; DWORD returned{};
        if (WSAIoctl(socket_, SIO_UDP_CONNRESET, &reset, sizeof(reset), nullptr, 0, &returned, nullptr, nullptr)) {
            closesocket(socket_); socket_ = INVALID_SOCKET; throw std::runtime_error("Cannot configure UDP socket");
        }
    }
    ~Udp() { if (socket_ != INVALID_SOCKET) closesocket(socket_); }
    Udp(const Udp&) = delete;
    Udp& operator=(const Udp&) = delete;
    Endpoint LocalEndpoint() const {
        Endpoint local;int size=sizeof(local.address);
        if(getsockname(socket_,reinterpret_cast<sockaddr*>(&local.address),&size))throw std::runtime_error("Cannot read UDP endpoint");
        return local;
    }
    bool Send(const Endpoint& peer, const Wire& wire) {
        return sendto(socket_, reinterpret_cast<const char*>(wire.data()), static_cast<int>(wire.size()), 0,
            reinterpret_cast<const sockaddr*>(&peer.address), sizeof(peer.address)) == static_cast<int>(wire.size());
    }
#ifdef NR_NATIVE_OWNER_CANDIDATE24
    void PoseBuffers(){
        const int bytes=1024*1024;
        if(setsockopt(socket_,SOL_SOCKET,SO_RCVBUF,reinterpret_cast<const char*>(&bytes),sizeof(bytes)))
            throw std::runtime_error("Cannot allocate resolved-pose receive buffer");
    }
    bool SendPose(const Endpoint& peer,std::span<const std::uint8_t> bytes){
        if(bytes.empty()||bytes.size()>1200)return false;
        return sendto(socket_,reinterpret_cast<const char*>(bytes.data()),static_cast<int>(bytes.size()),0,
            reinterpret_cast<const sockaddr*>(&peer.address),sizeof(peer.address))==static_cast<int>(bytes.size());
    }
    int ReceivePoseOrLegacy(Endpoint& from,std::array<std::uint8_t,1200>& out,std::size_t& length){
        std::array<std::uint8_t,1201> buffer{};int size=sizeof(from.address);length=0;
        const auto n=recvfrom(socket_,reinterpret_cast<char*>(buffer.data()),static_cast<int>(buffer.size()),0,
            reinterpret_cast<sockaddr*>(&from.address),&size);
        if(n==SOCKET_ERROR){const auto error=WSAGetLastError();if(error==WSAEWOULDBLOCK)return 0;
            if(error==WSAEMSGSIZE||error==WSAECONNRESET)return 2;throw std::runtime_error("Pose UDP receive failed");}
        if(n<=0||n>1200)return 2;
        length=static_cast<std::size_t>(n);std::copy_n(buffer.begin(),length,out.begin());return 1;
    }
#endif
    // 0 empty, 1 valid-sized datagram, 2 discarded length; bounded reads resist floods.
    int Receive(Endpoint& from, Wire& wire) {
        std::array<std::uint8_t, WireBytes + 1> buffer{};
        int size = sizeof(from.address);
        const auto n = recvfrom(socket_, reinterpret_cast<char*>(buffer.data()), static_cast<int>(buffer.size()), 0,
            reinterpret_cast<sockaddr*>(&from.address), &size);
        if (n == SOCKET_ERROR) {
            const auto e = WSAGetLastError();
            if (e == WSAEWOULDBLOCK) return 0;
            if (e == WSAEMSGSIZE || e == WSAECONNRESET) return 2;
            throw std::runtime_error("UDP receive failed");
        }
        if (n != WireBytes) return 2;
        std::copy_n(buffer.begin(), WireBytes, wire.begin()); return 1;
    }
};
}
