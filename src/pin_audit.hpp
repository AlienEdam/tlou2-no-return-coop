#pragma once
#include "pin_match.hpp"
#include "third_party/minhook/include/MinHook.h"
#include <algorithm>
#include <array>
#include <iomanip>
#include <map>
#include <optional>
#include <sstream>
#include <tuple>
#include <vector>

namespace standalone::pin_audit {
using pin_match::Bytes;
using pin_match::Hash;
using pin_match::Pin;
using Buffer = std::vector<std::uint8_t>;

inline bool ReadLive(std::uintptr_t at, void* data, std::size_t size) {
    SIZE_T copied{};
    return ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(at), data, size, &copied) && copied == size;
}
inline bool Contains(std::uintptr_t start, std::size_t size, std::uintptr_t point, std::size_t length) {
    return point >= start && length <= size && point-start <= size-length;
}
inline bool Overlap(std::uintptr_t a, std::size_t n, std::uintptr_t b, std::size_t m) {
    return a <= b ? b-a < n : a-b < m;
}
inline std::optional<std::uintptr_t> Destination(Bytes bytes, std::uintptr_t entry) {
    std::uintptr_t target{};
    if (bytes.size() >= 5 && bytes[0] == 0xe9) {
        std::int32_t relative{};
        std::memcpy(&relative, bytes.data()+1, sizeof(relative));
        target = entry + 5 + static_cast<std::intptr_t>(relative);
    } else if (bytes.size() >= 14 && bytes[0] == 0xff && bytes[1] == 0x25 &&
               !bytes[2] && !bytes[3] && !bytes[4] && !bytes[5]) {
        std::memcpy(&target, bytes.data()+6, sizeof(target));
    } else if (bytes.size() >= 12 && bytes[0] == 0x48 && bytes[1] == 0xb8 && bytes[10] == 0xff && bytes[11] == 0xe0) {
        std::memcpy(&target, bytes.data()+2, sizeof(target));
    }
    return target ? std::optional{target} : std::nullopt;
}
inline bool ForeignEntry(Bytes live, Bytes disk, const Pin& pin, std::uintptr_t address) {
    const auto prefix = (std::min)(live.size(), std::size_t{14});
    return live.size() == pin.size && disk.size() == pin.size && Hash(disk) == pin.expected &&
           Destination(live, address) && std::equal(live.begin()+prefix, live.end(), disk.begin()+prefix);
}

inline std::string ModuleAt(std::uintptr_t address) {
    HMODULE module{};
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            reinterpret_cast<LPCWSTR>(address), &module)) return {};
    std::array<wchar_t, 32768> path{};
    const auto count = GetModuleFileNameW(module, path.data(), static_cast<DWORD>(path.size()));
    if (!count || count >= path.size()) return {};
    std::wstring_view name(path.data(), count);
    name.remove_prefix(name.find_last_of(L"\\/")+1);
    const auto size = WideCharToMultiByte(CP_UTF8, 0, name.data(), static_cast<int>(name.size()), nullptr, 0, nullptr, nullptr);
    std::string out(size, '\0');
    WideCharToMultiByte(CP_UTF8, 0, name.data(), static_cast<int>(name.size()), out.data(), size, nullptr, nullptr);
    for (auto& c : out) if (static_cast<unsigned char>(c) < 32) c = '?';
    return out;
}
inline std::string JumpOwner(Bytes prefix, std::uintptr_t address) {
    const auto first = Destination(prefix, address);
    if (!first) return {};
    std::array<std::uint8_t, 14> relay{};
    // A short relay can end at a page boundary.
    for (const std::size_t size : {14, 12, 5}) {
        if (!ReadLive(*first, relay.data(), size)) continue;
        if (const auto second = Destination(Bytes(relay).first(size), *first)) {
            if (auto owner = ModuleAt(*second); !owner.empty()) return owner;
        }
        break;
    }
    return ModuleAt(*first);
}

// Only attribute a jump if its instruction contains the first changed byte.
inline std::optional<std::size_t> ChangedJump(Bytes live, std::uintptr_t address, std::size_t diff) {
    if (diff >= live.size()) return {};
    const auto begin = diff > 13 ? diff-13 : 0;
    for (auto at=begin; at<=diff; ++at) {
        const auto tail = live.subspan(at);
        if (!Destination(tail,address+at)) continue;
        const std::size_t width = tail[0]==0xe9 ? 5 : (tail[0]==0xff ? 14 : 12);
        if (diff-at < width) return at;
    }
    return {};
}

template<class Read> bool Sections(Read read, std::vector<IMAGE_SECTION_HEADER>& out) {
    IMAGE_DOS_HEADER dos{};
    IMAGE_NT_HEADERS64 nt{};
    if (!read(0, &dos, sizeof(dos)) || dos.e_magic != IMAGE_DOS_SIGNATURE || dos.e_lfanew < 0 ||
        !read(dos.e_lfanew, &nt, sizeof(nt)) || nt.Signature != IMAGE_NT_SIGNATURE ||
        nt.OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC || !nt.FileHeader.NumberOfSections ||
        nt.FileHeader.NumberOfSections > 96) return false;
    out.resize(nt.FileHeader.NumberOfSections);
    const auto at = std::size_t(dos.e_lfanew) + offsetof(IMAGE_NT_HEADERS64, OptionalHeader) + nt.FileHeader.SizeOfOptionalHeader;
    if (!read(at, out.data(), out.size()*sizeof(out.front()))) return false;
    for (const auto& s : out)
        if (!Contains(0, nt.OptionalHeader.SizeOfImage, s.VirtualAddress, s.Misc.VirtualSize)) return false;
    return true;
}
struct Audit {
    struct Block { std::uintptr_t rva; bool code; Buffer bytes; };
    struct Record {
        Pin pin;
        bool foreign{}, code{};
        std::string module;
        Buffer baseline;
        std::uint64_t baselineHash{};
    };
    using Key = std::tuple<std::uintptr_t, std::size_t, std::uint64_t>;
    std::uintptr_t base{};
    std::vector<Block> blocks;
    std::vector<IMAGE_SECTION_HEADER> diskSections;
    std::map<Key, Record> pins;
    std::vector<std::pair<std::uintptr_t, std::size_t>> own;
    HANDLE file{INVALID_HANDLE_VALUE};
    Pin failure{};
    std::uint64_t observed{}, enabledAt{};
    std::uintptr_t racedAt{};
    std::size_t racedSize{};
    bool armed{}, audited{};
    std::string foreignJson{"[]"}, lateJson{"[]"};

    ~Audit() { CloseDisk(); }
    void CloseDisk() { if (file != INVALID_HANDLE_VALUE) { CloseHandle(file); file = INVALID_HANDLE_VALUE; } }
    bool Snapshot(std::uintptr_t image) {
        base = image;
        std::vector<IMAGE_SECTION_HEADER> sections;
        if (!Sections([&](auto rva, auto* p, auto n){ return ReadLive(base+rva, p, n); }, sections)) return false;
        for (const auto& s : sections) {
            if (!(s.Characteristics & IMAGE_SCN_MEM_READ) || (s.Characteristics & IMAGE_SCN_MEM_DISCARDABLE)) continue;
            const auto size = (std::min)(s.Misc.VirtualSize, s.SizeOfRawData);
            const auto end = base+s.VirtualAddress+size;
            for (auto at = base+s.VirtualAddress; at < end;) {
                MEMORY_BASIC_INFORMATION page{};
                if (!VirtualQuery(reinterpret_cast<void*>(at), &page, sizeof(page))) return false;
                const auto next = (std::min)(end, reinterpret_cast<std::uintptr_t>(page.BaseAddress)+page.RegionSize);
                if (next <= at) return false;
                if (page.State == MEM_COMMIT && !(page.Protect & (PAGE_NOACCESS | PAGE_GUARD))) {
                    Block part{at-base, (s.Characteristics & IMAGE_SCN_MEM_EXECUTE) != 0, Buffer(next-at)};
                    if (!ReadLive(at, part.bytes.data(), part.bytes.size())) return false;
                    if (!blocks.empty() && blocks.back().code == part.code &&
                        blocks.back().rva + blocks.back().bytes.size() == part.rva)
                        blocks.back().bytes.insert(blocks.back().bytes.end(), part.bytes.begin(), part.bytes.end());
                    else blocks.push_back(std::move(part));
                }
                at = next;
            }
        }
        return !blocks.empty();
    }
    Block* Find(std::uintptr_t rva, std::size_t size) {
        for (auto& b : blocks) if (Contains(b.rva, b.bytes.size(), rva, size)) return &b;
        return nullptr;
    }
    bool ReadFileAt(std::size_t offset, void* out, std::size_t size) const {
        LARGE_INTEGER pos{}; pos.QuadPart = offset;
        DWORD got{};
        return file != INVALID_HANDLE_VALUE && size <= MAXDWORD && SetFilePointerEx(file, pos, nullptr, FILE_BEGIN) &&
               ReadFile(file, out, static_cast<DWORD>(size), &got, nullptr) && got == size;
    }
    bool OpenDisk(const wchar_t* path) {
        file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
        return Sections([&](auto at, auto* p, auto n){return ReadFileAt(at,p,n);}, diskSections);
    }
    Buffer Disk(std::uintptr_t rva, std::size_t size) const {
        for (const auto& s : diskSections) {
            if (!Contains(s.VirtualAddress, s.SizeOfRawData, rva, size)) continue;
            Buffer bytes(size);
            if (ReadFileAt(std::size_t(s.PointerToRawData)+(rva-s.VirtualAddress), bytes.data(), size)) return bytes;
            break;
        }
        return {};
    }
    bool Refuse(Pin pin, std::uint64_t hash) {
        if (!failure.name) {
            failure = pin; observed = hash;
            start_report::Note(pin.rva, pin.size);
        }
        return false;
    }
    bool CheckSample(Record& record, Bytes sample, bool code) {
        const auto& pin = record.pin;
        const auto hash = Hash(sample);
        if (hash == pin.expected) return true;
        const auto disk = Disk(pin.rva, pin.size);
        if (!code || !ForeignEntry(sample, disk, pin, base+pin.rva)) return Refuse(pin, hash);
        for (const auto& [at,size] : own) if (Overlap(at,size,pin.rva,pin.size)) return Refuse(pin,hash);
        record.foreign = true;
        record.module = JumpOwner(sample, base+pin.rva);
        return true;
    }
    bool Match(Pin pin) {
        if (!pin.name) pin.name = "retail binding";
        auto& rec = pins.try_emplace({pin.rva,pin.size,pin.expected}, Record{pin}).first->second;
        const auto block = Find(pin.rva,pin.size);
        if (!block || !pin.size) return Refuse(pin,0);
        const auto early = Bytes(block->bytes).subspan(pin.rva-block->rva,pin.size);
        Buffer live(pin.size);
        return CheckSample(rec,early,block->code) &&
               (ReadLive(base+pin.rva,live.data(),live.size()) ? CheckSample(rec,live,block->code) : Refuse(pin,0));
    }
    // Same samples as Match and Guard, without a verdict on startup.
    bool Untouched(Pin pin) {
        const auto block = Find(pin.rva,pin.size);
        if (!block || !block->code || !pin.size) return false;
        if (Hash(Bytes(block->bytes).subspan(pin.rva-block->rva,pin.size)) != pin.expected) return false;
        Buffer live(pin.size);
        if (!ReadLive(base+pin.rva,live.data(),live.size()) || Hash(live) != pin.expected) return false;
        for (const auto& [at,size] : own) if (Overlap(at,size,pin.rva,pin.size)) return false;
        for (const auto& [key,rec] : pins)
            if (rec.foreign && Overlap(pin.rva,pin.size,rec.pin.rva,rec.pin.size)) return false;
        return true;
    }
    bool WriteFailure(std::uintptr_t rva, std::size_t size) {
        Pin pin{"hook write span", rva, size, 0};
        const auto disk = Disk(rva,size);
        if (!disk.empty()) pin.expected = Hash(disk);
        for (const auto& [key,rec] : pins) {
            if (!Overlap(rva,size,rec.pin.rva,rec.pin.size)) continue;
            pin = rec.pin;
            if (rec.foreign || rec.pin.rva == rva) break;
        }
        Buffer live(pin.size);
        const auto hash = ReadLive(base+pin.rva,live.data(),live.size()) ? Hash(live) : 0;
        return Refuse(pin,hash);
    }
    bool Guard(std::uintptr_t address, std::size_t size) {
        const auto rva = address-base;
        auto block = Find(rva,size);
        const auto disk = Disk(rva,size);
        std::array<std::uint8_t,8> live{};
        if (!block || !block->code || disk.size() != size || size > live.size() ||
            !ReadLive(address,live.data(),size) || std::memcmp(live.data(),disk.data(),size) ||
            std::memcmp(block->bytes.data()+(rva-block->rva),disk.data(),size)) return WriteFailure(rva,size);
        for (const auto& [key,rec] : pins)
            if (rec.foreign && Overlap(rva,size,rec.pin.rva,rec.pin.size)) return WriteFailure(rva,size);
        own.emplace_back(rva,size);
        return true;
    }
    // MinHook invokes this while enabling. No allocation, I/O or locks here.
    void Observe(std::uintptr_t at, const BYTE* installed, std::size_t size) {
        if (!installed) { racedAt = at; racedSize = size; return; }
        if (auto block = Find(at-base,size)) std::memcpy(block->bytes.data()+(at-base-block->rva),installed,size);
    }
    bool Ready() {
        if (failure.name) return false;
        for (auto& [key,rec] : pins) {
            Buffer live(rec.pin.size);
            auto block = Find(rec.pin.rva,rec.pin.size);
            if (!block || !ReadLive(base+rec.pin.rva,live.data(),live.size())) return Refuse(rec.pin,0);
            if (!CheckSample(rec,live,block->code)) return false;
        }
        return true;
    }
    static void Row(std::ostringstream& out, bool& first, const Record& rec, const std::string& owner) {
        if (!first) out << ',';
        first = false;
        out << "{\"name\":" << std::quoted(rec.pin.name) << ",\"rva\":" << rec.pin.rva
            << ",\"length\":" << rec.pin.size << ",\"module\":";
        if (owner.empty()) out << "null"; else out << std::quoted(owner);
    }
    std::string ForeignRows() const {
        std::ostringstream rows; rows << '[';
        bool first = true;
        for (const auto& [key,rec] : pins) {
            if (!rec.foreign || (failure.name && Overlap(failure.rva,failure.size,rec.pin.rva,rec.pin.size))) continue;
            Row(rows,first,rec,rec.module); rows << '}';
        }
        rows << ']'; return rows.str();
    }
    void Enabled(std::uint64_t now) {
        enabledAt = now;
        armed = true;
        for (auto& [key,rec] : pins) {
            auto& b = *Find(rec.pin.rva,rec.pin.size);
            const auto bytes = Bytes(b.bytes).subspan(rec.pin.rva-b.rva,rec.pin.size);
            rec.baseline.assign(bytes.begin(), bytes.end());
            rec.baselineHash = Hash(bytes);
            rec.code = b.code;
        }
        foreignJson = ForeignRows();
        blocks.clear(); own.clear(); CloseDisk();
    }
    bool AuditDue(std::uint64_t now) {
        if (!armed || audited || now < enabledAt || now-enabledAt < 15000) return false;
        bool first = true;
        std::ostringstream rows; rows << '[';
        for (const auto& [key,rec] : pins) {
            Buffer live(rec.pin.size);
            const bool ok = ReadLive(base+rec.pin.rva,live.data(),live.size());
            const auto hash = ok ? Hash(live) : 0;
            if (ok && hash == rec.baselineHash) continue;
            const auto diff = ok ? start_report::FirstDiff(live,rec.baseline) : -1;
            const auto entry = rec.code && diff >= 0 ? ChangedJump(live,base+rec.pin.rva,diff) : std::nullopt;
            Row(rows,first,rec,entry ? JumpOwner(Bytes(live).subspan(*entry),base+rec.pin.rva+*entry) : "");
            if (entry) rows << ",\"jumpRva\":" << rec.pin.rva+*entry;
            rows << ",\"firstDiff\":" << diff << ",\"startupHash\":" << rec.baselineHash << ",\"observedHash\":" << hash
                 << ",\"readable\":" << (ok ? "true" : "false") << '}';
        }
        rows << ']'; lateJson = rows.str(); audited = true;
        return true;
    }
    void Status(std::ostream& out, bool complete) const {
        out << ",\"foreignEntryHooks\":" << (armed ? foreignJson : ForeignRows()) << ",\"latePatches\":" << (complete ? lateJson : "[]")
            << ",\"latePatchAuditComplete\":" << (complete ? "true" : "false")
            << ",\"auditedPinCount\":" << (complete ? pins.size() : 0);
    }
    void Status(std::ostream& out) const { Status(out,audited); }
};

inline Audit worker;
inline void BeginChecks() {
    pin_match::startup = [](std::uintptr_t base, Pin pin) {
        return base == worker.base && worker.Match(pin);
    };
    pin_match::optional = [](std::uintptr_t base, Pin pin) {
        return base == worker.base && worker.Untouched(pin);
    };
    MH_SetPatchGuard([](LPVOID at,SIZE_T n)->BOOL {return worker.Guard(reinterpret_cast<std::uintptr_t>(at),n);},
        [](LPVOID at,const BYTE* bytes,SIZE_T n){worker.Observe(reinterpret_cast<std::uintptr_t>(at),bytes,n);});
}
inline void EndChecks() {
    if (pin_match::startup) MH_SetPatchGuard(nullptr,nullptr);
    pin_match::startup = nullptr;
    pin_match::optional = nullptr;
}
struct StartupResources {
    ~StartupResources() { EndChecks(); worker.CloseDisk(); worker.blocks.clear(); }
};
}
