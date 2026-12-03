#pragma once
// Pure gates of the generalized import runtime, separate from the hook so the
// fixtures can check them without a game: the callback context, its effective
// settings, eligibility, and loading the target against the offered digest.
// The trial hardcoded seed 783, Abby, one template and Very Light; here the
// settings come from the callback and must equal the target's, and the
// character and outfit are whatever this PC chose (client-owned).
#include "digest.hpp"
#include "import_plan.hpp"

namespace world_runtime {
using namespace world_import;
inline constexpr std::uint64_t CallerRva=0x105043a; // return into rogue-set-run-info
struct Context {
    std::uint64_t look{},installedTemplate{},installedStructure{};
    std::uint32_t seed{},mode{};
    std::int32_t character{},preset{};
    std::array<std::int32_t,5> axes{}; // raw custom axes: player, enemies, allies, resources, stealth
    std::uint8_t noReturn{},active{},difficultyOverride{};
    bool readable{};
    bool operator==(const Context&) const=default;
};
// read(address,value) copies sizeof(value) bytes; it never calls the game.
template<class Read> Context CaptureContext(Read& read,std::uint64_t game) {
    Context c;std::uint64_t manager{};
    c.readable=read(game+0x4169f98,c.noReturn) && read(game+0x4162d50,c.active) && read(game+0x4162d10,c.look)
        && read(game+0x4162d0c,c.character) && read(game+0x4169f9c,c.seed) && read(game+0x4162d70,c.mode)
        && read(game+0x4162d30,c.installedTemplate) && read(game+0x4162d38,c.installedStructure)
        && read(game+0x4082fbb,c.difficultyOverride) && read(game+0x4250bb0,manager) && Pointer(manager)
        && read(manager+0x40c4,c.preset) && read(manager+0x4810,c.axes[0]) && read(manager+0x4814,c.axes[1])
        && read(manager+0x4818,c.axes[2]) && read(manager+0x4820,c.axes[3]) && read(manager+0x481c,c.axes[4]);
    return c;
}
enum class Gate : unsigned {Eligible,Manager,Caller,Unreadable,NotNoReturn,Active,Override,Difficulty};
// Only the fresh-run installation callback (inactive No Return run, original
// caller and manager) is eligible. The template is the setter's argument: the
// installed global still names the previous run at this point.
inline Gate Eligibility(const Context& c,std::uint64_t manager,std::uint64_t expectedManager,std::uint64_t callerRva,
    std::uint64_t runTemplate,Settings& live) {
    if(manager!=expectedManager)return Gate::Manager;
    if(callerRva!=CallerRva)return Gate::Caller;
    if(!c.readable)return Gate::Unreadable;
    if(c.noReturn!=1)return Gate::NotNoReturn;
    if(c.active!=0)return Gate::Active;
    if(c.difficultyOverride)return Gate::Override; // unmapped native branch
    if(c.preset<0 || c.preset>6)return Gate::Difficulty;
    std::array<std::uint32_t,5> axes{};
    for(std::size_t i=0;i<axes.size();++i) {
        if(c.preset==6 && (c.axes[i]<0 || c.axes[i]>5))return Gate::Difficulty;
        axes[i]=static_cast<std::uint32_t>(c.axes[i]);
    }
    live=Effective(c.mode,c.seed,runTemplate,static_cast<std::uint32_t>(c.preset),axes);
    return Gate::Eligible;
}
enum class Load : unsigned {Loaded,Size,Offer,Digest,Parse};
// offer is the digest the host's offer named (here, the installed sidecar);
// the canonical text must hash to it before it is parsed at all.
inline Load LoadTarget(std::string_view text,std::string_view offer,Target& t,std::string& digest,TargetError& error) {
    t={};digest.clear();error=TargetError::None;
    if(text.empty() || text.size()>MaxCanonicalBytes)return Load::Size;
    while(!offer.empty() && (offer.back()=='\n' || offer.back()=='\r'))offer.remove_suffix(1);
    if(offer.size()!=64 || offer.find_first_not_of("0123456789abcdef")!=std::string_view::npos)return Load::Offer;
    digest=Sha256Hex(text);
    if(digest!=offer)return Load::Digest;
    error=Parse(text,t);
    return error==TargetError::None?Load::Loaded:Load::Parse;
}
}
