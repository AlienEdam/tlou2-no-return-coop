// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "paired_down.hpp"
#include "role_asset.hpp"
#include "infected_matcher_program.hpp"

namespace standalone::paired_down::native {
struct Cursor {
    U instance{},sampler{},art{},data{};
    float phase{},seconds{};
    U state{};
    bool operator==(const Cursor&)const=default;
};
// TW layer registry and Method6 state tracks. Only the already selected sampler
// can establish which resident clip actually supplies the clock.
struct Walk {
    const char* failure{};
    Cursor candidate{};
    U resolved{};
    unsigned layer{},track{},entry{},frames{},budget{};
    float rate{};
    std::array<U,6> names{};
    unsigned visited{};
    U matched{};
    unsigned matchedLayer{},matchedTrack{},matchedEntry{};
};
template<class Read,class Bound>
std::optional<Cursor> CursorAt(U body,U clip,Read read,Bound bound,bool* scanned=nullptr,bool identityOnly=false,Walk* walk=nullptr,const RoleAsset& asset={}){
    if(scanned)*scanned=false;
    U ac{},registry{};unsigned count{},budget=128;
    const auto fail=[&](const char* why)->std::optional<Cursor>{
        if(walk){if(!walk->failure)walk->failure=why;walk->budget=budget;}
        return {};
    };
    if(!body)return fail("missing body");
    if(!clip)return fail("missing clip");
    if(!read(body+0x1b8,ac))return fail("controller read");
    if(!ac)return fail("missing controller");
    if(!read(ac+0x20,count))return fail("layer count read");
    if(count>64)return fail("layer budget");
    if(!read(ac+0x28,registry))return fail("registry read");
    if(!registry)return fail("missing registry");
    std::optional<Cursor> found;
    for(unsigned i=0;i<count;++i){
        if(walk){walk->layer=i;walk->track=walk->entry=0;}
        U row=registry+i*0x20,layer{},tracks{};unsigned kind{},n{};std::uint8_t layerEnabled{};
        if(!read(row+0x14,layerEnabled))return fail("enabled flag read");
        if(!layerEnabled)continue;
        if(!read(row+8,layer))return fail("layer read");
        if(!layer)return fail("missing layer");
        if(!read(layer+8,kind))return fail("layer type read");
        if(kind!=2)continue;
        if(!read(layer+0x640,n))return fail("track count read");
        if(n>32)return fail("track count limit");
        if(!read(layer+0x638,tracks))return fail("tracks read");
        if(n&&!tracks)return fail("missing tracks");
        for(unsigned j=0;j<n;++j){
            if(walk){walk->track=j;walk->entry=0;}
            U track{},list{};std::uint16_t size{};
            if(!budget)return fail("walk budget");
            --budget;
            if(!read(tracks+j*8,track))return fail("track read");
            if(!track)return fail("missing track");
            if(!read(track+0x12,size))return fail("list size read");
            if(size>budget)return fail("list budget");
            if(!read(track,list))return fail("list read");
            if(size&&!list)return fail("missing list");
            budget-=size;
            for(unsigned k=0;k<size;++k){
                if(walk)walk->entry=k;
                Cursor c{};U sid{},resolved{};std::uint16_t frames{};float fps{};bool absolute{};
                if(!read(list+k*8,c.instance))return fail("instance read");
                if(!c.instance)return fail("missing instance");
                if(!read(c.instance+0x108,sid))return fail("clip read");
                if(walk){
                    if(walk->visited<walk->names.size())walk->names[walk->visited]=sid;
                    ++walk->visited;
                }
                if(sid!=clip&&(!asset||identityOnly||sid!=asset.name))continue;
                if(asset&&!identityOnly)c.state=sid;
                if(walk){
                    walk->candidate=c;walk->matched=sid;
                    walk->matchedLayer=i;walk->matchedTrack=j;walk->matchedEntry=k;
                }
                if(identityOnly&&!found){found=c;continue;}
                if(found)return fail("multiple matches");
                if(!bound(c,absolute))return fail("sampler refused");
                if(walk)walk->candidate=c;
                if(!c.sampler)return fail("missing sampler");
                if(!c.art)return fail("missing art");
                if(!read(c.art+0x18,resolved))return fail("asset name read");
                if(walk)walk->resolved=resolved;
                if(resolved!=(asset?asset.name:clip))return fail("asset name mismatch");
                if(asset&&c.art!=asset.art)return fail("different registered asset");
                if(!read(c.art+0x38,c.data))return fail("asset data read");
                if(walk)walk->candidate.data=c.data;
                if(!c.data)return fail("missing asset data");
                if(asset&&c.data!=asset.data)return fail("different registered data");
                if(!read(c.data+0x22,frames))return fail("frames read");
                if(walk)walk->frames=frames;
                if(frames<2)return fail("invalid frames");
                if(!read(c.data+0x1c,fps))return fail("rate read");
                if(walk)walk->rate=fps;
                if(!std::isfinite(fps)||fps<12||fps>120)return fail("invalid rate");
                if(absolute)c.phase/=float(frames-1);
                if(walk)walk->candidate.phase=c.phase;
                if(!std::isfinite(c.phase)||c.phase<0||c.phase>1)return fail("invalid phase");
                c.seconds=float(frames-1)/fps;
                found=c;
            }
        }
    }
    if(walk)walk->budget=budget;
    if(scanned)*scanned=true;
    return found;
}
struct ScanProof {
    Walk walk[2]{};
    bool complete[2]{};
    std::optional<Cursor> results[2];
    const char* failed{};
};
template<class Read>
inline std::optional<Cursor> SampleWith(U body,U clip,Read reader,bool* scanned,std::optional<float> stopPhase,
                                        bool identityOnly,ScanProof* proof,const RoleAsset& asset={}){
    const auto read=[&](bool& complete,Walk* walk){
        return CursorAt(body,clip,reader,[&](Cursor& c,bool& absolute){
            infected_matcher::BoundSample b{};
            if(!infected_matcher::ReadBoundSample(c.instance,b,reader,stopPhase.has_value(),walk?&walk->failure:nullptr)){
                if(walk){walk->candidate.sampler=b.player;walk->candidate.art=b.art;walk->candidate.phase=b.time;}
                return false;
            }
            c.art=b.art;c.sampler=b.player;c.phase=stopPhase.value_or(b.time);absolute=!stopPhase&&b.absolute;return true;
        },&complete,identityOnly,walk,asset);
    };
    bool a{},b{};
    const auto first=read(a,proof?&proof->walk[0]:nullptr),second=read(b,proof?&proof->walk[1]:nullptr);
    const bool stable=a&&b&&first==second;
    if(scanned)*scanned=stable;
    if(proof){
        proof->complete[0]=a;proof->complete[1]=b;
        proof->results[0]=first;proof->results[1]=second;
        proof->failed=!a?proof->walk[0].failure:!b?proof->walk[1].failure:stable?"":
            !first||!second?"presence changed":first->state!=second->state?"state name changed":first->instance!=second->instance?"instance changed":
            first->sampler!=second->sampler?"sampler changed":first->art!=second->art?"art changed":
            first->data!=second->data?"data changed":first->phase!=second->phase?"phase changed":"duration changed";
    }
    return stable?first:std::nullopt;
}
}
