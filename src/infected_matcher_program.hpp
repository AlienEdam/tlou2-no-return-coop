// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "infected_matcher_draw.hpp"
#include "human_clip_retarget.hpp"
#include <algorithm>
#include <array>
#include <span>

namespace standalone::infected_matcher {
// The stock base state track orders instances newest first. Only an ordinary,
// fully supported base blend is eligible. Build and verify it off the live list.
struct BoundSample {
    Id bank{},rows{},player{},table{},art{},clock{};
    float time{};
    bool absolute{};
    bool operator==(const BoundSample&)const=default;
};
// Follow the same selected player as the state emitter. An unresolved player
// produces the stock reference pose even if the instance still names a clip.
template<class Read>bool ReadBoundSample(Id instance,BoundSample& sample,Read read,bool bindingOnly=false,const char** failure=nullptr){
    const auto fail=[&](const char* why){if(failure)*failure=why;return false;};
    std::int32_t index{};unsigned count{};Id stride{},leaf{};
    if(!samplerMethods.plainTable)return fail("sampler methods unavailable");
    if(!read(instance+0x138,index))return fail("sampler index read");
    if(index<0)return fail("negative sampler index");
    if(!read(instance+0x130,sample.bank))return fail("bank read");
    if(!sample.bank)return fail("missing bank");
    if(!read(sample.bank+0xdc,count))return fail("bank count read");
    if(static_cast<unsigned>(index)>=count)return fail("sampler index outside bank");
    if(!read(sample.bank+0xd0,stride))return fail("stride read");
    if(stride<sizeof(Id))return fail("invalid stride");
    if(!read(sample.bank+0xc8,sample.rows))return fail("rows read");
    if(!sample.rows)return fail("missing rows");
    if(index&&stride>(UINTPTR_MAX-sample.rows)/static_cast<unsigned>(index))return fail("row overflow");
    if(!read(sample.rows+static_cast<unsigned>(index)*stride,sample.player))return fail("player read");
    if(!sample.player)return fail("missing player");
    if(!read(sample.player,sample.table))return fail("player table read");
    if(!sample.table)return fail("missing player table");
    if(!read(sample.table+0x70,leaf))return fail("sampler method read");
    const auto player=sample.player;
    if(sample.table==samplerMethods.plainTable&&leaf==samplerMethods.plainLeaf){
        std::uint8_t variant{},flip{};
        if(!read(player+0x68,sample.art))return fail("plain art read");
        if(!sample.art)return fail("missing plain art");
        if(!read(sample.art+0x34,variant))return fail("variant read");
        if(variant&4)return fail("unsupported variant");
        if(!read(player+0x84,flip))return fail("plain flip read");
        if(flip)return fail("plain flip");
        if(bindingOnly)return true;
        if(!read(player+0x78,sample.time))return fail("plain clock read");
        if(!std::isfinite(sample.time)||sample.time<0.f||sample.time>1.f)return fail("invalid plain clock");
        return true;
    }
    if(sample.table!=samplerMethods.motionTable)return fail("unsupported sampler table");
    if(leaf!=samplerMethods.motionLeaf)return fail("unsupported sampler method");
    Id owner{},context{},handle{},slot{};unsigned available{},expected{},actual{};
    std::uint8_t flags{},direct{},flip{};
    // The motion player's direct branch needs its current cached frame object.
    sample.absolute=true;
    if(!read(player+0xa0,context))return fail("context read");
    if(!context)return fail("missing context");
    if(!read(player+0x50,owner))return fail("owner read");
    if(!owner)return fail("missing owner");
    if(!read(owner+0xd18,flags))return fail("owner flags read");
    if(flags&1)return fail("owner flags");
    if(!read(owner+0xb58,available))return fail("availability read");
    if(!available)return fail("motion unavailable");
    if(!read(player+0x248,direct))return fail("direct flag read");
    if(!direct)return fail("indirect motion");
    if(!read(player+0x24d,flip))return fail("motion flip read");
    if(flip)return fail("motion flip");
    if(!read(owner+0xb48,sample.art))return fail("motion art read");
    if(!sample.art)return fail("missing motion art");
    if(!read(player+0x68,handle))return fail("motion handle read");
    if(!handle)return fail("missing motion handle");
    if(!read(player+0x60,slot))return fail("motion slot read");
    if(!slot)return fail("missing motion slot");
    if(!read(player+0x78,expected))return fail("expected generation read");
    if(!read(slot+0x58,actual))return fail("actual generation read");
    if(actual!=expected)return fail("motion generation changed");
    if(!read(player+0x58,sample.clock))return fail("clock object read");
    if(!sample.clock)return fail("missing motion clock");
    if(bindingOnly)return true;
    if(!read(sample.clock+0x1c0,sample.time))return fail("motion time read");
    if(!std::isfinite(sample.time)||sample.time<0.f)return fail("invalid motion time");
    return true;
}
struct TrackSample {
    Id instance{},sid{},data{};
    BoundSample sample{};
    unsigned source{};
    float frame{},fade{};
    std::uint16_t frames{};
    bool operator==(const TrackSample&)const=default;
};
struct Track {
    Id registry{},layer{},tracks{},track{},instances{},resource{},hierarchy{};
    unsigned entries{},index{},hierarchyId{},skeleton{},count{};
    std::array<TrackSample,4> samples{};
    bool operator==(const Track&)const=default;
};
inline bool SingleMotion(const Track& t){
    const auto& first=t.samples[0];
    return t.count==1&&first.sid&&first.fade==1.f&&first.sample.absolute&&first.sample.art;
}
struct LocalProgram {
    // Four six-word clip nodes, three six-word blends, header and terminator.
    std::array<unsigned,46> words{};
    unsigned count{};
    std::span<const unsigned> Words()const{return {words.data(),count};}
};
// Read the local resolved base track. A second live layer, track or opaque
// layer callback can contribute to the pose and cannot be represented here.
template<class Read>
bool ReadTrack(Id ac,Id ctx,Track& t,Read read,Step* failure=nullptr,TrackEvidence* evidence=nullptr) {
    if(evidence){*evidence={};evidence->checked=true;}
    bool extra=false;
    const auto refused=[&](Step why){
        if(extra)why=Step::GuestTrackExtraLayer;
        if(failure)*failure=why;
        if(evidence)evidence->refusal=why;
        return false;
    };
    constexpr Id baseSid=0x9a7ce19baa54c278ULL;
    if(!ac||!ctx||!read(ctx,t.resource)||!t.resource||!read(t.resource+0x50,t.hierarchy)||!t.hierarchy||
       !read(t.resource+0x34,t.skeleton)||!t.skeleton||!read(t.hierarchy+4,t.hierarchyId)||!t.hierarchyId||
       !read(ac+0x20,t.entries)||!t.entries||t.entries>32||!read(ac+0x28,t.registry)||!t.registry)return refused(Step::GuestTrackRegistry);
    for(unsigned i=0;i<t.entries;++i){
        const auto row=t.registry+0x20ull*i;
        std::uint8_t active{};
        if(!read(row+0x14,active))return refused(Step::GuestTrackRegistry);
        if(!active)continue;
        Id name{},base{},layerName{};unsigned kind{};
        if(!read(row,name)||!read(row+8,base)||!base||!read(base+8,kind))return refused(Step::GuestTrackRegistry);
        if(name!=baseSid){
            if(!dormantLayer||!dormantLayer(base,kind)){
                if(!evidence)return refused(Step::GuestTrackExtraLayer);
                if(!extra)evidence->extraLayer=name;
                extra=true;
            }
            continue;
        }
        if(t.layer||kind!=2||!read(base+0x20,layerName)||layerName!=name)return refused(Step::GuestTrackRegistry);
        t.layer=base;t.index=i;
        if(evidence)evidence->layerIndex=i;
    }
    unsigned tracks{};std::uint16_t instances{};std::uint8_t trackOverlay{};
    if(!t.layer||!read(t.layer+0x640,tracks)||tracks!=1||!read(t.layer+0x638,t.tracks)||!t.tracks||
       !read(t.tracks,t.track)||!t.track||!read(t.track,t.instances)||!t.instances||
       !read(t.track+0x18,trackOverlay)||trackOverlay||!read(t.track+0x12,instances)||!instances||instances>t.samples.size())return refused(Step::GuestTrackLayout);
    t.count=instances;
    if(evidence)evidence->instances=t.count;
    // Read the resolved player even when an auxiliary layer wins. Its clip is
    // diagnostic at that point: the complete pose still belongs to replay.
    auto& first=t.samples[0];
    if(!read(t.instances,first.instance)||!first.instance||!read(first.instance+0x108,first.sid)||!first.sid)
        return refused(Step::GuestTrackState);
    const bool firstBound=ReadBoundSample(first.instance,first.sample,read);
    if(evidence){
        evidence->stateSid=first.sid;
        if(firstBound&&read(first.sample.art+0x18,evidence->selectedSid)&&evidence->selectedSid){
            evidence->sampler=first.sample.absolute?Sampler::Motion:Sampler::Plain;
            evidence->samplerTime=first.sample.time;
        }
    }
    if(extra)return refused(Step::GuestTrackExtraLayer);
    for(unsigned field:{0x680u,0x688u,0x690u}){
        Id callback{};
        if(!read(t.layer+field,callback)||callback)return refused(Step::GuestTrackCallback);
    }
    for(unsigned i=0;i<t.count;++i){
        auto& v=t.samples[i];
        std::uint8_t timeGate{},blendFlags{},quantized{};float phaseOverride{};std::int32_t sharedTime{},mask{};
        if(i&&(!read(t.instances+sizeof(Id)*i,v.instance)||!v.instance||!read(v.instance+0x108,v.sid)||!v.sid))
            return refused(Step::GuestTrackState);
        if(!read(v.instance+0x1b4,timeGate)||(timeGate&0x8f)||
           !read(v.instance+0x1e4,phaseOverride)||phaseOverride!=-1.f||
           !read(v.instance+0x1e8,sharedTime)||sharedTime>=0||!read(v.instance+0x1b5,blendFlags)||(blendFlags&0x21)||
           !read(v.instance+0x1d0,mask)||mask>=0||
           !read(v.instance+0x18c,v.fade)||!std::isfinite(v.fade)||
           v.fade<0.f||v.fade>1.f)return refused(Step::GuestTrackState);
        if(!(i?ReadBoundSample(v.instance,v.sample,read):firstBound))return refused(Step::GuestTrackSampler);
        if(Classify(v.sid)==Gait::Unknown&&!SingleMotion(t))return refused(Step::GuestTrackUnlistedSampler);
        const auto art=v.sample.art;
        Id name{};unsigned authored{};
        if(!art||!read(art+0x18,name)||name!=v.sid||!read(art+0x50,v.source)||v.source!=t.skeleton||
           !read(art+0x38,v.data)||!v.data||!read(v.data+4,authored)||authored!=t.hierarchyId||
           !read(v.data+0x22,v.frames)||v.frames<2)return refused(Step::GuestTrackArt);
        v.frame=v.sample.time;
        if(!v.sample.absolute){
            if(!read(v.data+0x38,quantized))return refused(Step::GuestTrackArt);
            v.frame*=static_cast<float>(v.frames-1);
            if(quantized)v.frame=std::ceil(v.frame);
        }
        if(!human_clip::ClipFits(art,authored,v.frame,read))return refused(Step::GuestTrackArt);
    }
    return true;
}
inline LocalProgram MakeProgram(const Track& t) {
    LocalProgram p{};
    if(!t.count||t.count>t.samples.size()||t.samples[t.count-1].fade!=1.f)return p;
    const auto add=[&](std::initializer_list<unsigned> values){
        for(auto v:values)p.words[p.count++]=v;
    };
    add({0x20003,1});
    for(unsigned n=t.count;n;--n){
        const auto& v=t.samples[n-1];
        if(!v.sample.art||!v.source||v.frames<2||!std::isfinite(v.frame)||v.frame<0.f||v.frame>static_cast<float>(v.frames-1)||
           !std::isfinite(v.fade)||v.fade<0.f||v.fade>1.f||(Classify(v.sid)==Gait::Unknown&&!SingleMotion(t)))return {};
        if(v.fade==0.f)continue;
        const bool base=n==t.count;
        const unsigned target=base?0u:1u;
        add({0x60007,v.source,static_cast<unsigned>(v.sample.art),static_cast<unsigned>(v.sample.art>>32),target,std::bit_cast<unsigned>(v.frame)});
        if(!base){p.words[1]=2;add({0x60008,0,1,0,1,std::bit_cast<unsigned>(v.fade)});}
    }
    add({0x20004,0});
    return p;
}
}
