#pragma once
#include "tw_face_stream_manifest.hpp"
#include <algorithm>
#include <atomic>
#include <iterator>
#include <span>

namespace tw_face_stream {
inline const Bank* ForRig(std::uint32_t space, std::uint32_t hierarchy) noexcept {
    for (const auto& bank : Banks)
        if (bank.space == space && bank.hierarchy == hierarchy) return &bank;
    return nullptr;
}
inline const Bank* ForBody(std::string_view family, std::string_view body) noexcept {
    for (const auto& bank : Banks)
        if (bank.family == family && bank.body == body) return &bank;
    return nullptr;
}
inline std::span<const Member> StreamsFor(const Bank& bank) {
    return std::span(Members).subspan(bank.first, bank.count);
}
template<std::size_t N>
inline bool Contains(const std::uint64_t (&keys)[N], std::uint64_t sid) noexcept {
    return std::binary_search(std::begin(keys), std::end(keys), sid);
}

// Only the cold worker reads archives. Animation jobs and the look preloader publish a rig request.
static_assert(std::size(Banks) <= 64);
inline std::atomic<std::uint64_t> requestedBanks{};
inline void Request(const Bank& bank) noexcept {
    if (!bank.count) return;
    const auto bit = std::uint64_t{1} << (&bank - Banks);
    if (!(requestedBanks.load(std::memory_order_relaxed) & bit))
        requestedBanks.fetch_or(bit, std::memory_order_release);
}
}
