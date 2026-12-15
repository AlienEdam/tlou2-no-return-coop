// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "infected_matcher.hpp"
#include "player_draw_evidence.hpp"
#include "freeze_telemetry.hpp"
#include <bit>
#include <map>
#include <tuple>
namespace standalone::infected_matcher {
inline std::atomic<bool> producerReady{};
struct Clip {Id sid{};float phase{};Gait gait{};};
inline Gait Classify(Id sid){
    struct Entry {Id sid;Gait gait;};
    static constexpr Entry clips[]={
#include "infected_matcher_clips.inc"
    };
    const auto it=std::lower_bound(std::begin(clips),std::end(clips),sid,[](const Entry& c,Id id){return c.sid<id;});
    return it!=std::end(clips)&&it->sid==sid?it->gait:Gait::Unknown;
}
template<class Read>
Clip Output(std::span<const std::uint32_t> words,Read read){
    const auto asset=[&](Id address,float phase){
        Id sid{};
        if(!read(address+0x18,sid))return Clip{};
        return Clip{sid,phase,Classify(sid)};
    };
    const auto blend=[](unsigned op,unsigned mode,float weight,bool same,Clip a,Clip b){
        if(weight==0.f||same)return a;
        if(op!=8||mode!=1)return Clip{};
        if(weight==1.f)return b;
        if(a.gait==Gait::Unknown||b.gait==Gait::Unknown)return Clip{};
        return weight>.5f?b:a;
    };
    bool complete{};
    auto result=player_draw::RecordedOutput(words,asset,[](Id,bool save,Clip current){return save?current:Clip{};},
                                            complete,Clip{},Clip{},blend);
    return complete?result:Clip{};
}
inline bool Usable(const Draw& draw,Clip clip,Clip previous,bool consecutive){
    if(draw.gait==Gait::Unknown||clip.gait!=draw.gait)return false;
    if(draw.moving&&(clip.gait==Gait::Idle||clip.gait==Gait::LowIdle))return false;
    return !consecutive||clip.sid!=previous.sid||clip.phase!=previous.phase;
}
struct Phases {
    Clip previous{},latest{};
    Id frame{},epoch{};
    bool adjacent{};
    bool Accept(const Draw& d,Clip clip){
        if(frame!=d.frame||epoch!=d.epoch){
            adjacent=frame&&epoch==d.epoch&&frame+1==d.frame;
            previous=latest;frame=d.frame;epoch=d.epoch;
        }
        // Multiple command jobs on one render all compare against the preceding render.
        latest=clip;
        return Usable(d,clip,previous,adjacent);
    }
};
using Probe=bool(*)(std::uintptr_t,Draw&,const Clip*);
using Publish=void(*)(std::uintptr_t,Clip);
inline Probe probe{};
inline Publish publish{};
inline bool (*dormantLayer)(std::uintptr_t,unsigned){};
struct SamplerMethods {Id plainTable{},plainLeaf{},motionTable{},motionLeaf{};};
inline SamplerMethods samplerMethods{};
inline void (*protectedDraw)(std::uintptr_t){};
enum class Route { Native, Host, Stock, Protected, Unavailable };
inline constexpr std::array routes{"matcher","host replay","stock fallback","existing signed path","no returned job"};
inline freeze::Ring<13,4096> jobs;
inline void Record(const Draw& d,Route route){
    constexpr std::array stage{Step::GuestDrawsAdmitted,Step::GuestDrawsReplayed,Step::GuestDrawsStock,
                               Step::GuestDrawsSigned,Step::GuestDrawsUnavailable};
    Note(stage[static_cast<unsigned>(route)]);
    jobs.Put({d.frame,d.scope,d.spawner,d.occurrence,d.id,d.peer,d.generation,static_cast<unsigned>(d.reason),
              static_cast<unsigned>(route),d.captured,static_cast<unsigned>(d.gait),d.matched,
              d.measured?std::bit_cast<std::uint32_t>(d.error):UINT32_MAX});
}
inline void WriteJournal(std::ostream& out){
    if(!enabled.load(std::memory_order_relaxed))return;
    static std::mutex mutex;
    static Id last{},scope{};
    static std::map<std::tuple<Id,Id,Id>,bool> protectedLife;
    std::lock_guard guard(mutex);
    const auto end=jobs.next.load(std::memory_order_acquire);
    const auto begin=(std::max)(last+1,end>jobs.slots.size()?end-jobs.slots.size()+1:Id{1});
    Id missing=begin-last-1;
    bool comma=false;
    out<<",\"infectedMatcherJobs\":[";
    for(auto n=begin;n<=end;++n){
        const auto& s=jobs.slots[(n-1)%jobs.slots.size()];
        if(s.tag.load(std::memory_order_acquire)!=2*n){++missing;continue;}
        std::array<Id,13> v{};
        for(unsigned i=0;i<v.size();++i)v[i]=s.values[i].load(std::memory_order_relaxed);
        if(s.tag.load(std::memory_order_acquire)!=2*n||v[7]>=names.size()||v[8]>=routes.size()){++missing;continue;}
        if(scope!=v[1]){protectedLife.clear();scope=v[1];}
        const bool protect=v[7]==static_cast<unsigned>(Reason::Protected);
        auto life=std::tuple{v[2],v[4],v[6]};
        const bool was=protectedLife[life];protectedLife[life]=protect;
        if(comma)out<<',';comma=true;
        out<<"{\"frame\":"<<v[0]<<",\"scope\":"<<v[1]<<",\"spawner\":"<<v[2]<<",\"occurrence\":"<<v[3]
           <<",\"id\":"<<v[4]<<",\"peer\":"<<v[5]<<",\"generation\":"<<v[6]<<",\"reason\":\""<<names[v[7]]
           <<"\",\"route\":\""<<routes[v[8]]<<"\",\"captureUs\":"<<v[9]<<",\"gait\":"<<v[10]<<",\"stanceMatched\":"<<v[11]
           <<",\"handoff\":\""<<(protect&&!was?"enter signed":!protect&&was?"return to ordinary":"none")<<"\",\"steeringErrorM\":";
        if(v[12]==UINT32_MAX)out<<"null";else out<<std::bit_cast<float>(static_cast<unsigned>(v[12]));
        out<<'}';
    }
    last=end;out<<"],\"infectedMatcherJournalDrops\":"<<missing<<PipelineStatus(true,producerReady.load());
}
}
