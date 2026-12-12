#pragma once
#include "../src/parry_fit_guard.hpp"
#include <fstream>
#include <future>
#include <stdexcept>

namespace parry_fit_tests {
using namespace standalone::parry_fit;
extern "C" {
void NrTestParryDispatch(void* frame, const Word* code);
void NrTestParryResume();
extern void* NrSearchStock[4];
extern std::atomic<unsigned> NrRescueFrameCount;
}
inline void Check(bool ok) {
    if (!ok) throw std::runtime_error("parry fit dispatch regression");
}

inline void Run(const char* bank = nullptr) {
    struct Frame {
        unsigned pc{LoadName}, argc{16};
        Word fn{}, parent{};
        std::array<Word, 65> regs{};
    } frame;
    static_assert(offsetof(Frame, regs) == 0x18);
    std::array<Word,127> code{};
    std::array<Word,17> constants{};
    Function fn{0,0,0x02284cbb38b9cf89ULL,588,0x02e4ac765241dc77ULL,0xdeadbeef1337f00dULL,0,127};
    if (bank) {
        std::ifstream in(bank, std::ios::binary);
        in.seekg(0x1c368);
        Check(bool(in.read(reinterpret_cast<char*>(&fn), sizeof(fn))));
        in.seekg(fn.code);
        Check(bool(in.read(reinterpret_cast<char*>(code.data()), sizeof(code))));
        in.seekg(fn.constants);
        Check(bool(in.read(reinterpret_cast<char*>(constants.data()), sizeof(constants))));
    } else {
        constexpr std::array<Word,8> call{0x51015,0x21143,0x113143,0x110101c,0x105d,0x101051,0x6114a,0x1110101d};
        std::copy(call.begin(), call.end(), code.begin()+63);
        code[84]=0x101143; code[85]=0x111043; code[86]=0x107e2f;
        code[ReturnResult]=0x101000;
        constants[5]=CurrentAttack;
    }
    fn.code=reinterpret_cast<Word>(code.data());
    fn.constants=reinterpret_cast<Word>(constants.data());
    frame.fn=reinterpret_cast<Word>(&fn);
    const auto stock=NrSearchStock[3];
    NrSearchStock[3]=reinterpret_cast<void*>(&NrTestParryResume);
    const auto savedCount=NrRescueFrameCount.load();
    auto dispatch=[&](unsigned pc) {
        frame.pc=pc;
        NrTestParryDispatch(&frame,code.data());
        return frame.pc;
    };
    // Replay the last two VM operations on a worker. The caller owns the
    // completion counter. A null load models the dump's nonreturn and leaves
    // it outstanding. Both a stock comparison and a stock return complete it.
    Word currentAttack = 0x5a2297e68261a890ULL;
    auto rate = [&](bool guarded, const Word* attack, bool completes, bool expected) {
        std::promise<bool> completion;
        auto counter = completion.get_future();
        frame.pc = LoadName;
        frame.regs[16] = reinterpret_cast<Word>(attack);
        std::async(std::launch::async, [&] {
            if (guarded) dispatch(LoadName);
            if (frame.pc == ReturnResult) {
                completion.set_value(frame.regs[16] != 0);
            } else {
                Check(frame.pc == LoadName);
                const auto* result = reinterpret_cast<const Word*>(frame.regs[16]);
                if (result) completion.set_value(*result == currentAttack);
            }
        }).get();
        const auto state = counter.wait_for(std::chrono::milliseconds(1));
        Check(state == (completes ? std::future_status::ready : std::future_status::timeout));
        if (completes) Check(counter.get() == expected);
    };
    try {
        for (unsigned tracing : {0u,1u}) {
            NrRescueFrameCount.store(tracing);
            rate(false, nullptr, false, false);
            rate(true, nullptr, true, false);
            Check(frame.pc == ReturnResult);
            rate(true, &currentAttack, true, true);
            Check(frame.pc == LoadName);
            const Word otherAttack = 1;
            rate(true, &otherAttack, true, false);
            frame.regs[16]=0;
            Check(dispatch(LoadName-1)==LoadName-1);
            ++constants[5]; Check(dispatch(LoadName)==LoadName); --constants[5];
            ++code[ReturnResult]; Check(dispatch(LoadName)==LoadName); --code[ReturnResult];
            ++code[66]; Check(dispatch(LoadName)==LoadName); --code[66];
            --frame.argc; Check(dispatch(LoadName)==LoadName); ++frame.argc;
        }
    } catch (...) {
        NrSearchStock[3]=stock; NrRescueFrameCount.store(savedCount); throw;
    }
    NrSearchStock[3]=stock; NrRescueFrameCount.store(savedCount);
    std::puts("PASS r409 missing defender attack releases the parry fit job through the stock false return");
}
}
