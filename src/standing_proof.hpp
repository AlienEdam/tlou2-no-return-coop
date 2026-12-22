// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "grab_replay.hpp"
#include "paired_cursor.hpp"
#include "resident_clip.hpp"
#include "standing_draw.hpp"

namespace standalone::grab_replay::standing {
using Asset=paired_down::RoleAsset;
using Clip=coop_revive_play::performers::ClipCheck;
namespace hc=human_clip;

struct Resolution {
    Clip first{};
    Id requested{};
    unsigned source{},target{};
    hc::Decision map{hc::Decision::Unproven};
    bool self{},repeated{};
    float seconds{};
    const char* why{""};
    Asset Bound()const{
        if(!(seconds>0.f)||(map!=hc::Decision::Same&&map!=hc::Decision::Mapped))return {};
        return {first.found,first.art,first.data,requested,first.controller,first.skeleton,
                first.clipHierarchy,first.bodyHierarchy,source,target,
                map==hc::Decision::Same?Asset::Mapping::Same:Asset::Mapping::Ordered};
    }
};

inline bool SameAsset(const Clip& a,const Clip& b){
    return a.complete&&b.complete&&a.controller==b.controller&&a.skeleton==b.skeleton&&
        a.art==b.art&&a.data==b.data&&a.found==b.found&&a.frames==b.frames&&a.fps==b.fps&&
        a.bodyHierarchy==b.bodyHierarchy&&a.clipHierarchy==b.clipHierarchy;
}

// A definition names a role. The actor's table can return a different resident
// name. Only that table may establish the association. Prove its result by
// looking up the returned name itself, then the original role again.
template<class Lookup,class CheckMap>
Resolution Resolve(Id requested,Lookup lookup,CheckMap check){
    Resolution out{};
    out.requested=requested;
    auto& c=out.first;
    c=lookup(requested);
    const auto fail=[&](const char* why){out.why=why;return out;};
    if(!requested||!c.complete||!c.art||!c.data||!c.found||!c.bodyHierarchy||!c.clipHierarchy)
        return fail(*c.why?c.why:"incomplete resident asset");
    if(c.frames<2||!std::isfinite(c.fps)||c.fps<12.f||c.fps>120.f)return fail("invalid resident clock");
    const bool mapped=c.found!=requested||c.clipHierarchy!=c.bodyHierarchy;
    if(mapped){
        out.self=SameAsset(c,lookup(c.found));
        if(!out.self)return fail("resident name does not resolve back");
        out.map=check(c,out.source,out.target);
        if(out.map!=(c.bodyHierarchy==c.clipHierarchy?hc::Decision::Same:hc::Decision::Mapped))
            return fail(hc::decisionNames[static_cast<unsigned>(out.map)]);
        out.repeated=SameAsset(c,lookup(requested));
        if(!out.repeated)return fail("role resolution changed");
    }else out.map=hc::Decision::Same;
    out.seconds=float(c.frames-1)/c.fps;
    return out;
}

using standing_draw::Map;

struct Grip {
    std::array<victim_roots::Action,2> actions{};
    std::array<Id,2> clips{};
    bool Matches(const Cast& c)const{
        const auto& v=actions[0];const auto& a=actions[1];
        return c.struggle&&c.lineage.Valid()&&c.move.action&&v.instance&&a.instance&&v.generation&&a.generation&&
            v.instance==c.patientAction&&a.instance==c.holderAction&&v.generation==c.patientGeneration&&
            a.generation==c.holderGeneration&&v.name==c.move.action&&a.name==c.move.action&&
            v.lineage==c.lineage&&a.lineage==c.lineage&&clips[0]&&clips[1]&&clips[0]!=clips[1];
    }
    bool operator==(const Grip&)const=default;
};

// Run on the idle VM, outside the health decision. Re-sample both controllers
// after the layer and placement work. An intervening rebuild invalidates it.
template<class ReadGrip,class Layer,class Fit,class Current>
const char* Prepare(const Cast& cast,ReadGrip read,Layer layer,Fit fit,Current current){
    const Grip before=read();
    if(!before.Matches(cast))return "struggle actions changed";
    const bool patient=layer(0,before.clips[0]);
    const bool holder=layer(1,before.clips[1]);
    if(!patient||!holder)return !patient?"patient struggle cursor":"holder struggle cursor";
    if(!fit())return "bite placement or asset";
    if(!layer(0,before.clips[0])||!layer(1,before.clips[1]))return "struggle layer changed during preparation";
    if(read()!=before||!current())return "struggle changed during preparation";
    return nullptr;
}
}
