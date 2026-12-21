// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "rescue_contact.hpp"
#include "grapple_rescue_native.hpp"
#include "coop_revive_play.hpp"
#include "limb_record.hpp"

namespace standalone::grapple_rescue::contact {
namespace performers=coop_revive_play::performers;
struct Previous {
    Attempt id{};
    Id scope{},frame{},checked{};
    Cast cast{};
    std::array<std::optional<Pose>,3> draw;
};
inline Previous previous;
inline std::atomic_flag sampling{};
struct Frame {
    Id frame{},scope{},sample{},stamp{},sampledAt{},sampledFrame{};
    Attempt attempt{};
    Cast cast{};
    bool victim{},host{};
    RescueDraws draws{};
    rescue_alignment::Connection route{};
    // Copy only the script's completed publication while it is serialized.
    void Snapshot(Id serial){
        if(!history_log::On())return;
        const auto& active=turn::window;
        const auto& armed=alignment::watch;
        stamp=GetTickCount64();
        if(active.id.press&&active.scope==runtimeScope&&stamp<=active.until){
            attempt=active.id;cast=active.cast;victim=active.local;host=active.host;draws=active.samples;
            sampledAt=active.sampledAt;sampledFrame=active.sampledFrame;
        }else if(armed.grab&&armed.scope==runtimeScope&&stamp<=armed.seen+rescue_alignment::HistoryMs){
            attempt={armed.grab,rescue_alignment::journal.Stamp().press};
            cast=armed.cast;victim=armed.victim;host=armed.host;
        }else return;
        scope=runtimeScope;frame=serial;route=alignment::route;
    }
    bool Current(unsigned i,Id body)const{
        return scope==enemies::scopeVersion.load()&&alignment::Verified(cast.actor[i],body,i,victim);
    }
    void Probe(unsigned role,Id body,Id rig)const{
        const auto current=[&]{
            Id now{};
            return body&&rig&&Current(role,body)&&mem::Read(body+0x1c0,now)&&now==rig;
        };
        CheckCandidates(current,[&](Id clip){return performers::LookupResident(body,clip);},
            [&](Id clip,bool same,const performers::ClipCheck& c){
                history_log::Keep(history_log::Rescue,"interrupt lookup",
                    "sample role actor generation bodyTag rigTag clip same artTag found hierarchy clipHierarchy frames rateBits durationBits resolves",
                    {sample,role,cast.actor[role].id,cast.actor[role].handle.generation,obs::Tag(body),obs::Tag(rig),clip,same,
                     obs::Tag(c.art),c.found,c.bodyHierarchy,c.clipHierarchy,c.frames,c.fps,c.seconds,same&&c.seconds>0},
                    same?c.why:"unverified or changed rig");
            });
    }
    void Role(unsigned i,bool probe,bool consecutive){
        const auto& actor=cast.actor[i];
        const Id body=cast.body[i];
        Id rig{},again{};
        human_posture::Tables tables{},after{};
        Points points{};
        const bool bound=Current(i,body);
        const bool hasRig=bound&&mem::Read(body+0x1c0,rig)&&rig;
        if(hasRig&&human_posture::ReadTables(rig,tables)){
            points=Measure(i,tables,[](Id at,auto& v){return mem::Read(at,v);},
                [](Id at,void* data,std::size_t n){return mem::ReadBytes(at,data,n);});
            if(!mem::Read(body+0x1c0,again)||again!=rig||!human_posture::ReadTables(rig,after)||after!=tables||
               !Current(i,body))points={};
        }
        const auto& d=draws[i];
        Pose actual{};
        const bool visible=bound&&bn::Displayed(actor,body,actual)&&rescue_turn::Finite(actual)&&Current(i,body);
        history_log::Keep(history_log::Rescue,"role",
            "sample role actor generation slotTag bodyTag rigTag bound found valid visible clip phaseBits xBits yBits zBits qxBits qyBits qzBits qwBits",
            {sample,i,actor.id,actor.handle.generation,obs::Tag(actor.handle.slot),obs::Tag(body),obs::Tag(rig),bound,
             points.found,points.valid,visible,d.clip,d.phase,actual.position[0],actual.position[1],actual.position[2],
             actual.rotation[0],actual.rotation[1],actual.rotation[2],actual.rotation[3]});
        for(unsigned k=0;k<joints.size();++k)if(points.valid&(1u<<k)){
            const auto& p=points.world[k];
            history_log::Keep(history_log::Rescue,"world joint","sample role index joint xBits yBits zBits qxBits qyBits qzBits qwBits",
                {sample,i,k,joints[k],p.position[0],p.position[1],p.position[2],p.rotation[0],p.rotation[1],p.rotation[2],p.rotation[3]});
        }
        const auto& prior=previous.draw[i];
        auto progress=visible&&consecutive&&prior&&d.clip?ProgressTo(*prior,actual,d.world):Progress{};
        if(d.clip)history_log::Keep(history_log::Rescue,"effective root progress",
            "sample role previousFrame clip valid rotationBits translationBits targetXBits targetYBits targetZBits targetQxBits targetQyBits targetQzBits targetQwBits",
            {sample,i,previous.frame,d.clip,progress.valid,progress.rotation,progress.translation,
             d.world.position[0],d.world.position[1],d.world.position[2],d.world.rotation[0],d.world.rotation[1],
             d.world.rotation[2],d.world.rotation[3]});
        previous.draw[i]=visible?std::optional{actual}:std::nullopt;
        if(i<2&&probe)Probe(i,body,rig);
    }
    // After the native frame, wound batch and game locks have all left.
    // Sampling is never retried on a worker or on the next occupant of a slot.
    ~Frame(){
        if(!attempt.grab||!history_log::On())return;
        if(limb_record::Deciding()||sampling.test_and_set(std::memory_order_acquire)){
            history_log::Keep(history_log::Rescue,"sample unavailable","scope grab press frame",{scope,attempt.grab.token,attempt.press,frame});
            return;
        }
        const auto error=GetLastError();
        const bool same=previous.id==attempt&&previous.scope==scope&&previous.cast==cast;
        if(!same||previous.frame!=frame){
            sample=history_log::Next();
            const auto& g=attempt.grab;
            history_log::Keep(history_log::Rescue,"frame",
                "sample scope hostBoot guestBoot encounter host localVictim grab press spawner ordinal variant frame tick phaseFrame phaseTick",
                {sample,scope,route.hostBoot,route.joinBoot,route.encounter,host,victim,g.token,attempt.press,
                 g.target.spawner,g.target.occurrence,g.variant,frame,stamp,sampledFrame,sampledAt});
            const bool probe=!same||stamp>=previous.checked+200;
            for(unsigned i=0;i<3;++i)Role(i,probe,same&&previous.frame+1==frame);
            previous.id=attempt;previous.scope=scope;previous.frame=frame;previous.cast=cast;
            if(probe)previous.checked=stamp;
        }
        sampling.clear(std::memory_order_release);SetLastError(error);
    }
};
}
