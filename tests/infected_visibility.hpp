#pragma once
#include "../src/infected_visibility.hpp"
#include <filesystem>
#include <fstream>

namespace infected_visibility_tests {
using namespace standalone::infected_visibility;
inline void Controls(){
    Sample s{{8,71,101,201,301,9,0x12,0xff},17,27,100,4,true,false,true};
    Track track;track.Observe(s);track.Requested(1);
    auto hidden=s;hidden.body.mask=0;hidden.visible=false;++hidden.frame;
    Check(track.Observe(hidden)&&!track.Restore(hidden),"legitimate hide remains hidden");
    track.Requested(2);track.Shown(hidden,2,41);Check(track.Restore(hidden)==0x12,"show retains selective view bits");
    auto other=hidden;++other.body.model;track.Observe(other);
    Check(!track.Restore(other),"a relocated component needs a show on the current model");
    track.Requested(3);track.Shown(other,3,42);Check(track.Restore(other)==0x12,"fresh show resolves replacement model");
    auto culled=other;culled.body.views=0;track.Observe(culled);Check(!track.Restore(culled),"view culling");
    track.Shown(other,3,42);track.Requested(4);track.Shown(other,3,42);
    Check(!track.Restore(other),"older show loses to a newer hide");
    track.Shown(other,4,42);auto recycled=other;++recycled.body.generation;track.Observe(recycled);
    Check(!track.Restore(recycled),"reused actor generation");
    track.Shown(recycled,4,42);recycled.living=false;track.Observe(recycled);
    Check(!track.Restore(recycled),"terminal cleanup");
}
inline void Run(const std::filesystem::path& dir){
    Controls();if(dir.empty())return;
    for(unsigned reverse=0;reverse<2;++reverse)for(unsigned factor:{1u,2u}){
        // The same archived draws exercise both role assignments and the stock and scaled caps.
        standalone::encounter_scaling::Admission a{8,100,3,3,3*factor,factor,reverse!=0};
        Check(a.Extra()==(factor==2),"only a reinforcement admitted above the base cap uses extra capacity");
        std::ifstream f(dir/"draws.tsv");std::array<std::array<Track,2>,2> tracks{};
        unsigned seat{},occ{},gen{},mask{},views{},visible{},living{},rows{},hidden[2]{},controls[2]{},released{};
        Id spawner{},id{},handle{},model{},rig{},frame{},tick{};
        while(f>>seat>>occ>>spawner>>id>>handle>>gen>>model>>rig>>frame>>tick>>mask>>views>>visible>>living){
            Check(seat<=1&&(occ==4||occ==6),"archived affected occurrence");
            auto& track=tracks[seat][occ==6];
            const Sample s{{8,id,handle,model,rig,gen,static_cast<std::uint8_t>(mask),static_cast<std::uint8_t>(views)},
                           spawner,id,frame,occ,living!=0,(seat==0)!=(reverse!=0),visible!=0};
            track.Observe(s);++rows;
            Check(!track.Restore(s),"archived mask alone has no show authority");
            if(seat){Check(visible&&mask==255,"corresponding guest render stays visible");++controls[occ==6];}
            if(mask)continue;
            ++hidden[occ==6];
            auto branch=track;branch.Requested(1);branch.Shown(s,1,12);
            const auto bits=branch.Restore(s);
            if(!living){Check(!bits,"post-death samples stay hidden");continue;}
            Check(bits&&!(bits&~views),"witnessed show restores eligible bits");
            auto draw=s;draw.frame++;draw.body.mask=bits;
            const auto readback=standalone::rendered_stage::ObjectVisibility(bits,draw.body.views,-1,draw.frame);
            draw.visible=readback.visible;branch.Observe(draw);
            Check(draw.visible&&!branch.Restore(draw),"first eligible draw and no repeated write");
            ++released;
        }
        Check(f.eof()&&rows==186&&hidden[0]==21&&hidden[1]==25&&controls[0]==73&&controls[1]==20&&released&&released<46,
              "all distinct host and guest frames including death cleanup");
    }
    std::puts("PASS r300 Police Basement visibility replays 21 and 25 hidden frames plus 93 visible controls on both seats at 1x and 2x");
}
}
