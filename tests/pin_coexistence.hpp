#pragma once
#include "../src/pin_audit.hpp"

// Only the fixture's private copy-on-write mapping is edited. None of these
// byte sequences is called. Virtual time exercises the real one-shot deadline.
namespace pin_coexistence {
namespace audit = standalone::pin_audit;
using audit::Bytes;
using audit::Buffer;
using Prefix = std::array<std::uint8_t,14>;
inline constexpr auto stow = standalone::equipment::CarryCalls[4];
static_assert(std::string_view(stow.name) == "worn-BuildStow");
inline constexpr audit::Pin pin{stow.name,stow.rva,stow.length,stow.fingerprint};
inline Prefix original{}, relay{}, entry{};
inline const Prefix ownedByTestImage{};

inline Prefix Absolute(std::uintptr_t address) {
    Prefix bytes{0xff,0x25};
    std::memcpy(bytes.data()+6,&address,sizeof(address));
    return bytes;
}
inline bool Put(std::uintptr_t base, Bytes data, std::size_t offset=0) {
    auto* at = reinterpret_cast<void*>(base+pin.rva+offset);
    DWORD before{},unused{};
    if (!VirtualProtect(at,data.size(),PAGE_EXECUTE_WRITECOPY,&before)) return false;
    std::memcpy(at,data.data(),data.size());
    return VirtualProtect(at,data.size(),before,&unused) != 0;
}
inline bool Controls(std::uintptr_t base,const wchar_t* file) {
    audit::Audit check;
    if (!check.Snapshot(base) || !check.OpenDisk(file)) return false;
    const auto stock=check.Disk(pin.rva,pin.size);
    if (stock.size()!=pin.size || audit::Hash(stock)!=pin.expected) return false;
    std::copy_n(stock.begin(),original.size(),original.begin());
    auto changed=stock;
    const std::array<std::uint8_t,5> relative{0xe9,0,0,0,0};
    std::copy(relative.begin(),relative.end(),changed.begin());
    const auto at=base+pin.rva;
    if (!audit::ForeignEntry(changed,stock,pin,at)) return false;
    auto wrongDisk=stock; wrongDisk.back()^=1;
    if (audit::ForeignEntry(changed,wrongDisk,pin,at)) return false;
    changed[20]^=1;
    if (audit::ForeignEntry(changed,stock,pin,at)) return false;
    changed[20]^=1;
    changed[14]^=1;
    if (audit::ForeignEntry(changed,stock,pin,at)) return false;
    changed[14]^=1;
    changed[0]=0xcc;
    if (audit::ForeignEntry(changed,stock,pin,at)) return false;
    const auto target=reinterpret_cast<std::uintptr_t>(&ownedByTestImage);
    const Prefix absolute=Absolute(target);
    std::copy(absolute.begin(),absolute.end(),changed.begin());
    if (!audit::ForeignEntry(changed,stock,pin,at)) return false;
    changed[2]=1;
    if (audit::ForeignEntry(changed,stock,pin,at)) return false;
    Prefix mov{0x48,0xb8};
    std::memcpy(mov.data()+2,&target,sizeof(target)); mov[10]=0xff; mov[11]=0xe0;
    std::copy(mov.begin(),mov.end(),changed.begin());
    if (!audit::ForeignEntry(changed,stock,pin,at) || audit::Destination(Bytes(mov).first(11),at)) return false;
    // The promised write lies well beyond the changed entry, inside the same pin.
    if (!Put(base,relative) || !check.Match(pin) || check.Guard(at+30,5) ||
        check.failure.rva!=pin.rva || std::string_view(check.failure.name)!=pin.name || !Put(base,original)) return false;
    audit::Audit reverse;
    if (!reverse.Snapshot(base) || !reverse.OpenDisk(file) || !reverse.Guard(at+30,5) ||
        !Put(base,relative) || reverse.Match(pin) || !Put(base,original)) return false;
    // A byte altered between snapshot and staging must also veto the exact write.
    if (!Put(base,relative) || reverse.Guard(at,5) || !Put(base,original)) return false;
    std::puts("PASS r272 retail pin mismatches require stock disk bytes, a supported entry jump and an unowned range");
    return true;
}
inline bool Start(std::uintptr_t base,const wchar_t* file,bool early) {
    if (!Controls(base,file)) return false;
    const auto target=reinterpret_cast<std::uintptr_t>(&ownedByTestImage);
    relay=Absolute(target);
    entry=Absolute(reinterpret_cast<std::uintptr_t>(&relay));
    if (early && !Put(base,entry)) return false;
    if (!audit::worker.Snapshot(base) || !audit::worker.OpenDisk(file)) return false;
    audit::BeginChecks();
    return true;
}
inline bool BeforeEnable() {
    if (audit::worker.Ready()) return true;
    const auto& p=audit::worker.failure;
    std::cerr<<"pin audit refused "<<(p.name?p.name:"unknown")<<" at 0x"<<std::hex<<p.rva
             <<" expected "<<p.expected<<" observed "<<audit::worker.observed<<std::dec<<'\n';
    return false;
}
inline bool AfterEnable(std::uintptr_t base,bool early) {
    audit::EndChecks();
    auto& result=audit::worker;
    result.Enabled(1000);
    const auto expectedModule=audit::ModuleAt(reinterpret_cast<std::uintptr_t>(&ownedByTestImage));
    if (expectedModule.empty() || result.pins.size()<100 || result.AuditDue(15999)) return false;
    if (early) {
        if (result.foreignJson.find(pin.name)==std::string::npos || result.foreignJson.find(expectedModule)==std::string::npos) return false;
    } else if (result.foreignJson!="[]" || !Put(base,entry)) return false;
    if (!result.AuditDue(16000) || std::memcmp(reinterpret_cast<const void*>(base+pin.rva),entry.data(),entry.size())) return false;
    if (early ? result.lateJson!="[]" :
        (result.lateJson.find(pin.name)==std::string::npos || result.lateJson.find(expectedModule)==std::string::npos ||
         std::count(result.lateJson.begin(),result.lateJson.end(),'{')!=1)) return false;
    if (!Put(base,original) || result.AuditDue(32000)) return false;
    std::cout<<"Mapped pin audit "<<(early?"ordinary":"practice")<<" ";
    std::ostringstream data; result.Status(data);
    std::cout<<'{'<<data.str().substr(1)<<"}\n";
    std::puts(early ? "PASS r272 ordinary startup accepts the pre-existing stow hook and audits every registered pin once"
                    : "PASS r272 practice startup attributes the late stow hook and preserves all installed hooks");
    return true;
}
}
