#pragma once
#include "enemy_motion_journal.hpp"
#include "playback_life.hpp"

namespace standalone::enemy_motion {
// Serial status writer only. Copy accepted draw facts after the motion batch was
// written. No actor lookup, callback, new worker lock or file access on a job.
struct HumanPlaybackFile {
    enum Owner : unsigned char { Unknown, Stock, Host, Held };
    enum Flags : unsigned char { Publisher=1, Alive=2, Visible=4, Object=8, Requested=16, Sampled=32 };
    struct Row {
        Id hostBoot,guestBoot,spawner,local,peer,handle,body,frame,us,drawTick,requestTick,caller,reset,handbacks;
        unsigned run,encounter,ordinal,generation,batch,index,epoch,stream,sequence;
        Owner owner;
        unsigned char flags,mask,views,check,gap,receiver,commands;
        unsigned seal;
    };
    static_assert(sizeof(Row)==160);
    static constexpr Id cap=64*1024*1024;
    static constexpr Id limit=cap/sizeof(Row)*sizeof(Row);
    Id bytes{};
    bool failed{};

    template<class Sink> void Save(Id batch,std::span<const Draw> draws,Sink sink){
        if(!continuity::enabled)return;
        std::array<Row,64> rows;
        unsigned count{};
        const auto flush=[&]{
            if(!count)return;
            const auto length=count*sizeof(Row);
            if(sink(std::string_view(reinterpret_cast<const char*>(rows.data()),length)))bytes+=length;
            else{failed=true;continuity::playbackDrops+=count;}
            count=0;
        };
        static_assert(std::string_view(host_motion::EvidenceFields[11])=="handbacks");
        for(unsigned i=0;i<draws.size();++i){
            const auto& d=draws[i];const auto& a=d.actor;
            if(a.kind!=Human)continue;
            const PlaybackLife life{a.handle,a.generation,a.host?a.hostId:a.guestId};
            if(!life||!a.room||!a.bodyAddress||!d.frame||failed||batch>UINT32_MAX||
               bytes+(count+1)*sizeof(Row)>limit){++continuity::playbackDrops;continue;}
            const auto& l=d.layers;const auto& p=l.decision;
            // A controller match alone never proves which program completed.
            const Owner owner=!l.completed?Unknown:!l.peer?Stock:(l.fallbacks&human_layers::Held)?Held:Host;
            const auto flags=(a.host?Publisher:0)|(d.alive?Alive:0)|(d.visible?Visible:0)|
                (d.humanObjectVisible?Object:0)|(d.humanRequestedVisible?Requested:0)|(d.humanDrawTick?Sampled:0);
            rows[count++]={a.room.hostBoot,a.room.guestBoot,a.spawner,life.entity,a.host?a.guestId:a.hostId,
                life.handle,a.bodyAddress,d.frame,d.us,d.humanDrawTick,d.humanVisibilityTick,d.humanVisibilityCaller,
                p.reset,d.hostRoot.owner?d.hostRoot.fields[11]:UINT64_MAX,
                a.room.run,a.room.encounter,a.occurrence,life.generation,static_cast<unsigned>(batch),i,p.epoch,p.stream,l.sequence,
                owner,static_cast<unsigned char>(flags),d.humanViewMask,d.humanActiveViews,
                static_cast<unsigned char>(p.check),p.gap,p.receiver,static_cast<unsigned char>(p.commands),0x32504348u};
            if(count==rows.size())flush();
        }
        flush();
        continuity::playbackBytes=bytes;
    }
};
}
