#pragma once
#include "../world-sync/native-combined-candidate-v16/join_window.hpp"

namespace native_join::address_entry {
inline bool Parse(std::wstring text,std::uint16_t defaultPort,join_flow::Endpoint& target) {
    if(text.empty()||text.size()>64||!defaultPort||defaultPort>65533)return false;
    const auto colon=text.find(L':');
    if(text.find(L'\0')!=std::wstring::npos||(colon!=std::wstring::npos&&text.find_first_not_of(L" \t",colon+1)==std::wstring::npos))return false;
    join_flow::Endpoint candidate{};
    if(!join_flow::ParseHost(std::move(text),defaultPort,candidate)||!candidate.Private()||!candidate.port||candidate.port>65533)return false;
    target=candidate;return true;
}
enum class Outcome {Editing,Accepted,Cancelled,Failed};
struct Attempt {
    std::uint64_t ticket{};std::uint16_t port{};Outcome outcome=Outcome::Editing;
    join_flow::Endpoint destination{};std::wstring text;
    bool Accept(std::uint64_t current,const std::wstring& value) {
        if(current!=ticket||outcome!=Outcome::Editing)return false;
        join_flow::Endpoint parsed{};if(!Parse(value,port,parsed))return false;
        text=value;destination=parsed;outcome=Outcome::Accepted;return true;
    }
    void Cancel(){if(outcome==Outcome::Editing)outcome=Outcome::Cancelled;}
};
}
