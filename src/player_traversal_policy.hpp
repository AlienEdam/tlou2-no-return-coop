// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <atomic>
#include <cstdint>
#include <string_view>

namespace standalone::player_traversal {
using Id=std::uint64_t;
enum class Action : unsigned { Other, Jump, Climb, Drop, Fall, FallingGrab, ClimbJump, Vault, Clamber };
constexpr const char* Actions[]{"other","jump","ledge climb up","ledge drop","fall","falling grab","unclassified stock traversal","stock vault","stock clamber"};
enum class Gate : unsigned { Owner, Ordinary, Dodge, Cover, Knife, SignedHold, Held, Paired, Unverified, Parent, Stale, Admission };
constexpr const char* Gates[]{"physical","ordinary","contextual dodge","cover impact","knife impact",
    "non-dodge hold","held","paired controller","unverified controller","attached parent","stale or dead owner","locator admission"};
enum class Mode { Legacy, Owner };
inline std::atomic<Mode> mode{Mode::Legacy};
inline Mode ParseMode(std::wstring_view option){return option==L"owner"?Mode::Owner:Mode::Legacy;}
inline constexpr bool Traversing(Action action){return action!=Action::Other&&action!=Action::ClimbJump;}
struct Signal {
    Action action{};
    bool solo{};
    bool operator==(const Signal&)const=default;
    explicit operator bool()const{return Traversing(action);}
    std::uint8_t Bits()const{return *this?static_cast<std::uint8_t>((static_cast<unsigned>(action)<<1)|(solo?32:0)):0;}
    static bool Parse(unsigned bits,Signal& out){
        if(!bits){out={};return true;}
        const auto kind=(bits&30)>>1;
        if((bits&~62u)||kind>static_cast<unsigned>(Action::Clamber)||!Traversing(static_cast<Action>(kind)))return false;
        out={static_cast<Action>(kind),(bits&32)!=0};return true;
    }
};
// The receive thread advances the epoch on withdrawal, a new life, or a changed traversal.
struct Witness {
    Signal signal{};
    std::uintptr_t actor{};
    Id received{},epoch{};
    const std::atomic<Id>* current{};
    bool operator==(const Witness&)const=default;
    bool Fresh(std::uintptr_t copy,Id now)const{
        return signal&&actor==copy&&copy&&received&&now>=received&&now-received<=250&&
               current&&epoch&&current->load(std::memory_order_acquire)==epoch;
    }
};
}
