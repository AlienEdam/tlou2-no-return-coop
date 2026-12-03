#pragma once
#include "method6/src/online-multiplayer/world-sync/native-enemy-candidate-v15/r23_player_face.hpp"

namespace aim_face_asset_tests {
struct Character {
    std::uint64_t look;
    std::uint32_t skeleton, hierarchy;
};

inline nr_player_face::Result Draw(const Character& receiver, std::uint32_t requested,
                                  const nr_player_face::Asset& loaded, float phase) {
    const auto track = nr_player_face::FindTrack(loaded.sid);
    const auto bank = nr_player_face::Receiver(receiver.look, receiver.skeleton, receiver.hierarchy);
    const auto lookup = [&](std::uint32_t source, std::uint64_t sid) -> std::uintptr_t {
        return source == loaded.source && sid == loaded.sid ? 1 : 0;
    };
    const auto describe = [&](std::uintptr_t handle, nr_player_face::Asset& out) {
        if (handle != 1) return false;
        out = loaded;
        return true;
    };
    return nr_player_face::Resolve(track, bank, requested, phase, nullptr, lookup, describe, [](const auto&) {});
}

inline void Run() {
    constexpr std::uint64_t swim = 0x973b10e1bc98ab63ULL, patrol = 0xb24049aeb2888ba3ULL;
    constexpr Character young{swim, 0x9a018a16u, 0x1fc2728fu}, adult{patrol, 0xaa644c88u, 0x5abe1b4cu};
    constexpr Character originalSwim{swim, adult.skeleton, adult.hierarchy};
    constexpr Character dina{0x57e7ad8e62d36813ULL, 0x5810a940u, 0x7f459d9fu};
    constexpr std::uint64_t tense = 0x7c0c47e311164a21ULL, chunk = 0x87d96a37f50758c7ULL;
    for (const auto& actor : {young, adult, originalSwim, dina}) {
        const nr_player_face::Asset main{tense, actor.skeleton, actor.hierarchy, 1297};
        const nr_player_face::Asset streamed{chunk, actor.skeleton, actor.hierarchy, 31};
        const auto longDraw = Draw(actor, actor.skeleton, main, 1023.f);
        const auto chunkDraw = Draw(actor, actor.skeleton, streamed, 17.5f);
        Check(longDraw.pointer && longDraw.phase == 1023.f && !longDraw.remapped &&
              chunkDraw.pointer && chunkDraw.phase == 17.5f && !chunkDraw.remapped,
              "young SWIM, stock SWIM, Patrol and playable Dina retain the exact tense face and streamed phase");
    }

    const nr_player_face::Asset youngFace{chunk, young.skeleton, young.hierarchy, 31};
    const auto remapped = Draw(young, adult.skeleton, youngFace, 8.f);
    Check(remapped.pointer && remapped.remapped && remapped.phase == 8.f,
          "an adult-authored shared facial name on young Ellie resolves to the matching registered young clip");
    auto wrong = youngFace;
    wrong.hierarchy = adult.hierarchy;
    Check(!Draw(young, young.skeleton, wrong, 8.f).pointer, "a matching SID and namespace cannot admit the wrong facial hierarchy");
    wrong = youngFace;
    wrong.frames = 30;
    Check(!Draw(young, young.skeleton, wrong, 8.f).pointer && !Draw(young, young.skeleton, youngFace, 31.f).pointer,
          "a different streamed duration or out-of-range phase cannot enter young Ellie's replay");
    Check(!Draw(adult, young.skeleton, youngFace, 8.f).pointer && !Draw(dina, young.skeleton, youngFace, 8.f).pointer,
          "adult Ellie and playable Dina refuse a loaded young facial asset with the same SID");

    constexpr Character tommy{0x0002ac1221e074b5ULL, 0x8f4dda62u, 0xd246f7b5u};
    const nr_player_face::Asset eyes{0x45ae60e281f552cfULL, 0x4f0cc758u, 0xc1cca4f4u, 9};
    Check(Draw(tommy, eyes.source, eyes, 4.f).pointer && !Draw(young, eyes.source, eyes, 4.f).pointer,
          "the native shared-Abby eye retarget remains specific to playable Tommy");
    Check(!nr_player_face::FindTrack(0xd0246a93fdea6f9eULL) && !nr_player_face::FindTrack(0xeeb22f0c5ae4b1a8ULL),
          "ordinary relaxed look-at commands retain the existing native resolution path on every rig");
}
}
