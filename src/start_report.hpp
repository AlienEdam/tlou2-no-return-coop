#pragma once
#include <atomic>
#include <cstdint>
#include <cwchar>
#include <cwctype>
#include <span>
#include <string_view>

// Start-up evidence for a refused retail binding. The game's helper programs
// (crash handler, uploader, launcher) also load winmm.dll and therefore every
// ASI, so only the game process may run the plugin or write its files.
namespace standalone::start_report {
inline std::atomic<std::uintptr_t> pinRva{};
inline std::atomic<std::uint32_t> pinLength{};
inline std::atomic<unsigned> refusedLine{};
inline void Note(std::uintptr_t rva,std::size_t length){
    pinRva.store(rva,std::memory_order_relaxed);
    pinLength.store(static_cast<std::uint32_t>(length),std::memory_order_relaxed);
}
inline bool Refused(unsigned line){refusedLine.store(line,std::memory_order_relaxed);return false;}
inline bool HostIsGame(std::wstring_view path){
    const auto slash=path.find_last_of(L"\\/");
    const auto name=slash==std::wstring_view::npos?path:path.substr(slash+1);
    constexpr std::wstring_view game=L"tlou-ii.exe";
    if(name.size()!=game.size())return false;
    for(std::size_t i=0;i<name.size();++i)
        if(std::towlower(name[i])!=game[i])return false;
    return true;
}
// Index of the first differing byte, or -1 when the compared prefix is equal.
inline long FirstDiff(std::span<const std::uint8_t> live,std::span<const std::uint8_t> file){
    const auto n=live.size()<file.size()?live.size():file.size();
    for(std::size_t i=0;i<n;++i)if(live[i]!=file[i])return static_cast<long>(i);
    return live.size()==file.size()?-1:static_cast<long>(n);
}
}
