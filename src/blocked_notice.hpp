#pragma once
#include <algorithm>
#include <cwctype>
#include <memory>
#include <string>
#include <vector>
#include <Windows.h>

// Tell the player why the co-op buttons are missing. The mod stops before it
// changes the game in these cases, so the game's own screens are not available.
namespace standalone::blocked_notice {
enum class Why { Conflict, Changed, Unknown, OtherGame };
inline bool Ours(std::wstring name){
    std::transform(name.begin(),name.end(),name.begin(),[](wchar_t c){return static_cast<wchar_t>(std::towlower(c));});
    return name==L"noreturncoop.asi";
}
inline std::wstring Text(Why why,const std::vector<std::wstring>& mods){
    std::wstring list;
    for(const auto& mod:mods)if(!Ours(mod))list+=L"\n    "+mod;
    std::wstring text=L"No Return Co-op did not start, so HOST and JOIN will not appear.\n\n";
    if(why==Why::OtherGame)
        return text+L"This version of the game is not supported. Check the supported version in the README.";
    if(why==Why::Conflict)
        return text+L"Another co-op mod is in the game folder:\n"+list+L"\n\nRemove it and start the game again.";
    if(why==Why::Unknown){
        text+=L"Restart the game. If this stays, send us the newest NoReturnCoop.status file from the NoReturnCoop folder.";
        return list.empty()?text:text+L"\n\nOther mods that are loaded:\n"+list;
    }
    text+=L"The game's code is different from what the mod expects.";
    if(list.empty())return text+L" Remove other mods or tools that change the game, then start it again.";
    return text+L" One of these other mods may be the reason:\n"+list+L"\n\nTry starting the game without them.";
}
// A separate thread, so an unread message never holds the game or the mod.
inline void Show(Why why,const std::vector<std::wstring>& mods)noexcept{
    try{
        auto text=std::make_unique<std::wstring>(Text(why,mods));
        const auto thread=CreateThread(nullptr,0,[](void* raw)->DWORD{
            const std::unique_ptr<std::wstring> owned(static_cast<std::wstring*>(raw));
            MessageBoxW(nullptr,owned->c_str(),L"No Return Co-op",MB_OK|MB_ICONWARNING|MB_TOPMOST|MB_SETFOREGROUND);
            return 0;
        },text.get(),0,nullptr);
        if(thread){text.release();CloseHandle(thread);}
    }catch(...){}
}
}
