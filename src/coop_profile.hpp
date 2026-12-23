#pragma once
#include <filesystem>
#include <string_view>
#include <winsock2.h>
#include <windows.h>

namespace coop_profile {
inline constexpr wchar_t Current[]=L"NoReturnCoop.ini";
inline constexpr wchar_t Previous[]=L"NoReturnStandalone.ini";

// Resolve the file as a unit. Missing keys and inaccessible current settings
// must never silently enable values (especially consent) from a backup.
inline std::filesystem::path ReadPath(const std::filesystem::path& folder){
    auto path=folder/Current;
    if(GetFileAttributesW(path.c_str())==INVALID_FILE_ATTRIBUTES&&GetLastError()==ERROR_FILE_NOT_FOUND){
        auto old=folder/Previous;
        const auto flags=GetFileAttributesW(old.c_str());
        if(flags!=INVALID_FILE_ATTRIBUTES&&!(flags&FILE_ATTRIBUTE_DIRECTORY))return old;
    }
    return path;
}
inline bool Legacy(const wchar_t* path){
    const std::wstring_view value(path?path:L"");
    return value.substr(value.find_last_of(L"\\/")+1)==Previous;
}
inline const wchar_t* Section(const wchar_t* path){
    return Legacy(path)?L"NoReturnStandalone":L"NoReturnCoop";
}
}
