#pragma once
// Run-settings step of the encounter join (user decisions 2026-11-04: P2 never
// uses the board; no AI buddy in co-op encounters).
// - Seed (joining PC only): run-gen--generate-run sets every seed through the
//   rogue-set-prng-seed native (104ddc0), whichever source it picks. While a fresh
//   No Return run is being created that call gets the host's seed. ss-rogue-run also
//   calls it for a resumed run, so the resumed flag excludes those. The save-restore
//   path (121dbff) reaches the setter 104bf60 directly and never passes through here.
//   104bf60 itself is left alone: the bridge pins it and can hook it.
// - No buddy (both PCs): buddy_removal.hpp, at the run-info callback.
// Difficulty, mode and template are compared, not written: the native
// set-difficulty also sends a notification (1a4d8c0) that is not mapped.
#include "../native-world-import/runtime_core.hpp"
#include "buddy_removal.hpp"

namespace run_settings {
using namespace world_runtime;
inline constexpr std::uint64_t ResumedRva=0x4162d51; // manager+0x81, rogue-get-is-resumed-run
enum class Role : unsigned {Host,Join};

// A fresh No Return run is being created: flag set, not yet active, no unmapped
// difficulty override.
inline bool Creating(const Context& c) {return c.readable && c.noReturn==1 && c.active==0 && !c.difficultyOverride;}

// Seed to hand to the native. Only the joining PC, never a resumed run, only during
// creation, and only a seed the setter keeps unchanged (it reduces the argument
// modulo its range; run seeds are below 10^9).
inline std::uint32_t Seed(Role role,const Context& c,bool resumed,const Settings& host,std::uint32_t requested,bool& applied) {
    applied=role==Role::Join && !resumed && Creating(c) && host.seed<1000000000;
    return applied?host.seed:requested;
}

// Canonical settings text: the settings members of the shared-world JSON
// (same names, same order rules), so Python's json.dumps(sort_keys) matches.
inline std::string SerializeSettings(const Settings& s) {
    std::string out="{\"customDifficultyAxes\":{\"allies\":"+std::to_string(s.axes[2])+",\"enemies\":"+std::to_string(s.axes[1])
        +",\"player\":"+std::to_string(s.axes[0])+",\"resources\":"+std::to_string(s.axes[3])
        +",\"stealth\":"+std::to_string(s.axes[4])+"},\"mode\":"+std::to_string(s.mode)
        +",\"overallDifficulty\":"+std::to_string(s.difficulty)+",\"seed\":"+std::to_string(s.seed)+",\"template\":";
    AppendId(out,s.runTemplate);out+='}';
    return out;
}
inline TargetError ParseSettings(std::string_view text,Settings& s) {
    s={};
    if(text.empty() || text.size()>1024)return TargetError::Size;
    Cursor c{text};std::uint64_t v{};
    constexpr std::array<std::pair<const char*,unsigned>,5> axes={{{"{\"customDifficultyAxes\":{\"allies\":",2},
        {",\"enemies\":",1},{",\"player\":",0},{",\"resources\":",3},{",\"stealth\":",4}}};
    for(const auto& [prefix,axis]:axes) {
        if(!c.Literal(prefix) || !c.Digits(5,v))return TargetError::Syntax;
        s.axes[axis]=static_cast<std::uint32_t>(v);
    }
    if(!c.Literal("},\"mode\":") || !c.Digits(1,v))return TargetError::Syntax;
    s.mode=static_cast<std::uint32_t>(v);
    if(!c.Literal(",\"overallDifficulty\":") || !c.Digits(6,v))return TargetError::Syntax;
    s.difficulty=static_cast<std::uint32_t>(v);
    if(!c.Literal(",\"seed\":") || !c.Digits(999999999,v))return TargetError::Syntax;
    s.seed=static_cast<std::uint32_t>(v);
    if(!c.Literal(",\"template\":") || !c.Id(s.runTemplate) || !c.Literal("}") || c.at!=text.size())return TargetError::Syntax;
    if(!ValidSettings(s))return TargetError::Value;
    return SerializeSettings(s)==text?TargetError::None:TargetError::Canonical;
}
inline Load LoadSettings(std::string_view text,std::string_view offer,Settings& s,std::string& digest,TargetError& error) {
    s={};digest.clear();error=TargetError::None;
    if(text.empty() || text.size()>1024)return Load::Size;
    while(!offer.empty() && (offer.back()=='\n' || offer.back()=='\r'))offer.remove_suffix(1);
    if(offer.size()!=64 || offer.find_first_not_of("0123456789abcdef")!=std::string_view::npos)return Load::Offer;
    digest=Sha256Hex(text);
    if(digest!=offer)return Load::Digest;
    error=ParseSettings(text,s);
    return error==TargetError::None?Load::Loaded:Load::Parse;
}

// What a fresh run turned out to be, read at the run-info callback.
struct Board {
    Error capture{Error::Bounds};
    bool portable{};
    std::uint32_t encounters{},buddies{};
    std::string text;   // canonical portable world, so two PCs' boards can be compared
    std::string sha256; // of text, as run_snapshot.py would hash it
};
template<class Reader>
void Inspect(Reader& read,std::uint64_t game,std::uint64_t structure,const Settings& live,Graph& graph,Target& world,Board& b) {
    b={};
    b.capture=Capture(read,game,structure,graph);
    if(b.capture!=Error::None)return;
    b.encounters=graph.count;
    for(std::size_t i=0;i<graph.count;++i)
        for(std::size_t f=0;f<graph.encounters[i].fields;++f)if(graph.encounters[i].values[f].key==Keys[Buddy])++b.buddies;
    b.portable=FromGraph(graph,live,world);
    if(b.portable){b.text=Serialize(world);b.sha256=Sha256Hex(b.text);}
}
// Custom-run settings as generation left them, for finding why two boards differ:
// the fixed region custom_rules.py decodes, and the modifier choice list header.
inline constexpr std::uint64_t CustomRegionRva=0x416e490,ModifierChoicesRva=0x416e4c0;
inline constexpr std::size_t CustomRegionBytes=0x570,ChoiceBytes=24,MaxChoices=160;
struct CustomReport {
    bool region{};
    std::uint32_t choiceCount{};
    std::array<std::uint8_t,CustomRegionBytes> regionBytes{};
    std::array<std::uint8_t,MaxChoices*ChoiceBytes> choiceBytes{};
};
template<class Reader> void ReadCustom(Reader& read,std::uint64_t game,CustomReport& r) {
    r={};
    r.region=read(game+CustomRegionRva,r.regionBytes.data(),r.regionBytes.size());
    std::array<std::uint64_t,3> header{}; // data, capacity, count
    if(!read(game+ModifierChoicesRva,header.data(),sizeof(header)) || header[2]>MaxChoices || header[2]>header[1] || !header[2] || !Pointer(header[0]))return;
    if(read(header[0],r.choiceBytes.data(),static_cast<std::size_t>(header[2])*ChoiceBytes))r.choiceCount=static_cast<std::uint32_t>(header[2]);
}
inline void AppendBytesHex(std::string& out,const std::uint8_t* bytes,std::size_t size) {
    static constexpr char digits[]="0123456789abcdef";
    for(std::size_t i=0;i<size;++i){out+=digits[bytes[i]>>4];out+=digits[bytes[i]&15];}
}
struct Comparison {bool mode{},seed{},runTemplate{},difficulty{},axes{};bool All() const {return mode && seed && runTemplate && difficulty && axes;}};
inline Comparison Compare(const Settings& live,const Settings& host) {
    return {live.mode==host.mode,live.seed==host.seed,live.runTemplate==host.runTemplate,
        live.difficulty==host.difficulty,live.axes==host.axes};
}
}
