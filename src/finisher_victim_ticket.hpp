#pragma once
#include <atomic>
#include <cstdint>

namespace standalone::finisher_release { inline std::atomic<bool> enabled{true}; }

namespace standalone::finisher_victim {
using Id=std::uint64_t;
inline std::atomic<bool> enabled{};
struct PlayerStage {
    Id scope{},episode{},wire{},move{},spawner{},occurrence{},host{},guest{};
    bool ended{};
    bool operator==(const PlayerStage&)const=default;
};
inline std::atomic<PlayerStage> received{};
}
