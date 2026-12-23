#pragma once
#include "tw_player_inputs.hpp"
#include "tw_player_locator.hpp"
#include <string_view>
namespace standalone::enemy_ping_stock {
constexpr std::uint64_t sid(std::string_view text){
    std::uint64_t value=14695981039346656037ULL;
    for(char c:text)value=(value^static_cast<unsigned char>(c))*1099511628211ULL;
    return value;
}
namespace retail {
inline constexpr unsigned Show=0x1e90dc0;
inline constexpr unsigned ShowRegistration=0x2435c0;
inline constexpr unsigned Hud=0x1f21500;
inline constexpr unsigned Service=0x1270a80;
inline constexpr unsigned Lookup=0x1e8f190;
inline constexpr unsigned AssetId=0x1e53260;
inline constexpr unsigned Attach=0x1f21b60;
inline constexpr unsigned Cache=0x1e54850;
inline constexpr unsigned AsAttachable=0x2054110;
inline constexpr unsigned AttachBody=0x2053e00;
inline constexpr unsigned CategoryRegistration=0x240c00;
inline constexpr unsigned CategoryNative=0x1e894d0;
inline constexpr unsigned AssignCategory=0x1e4d9d0;
inline constexpr unsigned DogRegistration=0xb8500;
inline constexpr unsigned DogNative=0x63ee90;
inline constexpr unsigned HasType=0x14ccb30;
inline constexpr unsigned ArrayResolve=0x1bca4a0;
inline constexpr unsigned ArrayCount=0x1bcc680;
inline constexpr unsigned ArrayAt=0x1bcbd80;
inline constexpr unsigned ArrayCountRegistration=0x224090;
inline constexpr unsigned ArrayAtRegistration=0x223f00;
inline constexpr unsigned EnemyMode=0x4127e0;
inline constexpr unsigned MarkerModeRegistration=0x828e0;
inline constexpr unsigned Definition=0x1357770;
inline constexpr unsigned KillRegistration=0x243140;
inline constexpr unsigned Kill=0x1e8ffb0;
inline constexpr unsigned Alpha=0x1e5b4d0;
inline constexpr unsigned KeepAlive=0x2059910;
inline constexpr unsigned Fade=0x2059a50;
inline constexpr unsigned ReadKey=0x20595e0;
inline constexpr std::array Pins{
    tw_player_inputs::detail::Pin{"Show",Show,0x17a,0x9183768e7615a914ULL},
    tw_player_inputs::detail::Pin{"ShowRegistration",ShowRegistration,0x30,0x28414b32de07dcc4ULL},
    tw_player_inputs::detail::Pin{"Hud",Hud,0x31,0x3599ecefc12230ffULL},
    tw_player_inputs::detail::Pin{"Service",Service,0x1f,0xc81ea5af8bb0d5e9ULL},
    tw_player_inputs::detail::Pin{"Lookup",Lookup,0x91,0x9414b4d7e8f941cbULL},
    tw_player_inputs::detail::Pin{"AssetId",AssetId,0x10b,0x9831ee50cb178750ULL},
    tw_player_inputs::detail::Pin{"Attach",Attach,0x1a8,0xa3eab42346afcdc1ULL},
    tw_player_inputs::detail::Pin{"Cache",Cache,0x17b,0xbd6af8f860b0c787ULL},
    tw_player_inputs::detail::Pin{"AsAttachable",AsAttachable,0x2d,0x45b60dc7cbe740e4ULL},
    tw_player_inputs::detail::Pin{"AttachBody",AttachBody,0x181,0xd385931c9c1424efULL},
    tw_player_inputs::detail::Pin{"CategoryRegistration",CategoryRegistration,0x50,0xb0c3060f8eb2ffc1ULL},
    tw_player_inputs::detail::Pin{"CategoryNative",CategoryNative,0xc3,0xe276560e57e031ecULL},
    tw_player_inputs::detail::Pin{"AssignCategory",AssignCategory,0x1f,0xedb5b3f215f1bb5dULL},
    tw_player_inputs::detail::Pin{"DogRegistration",DogRegistration,0x50,0x776a6cf8ca81f4a1ULL},
    tw_player_inputs::detail::Pin{"DogNative",DogNative,0x9b,0xe57385cc4a3f8a8bULL},
    tw_player_inputs::detail::Pin{"HasType",HasType,0x70,0xf2e214f9825d2d68ULL},
    tw_player_inputs::detail::Pin{"ArrayResolve",ArrayResolve,0xc9,0xc284b3dbd7ad39ffULL},
    tw_player_inputs::detail::Pin{"ArrayCount",ArrayCount,0xfa,0xc263f9b90367b9fdULL},
    tw_player_inputs::detail::Pin{"ArrayAt",ArrayAt,0x193,0x6c5c5679d130f6e2ULL},
    tw_player_inputs::detail::Pin{"ArrayCountRegistration",ArrayCountRegistration,0x50,0x57a2de86697dc9abULL},
    tw_player_inputs::detail::Pin{"ArrayAtRegistration",ArrayAtRegistration,0x50,0x0ff5d5fae17d231fULL},
    tw_player_inputs::detail::Pin{"EnemyMode",EnemyMode,0x25,0x64d398c60366f60cULL},
    tw_player_inputs::detail::Pin{"MarkerModeRegistration",MarkerModeRegistration,0x50,0xd3e5e7f7910fd385ULL},
    tw_player_inputs::detail::Pin{"Definition",Definition,0x25,0x6e3aba8bbf6c661bULL},
    tw_player_inputs::detail::Pin{"KillRegistration",KillRegistration,0x30,0x983c12a4cdb3f1b9ULL},
    tw_player_inputs::detail::Pin{"Kill",Kill,0x48,0x36503682f7f10bddULL},
    tw_player_inputs::detail::Pin{"Alpha",Alpha,0x63,0xdb55d3504b4bb5e7ULL},
    tw_player_inputs::detail::Pin{"KeepAlive",KeepAlive,0x42,0x651ab2dc2ded4a7fULL},
    tw_player_inputs::detail::Pin{"Fade",Fade,0x1d2,0x88e59a3edfe01c03ULL},
    tw_player_inputs::detail::Pin{"ReadKey",ReadKey,0x1d,0x13b0985b83a8abb5ULL},
};
inline bool VerifyDog(std::uintptr_t base){
    unsigned matched{};
    for(const auto& p:Pins)if(p.rva==DogRegistration||p.rva==DogNative||p.rva==HasType){
        if(!base||!tw_player_inputs::detail::Matches(base,p))return false;
        ++matched;
    }
    return matched==3;
}
inline bool IsDog(std::uintptr_t base,std::uintptr_t type){
    if(!base||!type)return false;
    __try{return reinterpret_cast<bool(__fastcall*)(std::uintptr_t,std::uint64_t)>(base+HasType)(type,sid("Dog"));}
    __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
inline bool Verify(std::uintptr_t base){
    if(!base||!std::all_of(Pins.begin(),Pins.end(),[&](const auto& p){return tw_player_inputs::detail::Matches(base,p);}))return false;
    return tw_player_locator::MatchImagePointers(base,[&](auto pointers){
        std::uintptr_t show{},kill{};
        return native_join::native::Read(base+0x380ba90,show)&&show==pointers+Show&&
               native_join::native::Read(base+0x380b0e0,kill)&&kill==pointers+Kill;
    });
}
}
}
