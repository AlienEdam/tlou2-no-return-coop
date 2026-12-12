#pragma once
#include <Windows.h>
#include <bcrypt.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>
#include <memory>
#include <stop_token>
#include <thread>
#include <chrono>
#include <span>
#include <string_view>
#include <vector>

#include "tw_face_banks.hpp"
#include "lib/method6/enemy/player_face.hpp"

namespace tw_face_stream {
struct ClipEntry { std::uint64_t sid; std::uint32_t descriptor; };
namespace detail {
using Bytes = std::span<unsigned char>;
using View = std::span<const unsigned char>;
constexpr std::size_t MaxMember = 64u * 1024u * 1024u;
constexpr std::size_t MaxBlock = 4u * 1024u * 1024u;

inline bool Fits(std::size_t size, std::uint64_t at, std::uint64_t length) {
    return at <= size && length <= size - at;
}
template<class T> inline T Read(const unsigned char* p) {
    T result;
    std::memcpy(&result, p, sizeof(result));
    return result;
}
inline void Store(unsigned char* p, std::uint64_t value) {
    std::memcpy(p, &value, sizeof(value));
}
inline const ClipEntry* Find(std::span<const ClipEntry> index, std::uint64_t sid) {
    const auto it = std::lower_bound(index.begin(), index.end(), sid,
        [](const ClipEntry& row, std::uint64_t key) { return row.sid < key; });
    return it != index.end() && it->sid == sid ? &*it : nullptr;
}

inline bool DecodeLz4(View packed, Bytes out) {
    std::size_t at = 0, used = 0;
    const auto length = [&](unsigned nibble, std::size_t& count) {
        count = nibble;
        if (nibble != 15) return true;
        unsigned extra;
        do {
            if (at == packed.size() || count > out.size()) return false;
            extra = packed[at++];
            count += extra;
        } while (extra == 255);
        return true;
    };
    while (at < packed.size()) {
        const auto token = packed[at++];
        std::size_t literals;
        if (!length(token >> 4, literals) || !Fits(packed.size(), at, literals) ||
            !Fits(out.size(), used, literals)) return false;
        if (literals) std::memcpy(out.data() + used, packed.data() + at, literals);
        at += literals;
        used += literals;
        if (at == packed.size()) break;
        if (!Fits(packed.size(), at, 2)) return false;
        const auto distance = Read<std::uint16_t>(packed.data() + at);
        at += 2;
        std::size_t extra;
        if (!distance || distance > used || !length(token & 15u, extra) ||
            !Fits(out.size(), used, 4) || extra > out.size() - used - 4) return false;
        const auto match = extra + 4;
        // Expand overlapping LZ4 matches using non-overlapping copies.
        auto copied = (std::min)(static_cast<std::size_t>(distance), match);
        auto* target = out.data() + used;
        std::memcpy(target, target - distance, copied);
        while (copied < match) {
            const auto next = (std::min)(copied, match - copied);
            std::memcpy(target + copied, target, next);
            copied += next;
        }
        used += match;
    }
    return used == out.size();
}

#include "tw_face_archive.inl"

inline bool DigestMatches(Bytes data, const std::array<unsigned char,32>& expected) {
    if (data.size() > MaxMember) return false;
    BCRYPT_ALG_HANDLE algorithm{};
    BCRYPT_HASH_HANDLE hash{};
    std::array<unsigned char,32> digest{};
    const bool ok = BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_SHA256_ALGORITHM, nullptr, 0) >= 0 &&
        BCryptCreateHash(algorithm, &hash, nullptr, 0, nullptr, 0, 0) >= 0 &&
        BCryptHashData(hash, data.data(), static_cast<ULONG>(data.size()), 0) >= 0 &&
        BCryptFinishHash(hash, digest.data(), static_cast<ULONG>(digest.size()), 0) >= 0;
    if (hash) BCryptDestroyHash(hash);
    if (algorithm) BCryptCloseAlgorithmProvider(algorithm, 0);
    return ok && digest == expected;
}

inline bool ReadString(View page, std::uint64_t offset, std::string_view& text) {
    if (!Fits(page.size(), offset, 1)) return false;
    const auto* start = reinterpret_cast<const char*>(page.data() + offset);
    const auto limit = (std::min)(page.size() - static_cast<std::size_t>(offset), std::size_t(1024));
    const auto* end = static_cast<const char*>(std::memchr(start, 0, limit));
    if (!end) return false;
    text = std::string_view(start, static_cast<std::size_t>(end - start));
    return true;
}
inline std::uint64_t StringId(std::string_view text) {
    if (text.empty()) return 0;
    std::uint64_t result = 0xcbf29ce484222325ull;
    for (unsigned char c : text) result = (result ^ c) * 0x100000001b3ull;
    return result;
}
struct Item {
    std::uint32_t at{};
    std::uint64_t nameOffset{}, sid{}, type{};
};

// Body streams can carry a parent-keyed table after the ANIM descriptor. Each
// 24-byte row points to its own array of 16-byte values on the same page.
// Check the entire layout and every relocation before changing the image.
inline bool BodyRelocations(View package, View page, std::size_t anim, std::size_t login,
                            std::uint64_t parent, std::uint32_t count) {
    const auto relocates = [&](std::size_t i, std::size_t field, std::size_t target) {
        const auto* relocation = package.data() + 0xa0 + 8*i;
        return Read<std::uint32_t>(relocation) == 0 &&
               Read<std::uint32_t>(relocation+4) == field &&
               Fits(page.size(), field, 8) && Read<std::uint64_t>(page.data()+field) == target;
    };
    const auto info = anim + 0x68, rows = info + 24;
    if (!parent || count < 4 || !Fits(page.size(), info, 24) ||
        Read<std::uint64_t>(page.data()+info) != parent ||
        Read<std::uint64_t>(page.data()+info+16) != count-3 ||
        !relocates(1, anim+0x58, info) || !relocates(2, info+8, rows)) return false;
    const auto rowBytes = std::size_t(count-3)*24;
    if (!Fits(login, rows, rowBytes)) return false;
    auto payload = rows + rowBytes;
    for (unsigned i=0; i<count-3; ++i) {
        const auto row = rows + 24*i;
        const auto bytes = std::size_t(Read<std::uint32_t>(page.data()+row+12))*16;
        if (!bytes || !Fits(login, payload, bytes) || !relocates(3+i, row+16, payload)) return false;
        payload += bytes;
    }
    return payload == login;
}

template<class Accept>
inline bool PrepareNumberedPackage(Bytes remaining, std::size_t packageAt, const Bank& bank,
                                   ClipEntry& clip, std::size_t& extent, Accept accepts,
                                   std::uint64_t bodyParent = 0) {
    if (remaining.size() < 0xb0 || Read<std::uint16_t>(remaining.data()) != 0xa79) return false;
    const auto u32 = [&](std::size_t offset) { return Read<std::uint32_t>(remaining.data() + offset); };
    const auto count = u32(0x40);
    const auto tableEnd = 0xa0 + std::size_t(count)*8;
    const auto pageStart = (tableEnd+15) & ~std::size_t(15);
    if (!count || (!bodyParent && count != 1) || u32(4) != tableEnd || u32(8) != 0 ||
        u32(0x10) != 1 || u32(0x14) != 0x2c || u32(0x18) != 8 || u32(0x1c) != 0x38 ||
        u32(0x2c) != pageStart || u32(0x34) != 0 || u32(0x38) != 0 || u32(0x3c) != 0xa0 ||
        std::any_of(remaining.begin() + 0x44, remaining.begin() + 0x98, [](auto x){ return x != 0; }) ||
        u32(0xa0) != 0) return false;
    const auto pageSize = u32(0x30);
    if (!Fits(remaining.size(), pageStart, pageSize) || pageSize < 0x80) return false;
    const auto page = remaining.subspan(pageStart, pageSize);
    if (Read<std::uint16_t>(page.data() + 0x12) != 3) return false;
    constexpr std::array<std::string_view,3> kinds{"ANIM", "PAK_LOGIN_TABLE", "VRAM_DESC_TABLE"};
    constexpr std::uint64_t marker = 0x1234500012345ull;
    std::array<Item,3> items{};
    for (std::size_t k = 0; k < items.size(); ++k) {
        auto& item = items[k];
        auto* entry = page.data() + 0x14 + 16*k;
        item.at = Read<std::uint32_t>(entry + 8);
        if (!Fits(page.size(), item.at, k == 0 ? 0x60 : 0x28) || item.at < 0x80 ||
            (k == 1 && count == 1 && item.at != std::size_t(items[0].at)+104) ||
            (k == 2 && item.at != std::size_t(items[1].at)+64)) return false;
        auto* descriptor = page.data() + item.at;
        item.nameOffset = Read<std::uint64_t>(descriptor);
        std::string_view name, type;
        if (Read<std::uint64_t>(entry) != item.nameOffset ||
            Read<std::uint64_t>(descriptor + 0x18) != marker || Read<std::uint64_t>(descriptor + 0x20) != marker ||
            !ReadString(page, item.nameOffset, name) || !ReadString(page, Read<std::uint64_t>(descriptor + 8), type) ||
            type != kinds[k]) return false;
        item.sid = StringId(name);
        item.type = StringId(type);
    }
    const auto& anim = items[0];
    unsigned char* descriptor = page.data() + anim.at;
    const auto exportAt = u32(0x0c);
    constexpr std::uint32_t contentAt = 0x50;
    const auto* content = page.data() + contentAt;
    const auto frames = Read<std::uint16_t>(content + 0x22);
    // The pinned descriptor keeps its original flags, including the differing
    // Ellie and Tommy formats. A concrete clip owns this one numeric payload.
    const auto contentBytes = Read<std::uint32_t>(content + 8);
    if (bodyParent && Read<std::uint32_t>(content) != 0x41430102u) return false;
    if (count != 1 && (exportAt != items[1].at || u32(0x28) != items[2].at ||
        !BodyRelocations(remaining, page, anim.at, exportAt, bodyParent, count))) return false;
    if (!accepts(anim.sid, frames) ||
        !Fits(page.size(), exportAt, 0x40) ||
        Read<std::uint32_t>(page.data() + exportAt + 0x30) != 1 ||
        Read<std::uint32_t>(page.data() + exportAt + 0x38) != 0 ||
        Read<std::uint32_t>(page.data() + exportAt + 0x3c) != anim.at ||
        u32(0xa4) != std::uint64_t(anim.at) + 0x38 ||
        Read<std::uint64_t>(descriptor + 0x38) != contentAt ||
        Read<std::uint32_t>(descriptor + 0x50) != bank.space ||
        (count == 1 && Read<std::uint64_t>(descriptor + 0x58) != 0) ||
        Read<std::uint32_t>(content + 4) != bank.hierarchy || !frames ||
        contentBytes < 0x30 || contentBytes > anim.at - contentAt) return false;
    clip = {anim.sid, static_cast<std::uint32_t>(packageAt + pageStart + anim.at)};
    for (std::size_t k = 0; k < items.size(); ++k) {
        const auto& item = items[k];
        auto* dest = page.data() + item.at;
        Store(page.data() + 0x14 + k*16, reinterpret_cast<std::uintptr_t>(page.data() + item.nameOffset));
        Store(dest, item.nameOffset - item.at);
        Store(dest + 0x18, item.sid);
        Store(dest + 0x20, item.type);
    }
    for (unsigned i=0; i<count; ++i) {
        const auto field = u32(0xa4 + std::size_t(i)*8);
        auto* dest = page.data()+field;
        Store(dest, reinterpret_cast<std::uintptr_t>(page.data()+Read<std::uint64_t>(dest)));
    }
    extent = pageStart + page.size();
    return true;
}
inline bool PreparePackage(Bytes remaining, std::size_t at, const Bank& bank, ClipEntry& clip, std::size_t& extent) {
    return PrepareNumberedPackage(remaining, at, bank, clip, extent, [&](std::uint64_t sid, unsigned frames){
        if (!Contains(Numbered, sid)) return false;
        const auto track = nr_player_face::FindTrack(sid);
        return track && std::any_of(track.first, track.last, [&](const auto& row){
            const auto& rig = nr_face_catalog::Banks[row.bank];
            return rig.skeleton == bank.space && rig.hierarchy == bank.hierarchy &&
                   row.source == bank.space && row.hierarchy == bank.hierarchy && row.frames == frames;
        });
    });
}
struct Release { void operator()(unsigned char* p) const noexcept { if (p) VirtualFree(p, 0, MEM_RELEASE); } };
using Allocation = std::unique_ptr<unsigned char,Release>;
struct Image {
    Allocation data;
    std::vector<ClipEntry> clips;
};
inline bool PrepareStream(Bytes bytes, const Bank& bank, const Member& member, std::vector<ClipEntry>& index) {
    if (bytes.empty() || bytes.size() != member.size || bytes.size() > MaxMember ||
        !member.clips || member.clips > bytes.size()/0xb0) return false;
    index.reserve(member.clips);
    std::size_t at = 0;
    while (at < bytes.size()) {
        if (index.size() >= member.clips || !Fits(bytes.size(), at, 16) ||
            std::memcmp(bytes.data()+at+4, "ANIMMAGICSTR", 12)) return false;
        at += 16;
        std::size_t extent{};
        ClipEntry clip{};
        if (!PreparePackage(bytes.subspan(at), at, bank, clip, extent)) return false;
        index.push_back(clip);
        at += extent;
    }
    std::sort(index.begin(), index.end(), [](auto a, auto b){ return a.sid < b.sid; });
    return index.size() == member.clips && std::adjacent_find(index.begin(), index.end(),
        [](auto a, auto b){ return a.sid == b.sid; }) == index.end();
}
inline std::unique_ptr<Image> Load(const std::filesystem::path& gameDir, const Bank& bank, const Member& member) {
    if (!member.size || member.size > MaxMember) return {};
    auto image = std::make_unique<Image>();
    image->data.reset(static_cast<unsigned char*>(VirtualAlloc(nullptr, member.size, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE)));
    if (!image->data) return {};
    Bytes bytes(image->data.get(), member.size);
    if (!Archive{}.ReadMember(gameDir/member.archive, member, bytes) || !DigestMatches(bytes, member.sha) ||
        !PrepareStream(bytes, bank, member, image->clips)) return {};
    DWORD previous{};
    if (!VirtualProtect(bytes.data(), bytes.size(), PAGE_READONLY, &previous)) return {};
    return image;
}
inline std::array<std::atomic<const Image*>,std::size(Members)> images{};
}

// A failed or absent sibling member cannot withdraw a published clip. Native jobs
// retain its pointer after replay, so published images live for the whole process.
inline void LoadBank(const std::filesystem::path& root, const Bank& bank) noexcept {
    for (const auto& member : StreamsFor(bank)) {
        auto& slot = detail::images[&member-Members];
        if (slot.load(std::memory_order_acquire)) continue;
        try {
            auto image = detail::Load(root, bank, member);
            const detail::Image* empty = nullptr;
            if (image && slot.compare_exchange_strong(empty, image.get(), std::memory_order_release)) image.release();
        } catch (...) { /* Ordinary playback continues without this optional member. */ }
    }
}
inline void Serve(const std::filesystem::path& root, std::stop_token stop, void (*service)(const std::filesystem::path&)=nullptr) {
    std::uint64_t served{};
    while (!stop.stop_requested()) {
        if (service) service(root);
        const auto pending = requestedBanks.load(std::memory_order_acquire) & ~served;
        if (!pending) {
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
            continue;
        }
        for (unsigned i=0; i<std::size(Banks) && !stop.stop_requested(); ++i) {
            const auto bit = std::uint64_t{1} << i;
            if (pending & bit) { LoadBank(root, Banks[i]); served |= bit; }
        }
    }
}
inline unsigned ReadyMembers(const Bank& bank) noexcept {
    unsigned ready{};
    for (const auto& member : StreamsFor(bank))
        ready += detail::images[&member-Members].load(std::memory_order_acquire) != nullptr;
    return ready;
}
inline std::uintptr_t Lookup(const Bank& bank, std::uint64_t sid) noexcept {
    for (const auto& member : StreamsFor(bank)) {
        const auto* image = detail::images[&member-Members].load(std::memory_order_acquire);
        if (image) {
            const auto* clip = detail::Find(image->clips, sid);
            if (clip) return reinterpret_cast<std::uintptr_t>(image->data.get() + clip->descriptor);
        }
    }
    return 0;
}
} // namespace tw_face_stream
