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
#include <mutex>
#include <span>
#include <string_view>
#include <vector>

namespace tw_face_stream {
struct ArchiveBlock {
    std::uint64_t offset;
    std::uint32_t packed, unpacked;
    std::uint8_t kind;
};
struct ClipEntry { std::uint64_t sid; std::uint32_t descriptor; };
struct StreamManifest {
    const wchar_t* archive;
    std::uint32_t skip, size, space, hierarchy;
    std::array<unsigned char,32> sha;
    std::span<const ArchiveBlock> blocks;
    std::span<const ClipEntry> clips;
};
}
#include "tw_face_stream_manifest.hpp"

namespace tw_face_stream {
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

// Manifest offsets identify the physical DSAR extents of an uncompressed PSAR
// member. Verify its complete, decompressed SHA before interpreting a package.
inline bool ReadMember(const std::filesystem::path& archive, const StreamManifest& m, Bytes member) {
    if (member.empty() || member.size() != m.size || member.size() > MaxMember ||
        m.blocks.empty() || m.skip >= m.blocks.front().unpacked) return false;
    std::ifstream file(archive, std::ios::binary);
    if (!file) return false;
    std::vector<unsigned char> packed, plain;
    std::size_t used = 0, skip = m.skip;
    for (const auto& block : m.blocks) {
        if (used == member.size() || !block.unpacked || block.unpacked > MaxBlock ||
            block.packed > MaxBlock + MaxBlock / 255 + 16) return false;
        plain.resize(block.unpacked);
        if (block.kind == 254) {
            if (block.packed) return false;
            std::fill(plain.begin(), plain.end(), static_cast<unsigned char>(0));
        } else {
            if (!block.packed || (block.kind != 0 && block.kind != 3) ||
                block.offset > static_cast<std::uint64_t>((std::numeric_limits<std::streamoff>::max)())) return false;
            file.seekg(static_cast<std::streamoff>(block.offset));
            if (!file) return false;
            if (block.kind == 0) {
                if (block.packed != block.unpacked ||
                    !file.read(reinterpret_cast<char*>(plain.data()), block.packed)) return false;
            } else {
                packed.resize(block.packed);
                if (!file.read(reinterpret_cast<char*>(packed.data()), block.packed) ||
                    !DecodeLz4(packed, plain)) return false;
            }
        }
        const auto take = (std::min)(plain.size() - skip, member.size() - used);
        std::memcpy(member.data() + used, plain.data() + skip, take);
        used += take;
        skip = 0;
    }
    return used == member.size();
}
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

// Both verified streams contain one-page 0x0a79 packages with exactly three
// named items, one exported ANIM and one relocation to its compressed channels.
// Reproduce every write performed by retail PreparePackage for this layout.
inline bool PreparePackage(Bytes remaining, std::size_t packageAt, const StreamManifest& m,
                           std::size_t& extent) {
    constexpr std::size_t pageStart = 0xb0;
    if (remaining.size() < pageStart || Read<std::uint16_t>(remaining.data()) != 0xa79) return false;
    const auto u32 = [&](std::size_t offset) { return Read<std::uint32_t>(remaining.data() + offset); };
    if (u32(4) != 0xa8 || u32(8) != 0 || u32(0x10) != 1 || u32(0x14) != 0x2c ||
        u32(0x18) != 8 || u32(0x1c) != 0x38 || u32(0x2c) != pageStart || u32(0x34) != 0 ||
        u32(0x38) != 0 || u32(0x3c) != 0xa0 || u32(0x40) != 1 ||
        std::any_of(remaining.begin() + 0x44, remaining.begin() + 0x98, [](auto x){ return x != 0; }) ||
        u32(0xa0) != 0) return false;
    const auto pageSize = u32(0x30);
    if (!Fits(remaining.size(), pageStart, pageSize) || pageSize < 0x80) return false;
    const auto page = remaining.subspan(pageStart, pageSize);
    if (Read<std::uint16_t>(page.data() + 0x12) != 3) return false;
    constexpr std::array<std::string_view,3> kinds{"ANIM", "PAK_LOGIN_TABLE", "VRAM_DESC_TABLE"};
    constexpr std::array<std::uint32_t,3> relativeItems{0, 104, 168};
    constexpr std::uint64_t marker = 0x1234500012345ull;
    std::array<Item,3> items{};
    for (std::size_t k = 0; k < items.size(); ++k) {
        auto& item = items[k];
        auto* entry = page.data() + 0x14 + 16*k;
        item.at = Read<std::uint32_t>(entry + 8);
        if (!Fits(page.size(), item.at, k == 0 ? 0x60 : 0x28) || item.at < 0x80 ||
            item.at != std::uint64_t(items[0].at) + relativeItems[k]) return false;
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
    const auto* expected = Find(m.clips, anim.sid);
    const auto exportAt = u32(0x0c);
    constexpr std::uint32_t contentAt = 0x50;
    const auto* content = page.data() + contentAt;
    const auto frames = Read<std::uint16_t>(content + 0x22);
    if (!expected || expected->descriptor != packageAt + pageStart + anim.at ||
        !Fits(page.size(), exportAt, 0x40) ||
        Read<std::uint32_t>(page.data() + exportAt + 0x30) != 1 ||
        Read<std::uint32_t>(page.data() + exportAt + 0x38) != 0 ||
        Read<std::uint32_t>(page.data() + exportAt + 0x3c) != anim.at ||
        u32(0xa4) != std::uint64_t(anim.at) + 0x38 ||
        Read<std::uint64_t>(descriptor + 0x38) != contentAt ||
        Read<std::uint32_t>(descriptor + 0x34) != 0x19 ||
        Read<std::uint32_t>(descriptor + 0x50) != m.space ||
        Read<std::uint64_t>(descriptor + 0x58) != 0 ||
        Read<std::uint32_t>(content + 4) != m.hierarchy || !frames || frames > 31 ||
        !Fits(anim.at - contentAt, 0, Read<std::uint32_t>(content + 8))) return false;
    for (std::size_t k = 0; k < items.size(); ++k) {
        const auto& item = items[k];
        auto* dest = page.data() + item.at;
        Store(page.data() + 0x14 + k*16, reinterpret_cast<std::uintptr_t>(page.data() + item.nameOffset));
        Store(dest, item.nameOffset - item.at);
        Store(dest + 0x18, item.sid);
        Store(dest + 0x20, item.type);
    }
    Store(descriptor + 0x38, reinterpret_cast<std::uintptr_t>(content));
    extent = pageStart + page.size();
    return true;
}
inline bool PrepareStream(Bytes member, const StreamManifest& m) {
    if (member.empty() || member.size() != m.size || member.size() > MaxMember || m.clips.empty()) return false;
    std::uint64_t previous = 0;
    for (const auto& clip : m.clips) {
        if (clip.sid <= previous || !Fits(member.size(), clip.descriptor, 0x60)) return false;
        previous = clip.sid;
    }
    std::size_t at = 0, count = 0;
    while (at < member.size()) {
        if (!Fits(member.size(), at, 16) || std::memcmp(member.data() + at + 4, "ANIMMAGICSTR", 12)) return false;
        at += 16;
        std::size_t extent;
        if (!PreparePackage(member.subspan(at), at, m, extent)) return false;
        at += extent;
        ++count;
    }
    return count == m.clips.size();
}

struct Release { void operator()(unsigned char* p) const noexcept { if (p) VirtualFree(p, 0, MEM_RELEASE); } };
using Allocation = std::unique_ptr<unsigned char,Release>;
inline Allocation Load(const std::filesystem::path& gameDir, const StreamManifest& m) {
    if (!m.size || m.size > MaxMember) return {};
    Allocation data(static_cast<unsigned char*>(VirtualAlloc(nullptr, m.size, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE)));
    if (!data) return {};
    Bytes bytes(data.get(), m.size);
    if (!ReadMember(gameDir / m.archive, m, bytes) || !DigestMatches(bytes, m.sha) || !PrepareStream(bytes, m)) return {};
    DWORD previous{};
    if (!VirtualProtect(data.get(), m.size, PAGE_READONLY, &previous)) return {};
    return data;
}
struct Storage {
    std::mutex loading;
    std::atomic<const unsigned char*> data{};
};
inline std::array<Storage,std::size(Streams)> stores{};
}

// Called outside animation jobs. Each rig publishes independently. Published
// buffers remain immutable for the entire process, including pending native jobs.
inline void Initialize(const std::filesystem::path& gameDir) noexcept {
    for (std::size_t i = 0; i < std::size(Streams); ++i) {
        auto& store = detail::stores[i];
        if (store.data.load(std::memory_order_acquire)) continue;
        try {
            std::lock_guard lock(store.loading);
            if (store.data.load(std::memory_order_relaxed)) continue;
            auto data = detail::Load(gameDir, Streams[i]);
            if (data) store.data.store(data.release(), std::memory_order_release);
        } catch (...) { /* A failed member leaves this rig on its ordinary lookup path. */ }
    }
}
inline std::uintptr_t Lookup(std::uint32_t space, std::uint32_t hierarchy, std::uint64_t sid) noexcept {
    for (std::size_t i = 0; i < std::size(Streams); ++i) {
        const auto& manifest = Streams[i];
        if (manifest.space != space || manifest.hierarchy != hierarchy) continue;
        const auto* base = detail::stores[i].data.load(std::memory_order_acquire);
        const auto* clip = base ? detail::Find(manifest.clips, sid) : nullptr;
        return clip ? reinterpret_cast<std::uintptr_t>(base + clip->descriptor) : 0;
    }
    return 0;
}
}
