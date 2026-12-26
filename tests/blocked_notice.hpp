#pragma once
#include "../src/blocked_notice.hpp"
#include <cstdio>
#include <stdexcept>
namespace blocked_notice_tests {
inline void Run(){
    namespace bn=standalone::blocked_notice;
    const auto need=[](bool ok,const char* what){if(!ok)throw std::runtime_error(what);};
    const auto has=[](const std::wstring& text,const wchar_t* part){return text.find(part)!=std::wstring::npos;};
    const auto conflict=bn::Text(bn::Why::Conflict,{L"T2R.OnlineCoop.asi"});
    need(has(conflict,L"T2R.OnlineCoop.asi")&&has(conflict,L"Remove it"),"conflict names the file");
    const auto refused=bn::Text(bn::Why::Changed,{L"NoReturnCoop.asi",L"NORETURNCOOP.ASI",L"First Person.asi"});
    need(has(refused,L"First Person.asi")&&has(refused,L"may be the reason")&&!has(refused,L"NoReturnCoop.asi")&&!has(refused,L"NORETURNCOOP"),"never blames itself");
    need(!has(bn::Text(bn::Why::Changed,{L"NoReturnCoop.asi"}),L"One of these"),"no empty list");
    const auto unknown=bn::Text(bn::Why::Unknown,{L"First Person.asi"});
    need(has(unknown,L"First Person.asi")&&!has(unknown,L"reason")&&!has(unknown,L"without them"),"an unknown refusal blames nobody");
    need(has(bn::Text(bn::Why::OtherGame,{}),L"not supported"),"other game version");
    std::puts("PASS r823 blocked start names the other mod and never itself");
}
}
