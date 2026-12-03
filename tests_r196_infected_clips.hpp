#pragma once
#include <array>
#include <cstdint>
#include <iostream>
#include <span>
#include <stdexcept>
#include <string>

namespace r196_tests {
enum class Asset { Absent, Matching, Across, WrongName, WrongSource, NoData };
enum class Pick { Empty, Global, ReceivingTable, Refused };
struct Case {Asset global,table;Pick expected;};
// The native fixture processes the signed-channel payload through StoreAt and BuildJob.
void DrawCases(unsigned encounter,std::uint32_t source,std::uint64_t clip,std::span<const Case> cases);
std::string ResolverStatus();
inline void Run(){
    constexpr std::array cases{
        Case{Asset::Across,Asset::Matching,Pick::Global},
        Case{Asset::Absent,Asset::Across,Pick::ReceivingTable},
        Case{Asset::WrongName,Asset::Across,Pick::ReceivingTable},
        Case{Asset::WrongSource,Asset::Matching,Pick::ReceivingTable},
        Case{Asset::NoData,Asset::Matching,Pick::ReceivingTable},
        Case{Asset::Matching,Asset::Across,Pick::Global},
        Case{Asset::Absent,Asset::Absent,Pick::Empty},
        Case{Asset::WrongSource,Asset::WrongSource,Pick::Refused},
        Case{Asset::Absent,Asset::NoData,Pick::Refused}
    };
    DrawCases(1,0x74ee4562,0x6b80c7c5b15aa639ull,cases);
    DrawCases(2,0x2696d0b4,0xa9992f00e840c7aeull,cases);
    DrawCases(3,0x196a11,0x1960123456789abcull,cases);
    const auto status=ResolverStatus();
    if(status.find("\"acceptedAcrossHierarchy\":3,\"trueMisses\":1,\"refusedCandidateClips\":2")==std::string::npos)
        throw std::runtime_error("matched infected source outcomes missing from the resolver journal");
    std::cout<<status<<'\n'<<"PASS r196 matched infected clip resolution across authored hierarchies and same-slot misses\n";
}
}
