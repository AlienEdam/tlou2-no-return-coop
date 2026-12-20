#pragma once
#include "../combined/join_window.hpp"
#include "address_editor.hpp"
#include "join_code.hpp"
#include "direct_path.hpp"

namespace native_join::address_entry {
inline bool Parse(const std::wstring& text,std::uint16_t defaultPort,join_flow::Endpoint& target) {
    if(text.empty()||text.size()>address_editor::MaxLength||!defaultPort||defaultPort>65533)return false;
    const auto colon=text.find(L':');
    if(text.find(L'\0')!=std::wstring::npos||(colon!=std::wstring::npos&&text.find_first_not_of(L" \t",colon+1)==std::wstring::npos))return false;
    join_flow::Endpoint candidate{};
    if(!join_flow::ParseHost(text,defaultPort,candidate,join_flow::PeerScope::DirectUnicast) &&
       (!join_code::Decode(text,candidate.ip,candidate.port)||!candidate.JoinTarget()))return false;
    target=candidate;return true;
}
enum class Outcome {Editing,Accepted,Cancelled,Failed};
struct Attempt {
    std::uint64_t ticket{};std::uint16_t port{};Outcome outcome=Outcome::Editing;
    join_flow::Endpoint destination{};std::wstring text;
    std::optional<setup::Invite> invite;
    bool otherMode{};
    std::optional<direct::Code> directCode;
    std::optional<join_flow::Code> lobbyCode;
    bool Accept(std::uint64_t current,const std::wstring& value) {
        if(current!=ticket||outcome!=Outcome::Editing)return false;
        if(setup::enabled){
            invite=setup::Invite::Read(value);
            if(!invite){
                std::uint32_t ip{};std::uint16_t base{};
                const auto input=address_editor::ClipboardText(value);
                otherMode=direct::Code::Read(value).has_value()||join_code::Decode(value,ip,base)||
                    (input&&lobby::Parse(*input).has_value());
                return false;
            }
            destination=invite->First();outcome=Outcome::Accepted;return true;
        }
        const auto code=setup::Invite::Read(value);
        otherMode=code&&!code->typed;if(otherMode)return false;
        directCode=direct::Code::Read(value);
        join_flow::Endpoint parsed{};
        if(directCode)parsed=directCode->endpoint;
        else if(!Parse(value,port,parsed)){
            const auto input=address_editor::ClipboardText(value);
            if(!input||!(lobbyCode=lobby::Parse(*input)))return false;
        }
        text=value;destination=parsed;outcome=Outcome::Accepted;return true;
    }
    // A button callback may still be unwinding stock navigation. Re-resolve its
    // page and field on the next UI frame before changing either widget.
    std::optional<std::uint64_t> invalidAt;
    bool Submit(std::uint64_t current,const std::wstring& value,std::uint64_t frame){
        if(current!=ticket||outcome!=Outcome::Editing)return false;
        if(Accept(current,value)){invalidAt.reset();return true;}
        if(!invalidAt)invalidAt=frame;
        return false;
    }
    bool TakeInvalid(std::uint64_t current,std::uint64_t frame){
        if(!invalidAt||frame<=*invalidAt)return false;
        invalidAt.reset();return outcome==Outcome::Editing&&current==ticket;
    }
    void Cancel(){invalidAt.reset();if(outcome==Outcome::Editing)outcome=Outcome::Cancelled;}
};
}
