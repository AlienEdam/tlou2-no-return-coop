#pragma once
#include "shared.hpp"
#include "direct_service.hpp"

namespace native_join::ui {
struct PasteWindow {
    HWND game{},foreground{};
    bool minimized{};
    bool Ready() const {return game&&foreground==game&&!minimized;}
};

// Called on the rising Ctrl+V edge. The UI may lose focus or the host may
// pair while another application supplies its clipboard data.
template<class Window,class Clipboard>
bool HideoutPasteNeedsHint(Shared& session,direct::Service& service,Window window,Clipboard& clipboard,std::uint64_t now) {
    const auto available=[&]{return service.Hosting()&&!service.path.paired&&session.flow.CanHost();};
    if(!window().Ready())return false;
    {std::lock_guard guard(session.mutex);if(!available())return false;}

    std::wstring text;
    if(!clipboard.Read(text))return false;
    constexpr auto whitespace=L" \t\r\n\v\f";
    std::wstring_view code=text;
    const auto first=code.find_first_not_of(whitespace);
    if(first==code.npos)return false;
    code=code.substr(first,code.find_last_not_of(whitespace)-first+1);
    const bool prefix=code.size()>=4&&(code[0]==L'D'||code[0]==L'd')&&
        (code[1]==L'R'||code[1]==L'r'||code[1]==L'H'||code[1]==L'h')&&code.substr(2,2)==L"1-";
    if(!prefix&&code.size()!=51)return false;

    if(!window().Ready())return false;
    std::lock_guard guard(session.mutex);
    return available()&&!service.HideoutReply(true,true,code,now);
}
}
