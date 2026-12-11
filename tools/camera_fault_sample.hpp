#pragma once
#include <windows.h>
#include <array>
#include <cstdint>
#include <cstring>
#include <optional>
#include <ostream>
#include <span>

// Read only after a freeze, from the worker's already copied stack. Both the
// OS exception record and its saved fault context must identify the same read.
namespace camera_fault_sample {
using Word = std::uint64_t;
inline constexpr Word faultRva = 0xedd0bf;
struct Request { Word action, player, otherRow; };

template<class T> T Load(std::span<const BYTE> bytes, size_t offset) {
    T value{};
    std::memcpy(&value, bytes.data() + offset, sizeof(value));
    return value;
}
inline std::optional<Request> Find(std::span<const BYTE> stack, Word image) {
    if (!image) return {};
    unsigned records{}, contexts{};
    Request request{};
    for (size_t i = 0; i + sizeof(Word) <= stack.size(); i += sizeof(Word)) {
        if (Load<Word>(stack, i) != image + faultRva) continue;
        constexpr size_t address = offsetof(EXCEPTION_RECORD, ExceptionAddress);
        if (i >= address && stack.size() - (i-address) >= sizeof(EXCEPTION_RECORD)) {
            const auto e = Load<EXCEPTION_RECORD>(stack, i-address);
            if (e.ExceptionCode == EXCEPTION_ACCESS_VIOLATION && e.NumberParameters == 2 &&
                e.ExceptionInformation[0] == 0 && e.ExceptionInformation[1] == 0) ++records;
        }
        constexpr size_t rip = offsetof(CONTEXT, Rip);
        if (i < rip) continue;
        // All the integer registers needed here precede RIP. The tail of the
        // saved context can extend past the helper's 64 KiB window.
        const size_t start = i-rip;
        const auto flags = Load<DWORD>(stack, start + offsetof(CONTEXT, ContextFlags));
        constexpr DWORD required = CONTEXT_CONTROL | CONTEXT_INTEGER;
        if ((flags & required) != required) continue;
        if (Load<Word>(stack,start+offsetof(CONTEXT,Rax)) || Load<Word>(stack,start+offsetof(CONTEXT,Rcx))) continue;
        request = {Load<Word>(stack,start+offsetof(CONTEXT,Rbx)), Load<Word>(stack,start+offsetof(CONTEXT,Rdi)),
                   Load<Word>(stack,start+offsetof(CONTEXT,Rsi))};
        ++contexts;
    }
    if (records != 1 || contexts != 1 || !request.action || !request.player) return {};
    return request;
}
template<class T, class Read>
T Field(std::ostream& out, const char* key, Word parent, Word offset, Read& read) {
    T value{};
    out << '"' << key << "\":";
    if (!parent || !read(parent+offset, value)) {
        out << "null";
        return {};
    }
    out << +value;
    return value;
}
template<class Read>
void Handle(std::ostream& out, Word address, Read& read) {
    out << '{';
    const auto slot = Field<Word>(out,"slot",address,0,read);
    out << ','; Field<DWORD>(out,"generation",address,8,read);
    out << ','; const auto body = Field<Word>(out,"slotBody",slot,8,read);
    out << ','; Field<DWORD>(out,"bodyGeneration",body,0x94,read);
    out << ','; Field<BYTE>(out,"bodyFlags",body,0xc,read);
    out << ','; Field<Word>(out,"bodyId",body,0xc0,read);
    out << '}';
}
template<class Read>
void Write(std::ostream& out, Request request, Word image, Read read) {
    out << "{\"action\":" << request.action << ",\"requestedPlayer\":" << request.player
        << ",\"selectedOtherRow\":" << request.otherRow << ',';
    Field<DWORD>(out,"actionGeneration",request.action,0x94,read);
    out << ','; Field<DWORD>(out,"requestedGeneration",request.player,0x94,read);
    out << ','; Field<Word>(out,"requestedId",request.player,0xc0,read);
    out << ','; Field<Word>(out,"lineageId",request.action,0xd18,read);
    out << ','; Field<DWORD>(out,"lineageStep",request.action,0xd20,read);
    out << ','; Field<DWORD>(out,"lineageContext",request.action,0xd24,read);
    out << ','; auto definition = Field<Word>(out,"definition",request.action,0xe90,read);
    out << ','; Field<Word>(out,"observedDefinitionName",definition,0,read);
    out << ",\"orderedRoles\":[";
    for (unsigned i=0; i<4; ++i) {
        if (i) out << ',';
        Handle(out,request.action+0x1108+16*i,read);
    }
    out << "],\"registeredRows\":[";
    for (unsigned i=0; i<4; ++i) {
        if (i) out << ',';
        out << '{';
        const auto row = Field<Word>(out,"address",request.action,0x10e8+8*i,read);
        out << ','; const auto table = Field<Word>(out,"table",row,0,read);
        out << ','; Field<Word>(out,"action",row,0x10,read);
        out << ','; Field<Word>(out,"capturedId",row,0x40,read);
        out << ",\"actor\":";
        // Same three pinned stock row types as tw_player_paired::ObserveRows.
        if (table == image+0x2d1bc98) Handle(out,row+0x1c0,read);
        else if (table == image+0x2d1f8e0 || table == image+0x2d1b728) Handle(out,row+0xd0,read);
        else out << "null";
        out << '}';
    }
    out << "]}";
}
}
