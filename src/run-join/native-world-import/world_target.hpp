#pragma once
// Portable host world for native import. Its text form is exactly the canonical
// JSON that run_snapshot.py hashes (sorted keys, ',' ':' separators, ASCII), so
// the client can check the host's sharedSha256 itself. It carries no local
// dictionary names, box metadata, process addresses or hero rewards.
#include <string>
#include <string_view>
#include "../start-boundary-probe/run_graph.hpp"

namespace world_import {
using namespace boundary_graph;
inline constexpr std::string_view GameSha256="5bab2dccf313b1b89f41957aab679a618be8a135e65cff9bfd40ce0069ec8d31";
inline constexpr std::string_view ModSha256="82c50843d47e74f42c77eeeb1ec603faa926c20dd3eb129a3fe02c70c200409b";
inline constexpr std::size_t MaxCanonicalBytes=65536;
// Indices into boundary_graph::Keys. skulls travels as the modifier list and
// upgrade-manual stays client-owned; neither is a shared scalar.
inline constexpr unsigned Skulls=9,Buddy=10,Manual=11;
inline constexpr std::uint16_t Required=0x1ff,Allowed=Required|(1U<<Buddy);
inline constexpr std::array<const char*,12> Names={"id","mode","faction-rng","encounter-master-seed","layout",
    "faction-enum","task","encounter-rng","subtask","skulls","buddy","upgrade-manual"};
// Member order of a canonical encounter (sorted names; Skulls marks "modifiers").
inline constexpr std::array<unsigned,11> JsonOrder={Buddy,3,7,5,2,0,4,1,Skulls,8,6};

// Native signed enums are stored sign-extended (the boss faction is -1 as
// 0xffffffffffffffff); zero-extended captures normalize to the same value.
constexpr std::uint64_t Canonical(unsigned tag,std::uint64_t payload) {
    return tag==2?static_cast<std::uint64_t>(static_cast<std::int64_t>(static_cast<std::int32_t>(payload))):payload;
}
struct Settings {
    std::uint32_t mode{},seed{},difficulty{};
    std::uint64_t runTemplate{};
    std::array<std::uint32_t,5> axes{}; // player, enemies, allies, resources, stealth
    bool operator==(const Settings&) const=default;
};
// Presets other than custom (6) apply the preset to every axis and ignore the
// dormant custom values, as read_difficulty.py does.
inline Settings Effective(std::uint32_t mode,std::uint32_t seed,std::uint64_t runTemplate,std::uint32_t preset,
    const std::array<std::uint32_t,5>& custom) {
    Settings s{mode,seed,preset,runTemplate,custom};
    if(preset!=6)s.axes.fill(preset);
    return s;
}
struct Node {
    std::uint16_t present{};                 // bit k: Keys[k] is in the dictionary
    std::array<std::uint64_t,12> values{};   // Canonical payloads; zero when absent
    std::uint32_t modifierCount{};
    std::array<std::uint64_t,MaxModifiers> modifiers{};
    bool operator==(const Node&) const=default;
};
struct Target {
    Settings settings{};
    std::uint32_t count{};
    std::array<Node,MaxRoute> encounters{};
    bool operator==(const Target&) const=default;
};
enum class TargetError : unsigned {None,Size,Syntax,Identity,RouteBound,ModifierBound,Value,Canonical};

inline bool NodeFrom(const Encounter& e,Node& n) {
    n={};
    if(e.fields>MaxFields || e.modifierCount>MaxModifiers)return false;
    for(std::size_t f=0;f<e.fields;++f) {
        const auto& p=e.values[f];std::size_t k=0;
        for(;k<Keys.size() && Keys[k]!=p.key;++k){}
        if(k==Keys.size() || p.box.tag!=Tags[k])return false;
        if(k==Skulls || k==Manual)continue;
        if(n.present&(1U<<k))return false;
        n.present|=static_cast<std::uint16_t>(1U<<k);n.values[k]=Canonical(Tags[k],p.box.payload);
    }
    if((n.present&Required)!=Required)return false;
    n.modifierCount=e.modifierCount;
    for(std::size_t m=0;m<e.modifierCount;++m)n.modifiers[m]=e.modifiers[m];
    return true;
}
inline bool ValidSettings(const Settings& s) {
    if(s.mode>1 || s.seed>999999999 || !s.runTemplate || s.difficulty>6)return false;
    for(auto axis:s.axes)if(axis>5 || (s.difficulty!=6 && axis!=s.difficulty))return false;
    return true;
}
inline bool ValidNode(const Node& n) {
    if((n.present&Required)!=Required || (n.present&~Allowed) || n.modifierCount>MaxModifiers)return false;
    for(std::size_t k=0;k<Keys.size();++k) {
        const auto v=n.values[k];
        if(!(n.present&(1U<<k))){if(v)return false;continue;}
        if((Tags[k]==7 && !v) || (Tags[k]==3 && v>0xffffffffULL) || (Tags[k]==2 && v!=Canonical(2,v)))return false;
    }
    for(std::size_t m=0;m<MaxModifiers;++m)if((m<n.modifierCount)!=(n.modifiers[m]!=0))return false;
    return true;
}
inline bool Valid(const Target& t) {
    if(!t.count || t.count>MaxRoute || !ValidSettings(t.settings))return false;
    for(std::size_t i=0;i<MaxRoute;++i)if(i<t.count?!ValidNode(t.encounters[i]):t.encounters[i]!=Node{})return false;
    return true;
}
// Caller owns the (large) Target; nothing here builds one on the stack.
inline bool FromGraph(const Graph& g,const Settings& s,Target& t) {
    t={};
    if(!g.count || g.count>MaxRoute)return false;
    t.settings=s;t.count=g.count;
    for(std::size_t i=0;i<g.count;++i)if(!NodeFrom(g.encounters[i],t.encounters[i]))return false;
    return Valid(t);
}
inline bool Matches(const Graph& g,const Target& t) {
    if(!g.count || g.count!=t.count)return false;
    for(std::size_t i=0;i<g.count;++i){Node n;if(!NodeFrom(g.encounters[i],n) || n!=t.encounters[i])return false;}
    return true;
}

inline void AppendId(std::string& out,std::uint64_t v) {
    static constexpr char digits[]="0123456789abcdef";
    out+="\"0x";for(int shift=60;shift>=0;shift-=4)out+=digits[(v>>shift)&15];out+='"';
}
inline void AppendValue(std::string& out,unsigned tag,std::uint64_t v) {
    if(tag==7)AppendId(out,v);
    else if(tag==2)out+=std::to_string(static_cast<std::int32_t>(v));
    else out+=std::to_string(v);
}
inline std::string Serialize(const Target& t) {
    std::string out;out.reserve(2048+t.count*512ULL);
    const auto& s=t.settings;
    out+="{\"customDifficultyAxes\":{\"allies\":"+std::to_string(s.axes[2])+",\"enemies\":"+std::to_string(s.axes[1])
        +",\"player\":"+std::to_string(s.axes[0])+",\"resources\":"+std::to_string(s.axes[3])
        +",\"stealth\":"+std::to_string(s.axes[4])+"},\"customRunRules\":null,\"encounters\":[";
    for(std::size_t i=0;i<t.count;++i) {
        const auto& n=t.encounters[i];
        out+=i?",{":"{";bool first=true;
        for(auto k:JsonOrder) {
            if(k!=Skulls && !(n.present&(1U<<k)))continue;
            out+=first?"\"":",\"";first=false;
            out+=k==Skulls?"modifiers":Names[k];out+="\":";
            if(k!=Skulls){AppendValue(out,Tags[k],n.values[k]);continue;}
            out+='[';
            for(std::size_t m=0;m<n.modifierCount;++m){if(m)out+=',';AppendId(out,n.modifiers[m]);}
            out+=']';
        }
        out+='}';
    }
    out+="],\"gameSha256\":\"";out+=GameSha256;out+="\",\"modSha256\":\"";out+=ModSha256;
    out+="\",\"mode\":"+std::to_string(s.mode)+",\"overallDifficulty\":"+std::to_string(s.difficulty)
        +",\"seed\":"+std::to_string(s.seed)+",\"template\":";
    AppendId(out,s.runTemplate);out+='}';
    return out;
}

// Accepts only the canonical form. Anything else (whitespace, reordering,
// unknown or missing members, non-canonical numbers, uppercase or short IDs) is
// refused, and the result must re-serialize to the identical bytes.
struct Cursor {
    std::string_view text;std::size_t at{};
    bool Literal(std::string_view s) {
        if(text.substr(at,s.size())!=s)return false;
        at+=s.size();return true;
    }
    bool Digits(std::uint64_t limit,std::uint64_t& v) {
        v=0;std::size_t n=0;
        while(at+n<text.size() && text[at+n]>='0' && text[at+n]<='9' && n<11)v=v*10+static_cast<std::uint64_t>(text[at+n++]-'0');
        if(!n || n>10 || (n>1 && text[at]=='0') || v>limit)return false;
        at+=n;return at<text.size() && (text[at]<'0' || text[at]>'9');
    }
    bool Number(unsigned tag,std::uint64_t& v) {
        if(tag==3)return Digits(0xffffffffULL,v);
        const bool negative=Literal("-");std::uint64_t magnitude{};
        if(!Digits(negative?0x80000000ULL:0x7fffffffULL,magnitude) || (negative && !magnitude))return false;
        v=negative?0-magnitude:magnitude;return true;
    }
    bool Id(std::uint64_t& v) {
        if(!Literal("\"0x") || at+17>text.size() || text[at+16]!='"')return false;
        v=0;
        for(std::size_t i=0;i<16;++i) {
            const char c=text[at+i];
            if(c>='0' && c<='9')v=v<<4|static_cast<unsigned>(c-'0');
            else if(c>='a' && c<='f')v=v<<4|static_cast<unsigned>(c-'a'+10);
            else return false;
        }
        at+=17;return v!=0;
    }
};
inline TargetError Parse(std::string_view text,Target& t) {
    t={};
    if(text.empty() || text.size()>MaxCanonicalBytes)return TargetError::Size;
    Cursor c{text};std::uint64_t v{};
    auto& s=t.settings;
    constexpr std::array<std::pair<const char*,unsigned>,5> axes={{{"{\"customDifficultyAxes\":{\"allies\":",2},
        {",\"enemies\":",1},{",\"player\":",0},{",\"resources\":",3},{",\"stealth\":",4}}};
    for(const auto& [prefix,axis]:axes) {
        if(!c.Literal(prefix) || !c.Digits(5,v))return TargetError::Syntax;
        s.axes[axis]=static_cast<std::uint32_t>(v);
    }
    if(!c.Literal("},\"customRunRules\":null,\"encounters\":["))return TargetError::Syntax;
    for(;;) {
        if(t.count==MaxRoute)return TargetError::RouteBound;
        auto& n=t.encounters[t.count];
        if(!c.Literal("{"))return TargetError::Syntax;
        bool first=true;
        for(auto k:JsonOrder) {
            std::string prefix=first?"\"":",\"";
            prefix+=k==Skulls?"modifiers":Names[k];prefix+="\":";
            if(!c.Literal(prefix)) {
                if(k==Buddy)continue;
                return TargetError::Syntax;
            }
            first=false;
            if(k!=Skulls) {
                if(!(Tags[k]==7?c.Id(v):c.Number(Tags[k],v)))return TargetError::Syntax;
                n.present|=static_cast<std::uint16_t>(1U<<k);n.values[k]=v;continue;
            }
            if(!c.Literal("["))return TargetError::Syntax;
            if(c.Literal("]"))continue;
            for(;;) {
                // Python bounds allow 160 modifiers; the native reader holds 16.
                // Refuse instead of truncating until the schema is negotiated.
                if(n.modifierCount==MaxModifiers)return TargetError::ModifierBound;
                if(!c.Id(n.modifiers[n.modifierCount++]))return TargetError::Syntax;
                if(c.Literal("]"))break;
                if(!c.Literal(","))return TargetError::Syntax;
            }
        }
        if(!c.Literal("}"))return TargetError::Syntax;
        ++t.count;
        if(c.Literal("]"))break;
        if(!c.Literal(","))return TargetError::Syntax;
    }
    if(!c.Literal(",\"gameSha256\":\"") || !c.Literal(GameSha256) || !c.Literal("\",\"modSha256\":\"")
        || !c.Literal(ModSha256))return TargetError::Identity;
    if(!c.Literal("\",\"mode\":") || !c.Digits(1,v))return TargetError::Syntax;
    s.mode=static_cast<std::uint32_t>(v);
    if(!c.Literal(",\"overallDifficulty\":") || !c.Digits(6,v))return TargetError::Syntax;
    s.difficulty=static_cast<std::uint32_t>(v);
    if(!c.Literal(",\"seed\":") || !c.Digits(999999999,v))return TargetError::Syntax;
    s.seed=static_cast<std::uint32_t>(v);
    if(!c.Literal(",\"template\":") || !c.Id(s.runTemplate) || !c.Literal("}") || c.at!=text.size())return TargetError::Syntax;
    if(!Valid(t))return TargetError::Value;
    return Serialize(t)==text?TargetError::None:TargetError::Canonical;
}
}
