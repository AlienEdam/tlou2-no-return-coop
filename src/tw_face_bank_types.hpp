#pragma once
#include <array>
#include <cstdint>
#include <string_view>

namespace tw_face_stream {
struct Member {
    const wchar_t* archive;
    std::uint32_t entry, size, clips;
    std::array<unsigned char,16> nameHash;
    std::array<unsigned char,32> sha;
};
inline constexpr unsigned NoPackage = 0xff;
struct Bank {
    std::string_view family, body;
    std::uint32_t space, hierarchy;
    unsigned first, count;
    std::array<unsigned,2> packages;
};
}
