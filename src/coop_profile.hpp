#pragma once
#include <filesystem>
#include <string_view>
#include <winsock2.h>
#include <windows.h>

namespace coop_profile {
inline constexpr wchar_t Current[]=L"NoReturnCoop.ini";

// Only this file is read. Settings left by the mod's old name must never turn
// recording or consent back on after a player deletes the current file.
inline std::filesystem::path ReadPath(const std::filesystem::path& folder){return folder/Current;}
inline const wchar_t* Section(const wchar_t*){return L"NoReturnCoop";}
}
