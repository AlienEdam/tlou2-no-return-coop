#pragma once
#include "lib/join-run/native_memory.hpp"

namespace standalone::parry_fit {
using Word = std::uint64_t;
namespace mem = native_join::native;

// The candidate asks for the defender's current attack, reads its name, then
// compares it with the expected move. A missing attack cannot pass that test.
inline constexpr unsigned LoadName = 68, ReturnResult = 126;
inline constexpr Word CurrentAttack = 0xc6ab8232ef9ffaa9ULL;
struct Function {
    Word code, constants, kind, size, name, marker;
    unsigned reserved, words;
};

inline bool RefuseMissingAttack(Word frame, Word code, unsigned pc) {
    if (pc != LoadName) return false;
    unsigned argc{};
    Word result{}, fn{};
    if (!mem::Read(frame + 4, argc) || argc != 16 ||
        !mem::Read(frame + 0x18 + 16 * sizeof(Word), result) || result ||
        !mem::Read(frame + 8, fn)) return false;

    Function f{};
    Word getter{};
    if (!mem::Read(fn, f) || f.code != code || f.words != ReturnResult + 1 ||
        f.kind != 0x02284cbb38b9cf89ULL || f.name != 0x02e4ac765241dc77ULL ||
        f.marker != 0xdeadbeef1337f00dULL || f.size != 12 + 4 * (127 + 17) ||
        !mem::Read(f.constants + 5 * sizeof(Word), getter) || getter != CurrentAttack) return false;

    // Verify the call, operand, comparison, false branch and stock epilogue.
    constexpr std::array<Word, 8> getAndCompare{
        0x51015, 0x21143, 0x113143, 0x110101c, 0x105d, 0x101051, 0x6114a, 0x1110101d};
    constexpr std::array<Word, 3> falseBranch{0x101143, 0x111043, 0x107e2f};
    std::array<Word, 8> call{};
    std::array<Word, 3> branch{};
    Word ret{};
    if (!mem::Read(code + 63 * sizeof(Word), call) || call != getAndCompare ||
        !mem::Read(code + 84 * sizeof(Word), branch) || branch != falseBranch ||
        !mem::Read(code + ReturnResult * sizeof(Word), ret) || ret != 0x101000) return false;

    // Only this fiber owns the frame. Return the zero already in register 16.
    return mem::Write(frame, ReturnResult);
}
}
