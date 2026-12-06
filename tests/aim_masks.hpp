#pragma once
#include "../src/tw_player_pose_copy.hpp"
#include <array>
#include <cstdint>
#include <initializer_list>
#include <stdexcept>

// Implemented by the same Twelve Weeks codec used by both standalone seats.
bool AnimListValid(const std::uint32_t*, std::uint32_t);
std::uint32_t NetAnimEncode(const std::uint32_t*, std::uint32_t,
    std::uint8_t*, std::uint32_t, std::uint8_t*);
std::uint32_t NetAnimDecode(int, const std::uint8_t*, std::uint32_t,
    std::uint8_t, std::uint32_t*, std::uint32_t);

namespace aim_mask_tests {
inline void Units() {
    using standalone::tw_player_pose::KeepBlendBase;
    constexpr std::uint32_t header=0x20003, term=0x20004, empty=0x2000d,
                            blend=0x60008, feather=0xc0009, copy=0x3000f;
    const auto require=[](bool ok, const char* reason) {
        if (!ok) throw std::runtime_error(reason);
    };
    // Both full-opacity and zero-weight masks must drop their whole overlay.
    // Ordinary mode-1 blending unions joint masks at both endpoints.
    for (const auto opcode : {blend, feather}) {
        for (const auto weight : {0u, 0x3f800000u}) {
            for (const auto destination : {4u, 7u}) {
                std::array<std::uint32_t,12> cmd{opcode,4,7,destination,1,weight};
                const auto original=cmd;
                require(KeepBlendBase(cmd.data(),cmd.data())==4 &&
                    cmd[0]==0x4000f && cmd[1]==4 && cmd[2]==destination && cmd[3]==0,
                    "failed overlay copies the base and its masks into the selected slot");
                for (unsigned i=4;i<cmd.size();++i)
                    require(cmd[i]==original[i],"in-place base copy writes only its four native dwords");
            }
        }
    }
    std::array<std::uint32_t,4> same{feather,8,8,8},third{blend,1,2,0},out{};
    require(KeepBlendBase(same.data(),out.data())==4 && out[1]==8 && out[2]==8 && !out[3],
            "a base shared with the overlay is a valid self-copy");
    const auto before=out;
    require(KeepBlendBase(third.data(),out.data())==0 && out==before,
            "a failed overlay with an ambiguous third destination leaves the output intact");

    const auto valid=[](std::initializer_list<std::uint32_t> words) {
        return AnimListValid(words.begin(),static_cast<std::uint32_t>(words.size()));
    };
    require(valid({header,2,empty,1,copy,1,0,term,0}),
            "copying a proven base may be slot zero's sole producer");
    require(!valid({header,2,copy,0,0,term,0}) &&
            !valid({header,2,copy,1,0,term,0}) &&
            !valid({header,2,empty,0,copy,1,0,term,0}),
            "a read, a self-copy, or another slot zero writer cannot establish a missing copy source");
    require(!valid({header,2,empty,0,copy,2,0,term,0}) &&
            !valid({header,2,empty,0,copy,0,2,term,0}),
            "copy operands must fall within the declared pose slots");
    require(valid({header,3,empty,1,empty,2,blend,1,2,0,1,0x3f800000,term,0}) &&
            !valid({header,3,empty,1,empty,2,blend,1,2,0,1,0x3f800000,copy,0,2,term,0}),
            "a healthy legacy blend stays accepted but cannot prove a write to a third slot");
    require(valid({header,3,empty,1,empty,2,feather,1,2,1,3,0x3f800000,0,0,0,0,4,5,
                   blend,2,1,1,1,0x3f800000,copy,1,0,term,0}),
            "genuine feather, full-body blend and copied final pose compose");

    // The wire grammar already supports exact copies as raw escapes. A padded
    // upstream copy must also keep the codec's following slot cursor in sync.
    const std::array<std::uint32_t,18> frame{
        header,64,empty,63,copy,63,1,0x4000f,1,0,0x12345678,empty,2,copy,0,0,term,0};
    require(AnimListValid(frame.data(),static_cast<std::uint32_t>(frame.size())),
            "copy source tracking covers slot 63 and survives a padded copy and self-copy");
    std::array<std::uint8_t,144> packed{};
    std::array<std::uint32_t,18> decoded{};
    std::uint8_t epoch{};
    const auto bits=NetAnimEncode(frame.data(),static_cast<std::uint32_t>(frame.size()),
                                 packed.data(),static_cast<std::uint32_t>(packed.size()),&epoch);
    require(bits && NetAnimDecode(1,packed.data(),bits,epoch,decoded.data(),
                        static_cast<std::uint32_t>(decoded.size()))==frame.size() && decoded==frame,
            "wire copy chain round-trips exactly through the live player animation codec");
}
}
