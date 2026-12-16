#pragma once
#include "../src/infected_visibility.hpp"
#include <filesystem>
#include <fstream>

namespace infected_visibility_tests {
using standalone::infected_visibility::Track;
using Sample=standalone::infected_visibility::Sample;
using Id=std::uint64_t;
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
    track.Shown(other,4,42);
    auto reusedSlot=other;reusedSlot.body.slot++;reusedSlot.occurrence++;
    Check(!track.Restore(reusedSlot),"an equal generation on another handle and occurrence cannot inherit a show");
    auto recycled=other;++recycled.body.generation;track.Observe(recycled);
    Check(!track.Restore(recycled),"reused actor generation");
    track.Shown(recycled,4,42);recycled.living=false;track.Observe(recycled);
    Check(!track.Restore(recycled),"terminal cleanup");
}
inline void AdmissionProgram(){
    namespace vm=standalone::assault_director::script;
    namespace rules=vm::scaling_vm;
    namespace es=standalone::encounter_scaling;
    char folder[4096]{};
    Check(GetEnvironmentVariableA("NR_ENCOUNTER_MODULES",folder,sizeof(folder))>0,"archived Hunted manager");
    std::ifstream input(std::filesystem::path(folder)/"ss-survival-manager.bin",std::ios::binary);
    vm::Lambda fn{};input.seekg(0x7ac8);input.read(reinterpret_cast<char*>(&fn),sizeof(fn));
    Check(input&&fn.count==210&&fn.size>=12&&fn.size<4096,"retail reinforcement track");
    std::vector<Id> words((fn.size-12)/4);input.seekg(fn.code);
    input.read(reinterpret_cast<char*>(words.data()),words.size()*sizeof(Id));
    vm::Program program;Id fingerprint{};
    Check(input&&rules::ExtendRules(rules::routes[1],fn,words,program,fingerprint),"pinned stock spawn track");
    const auto& body=program.body;const auto n=program.fn.count;
    Check(words[17]==vm::Ins(32,0,0,1)&&body[18]==vm::Ins(vm::IfNot,25,0)&&
          words[104]==vm::Ins(vm::Lookup,0,19)&&words[fn.count+19]==standalone::assault_director::Sid("wave-manager-spawn-next-wave!"),
          "cap comparison and actual stock wave request");
    for(unsigned factor:{1u,2u})for(unsigned live:{2u,3u,5u,6u}){
        std::array<Id,64> r{};r[0]=live;r[1]=3;
        bool measured=false,admitted=false;
        auto run=[&](unsigned pc){
            for(unsigned i=0;i<60&&pc<body.size();++i){
                const auto op=body[pc++];const unsigned d=(op>>8)&255,a=(op>>16)&255,b=(op>>24)&255;
                switch(vm::OpOf(op)){
                case vm::IfNot:if(!r[a])pc=vm::Dest(op);break;
                case vm::Branch:pc=vm::Dest(op);break;
                case vm::Move:r[d]=r[a];break;
                case vm::Symbol:case vm::Lookup:r[d]=body[n+a];break;
                case vm::FastCall:
                    Check(r[a]==standalone::assault_director::Sid("send-event"),"admission instrumentation calls stock send-event");
                    if(r[49]==es::CapFactor&&b==1)r[d]=factor;
                    else if(r[49]==es::Cap&&b==4){Check(r[52]==live,"live Hunted census");r[d]=r[50]*r[51];}
                    else if(r[49]==es::Admit&&b==5){
                        Check(r[50]==3&&r[51]==live&&r[52]==3*factor&&r[53]==factor,"actual admission carries the original census");
                        admitted=true;r[d]=0;
                    }else Check(false,"unexpected cap event");
                    break;
                case 32:r[d]=r[a]<r[b];measured=true;return;
                default:Check(false,"unexpected admission overlay instruction");
                }
                if(pc==105)return;
            }
            Check(false,"unterminated admission overlay");
        };
        run(17);Check(measured&&r[0]==(live<3*factor),"retail full-room branch preserved");
        if(r[0])run(104);
        Check(admitted==(live<3*factor),"only an admitted wave request records capacity");
    }
}
inline void Run(const std::filesystem::path& dir){
    namespace es=standalone::encounter_scaling;
    es::HuntedCounts state{};
    for(Id n:{5u,6u,7u}){
        state.Observe({7,100+n,3,n,6,2,true},false);
        state.Observe({7,100+n,3,n,6,2,true},true);
    }
    state.Observe({8,200,3,9,6,2,false},false);
    Check(state.scope==7&&state.maximum==7&&state.ticks==3&&state.over==1&&state.atLimit==2&&
          state.live==7&&state.cap==6&&state.admitted==3,"Hunted host census boundaries");
    state.Observe({8,210,4,2,4,1,true},false);
    Check(state.ticks==1&&state.maximum==2&&!state.over&&!state.atLimit,"Hunted scope reset");
    es::Census({7,100,3,7,6,2,true},false);
    es::Census({7,101,3,6,6,2,true},true);
    std::ostringstream stream;es::CensusJson(stream,7);
    for(auto word:{"\"liveHostiles\":7","\"maxSeen\":7","\"effectiveCap\":6","\"ticksOverCap\":1",
                   "\"spawnsAdmittedAtOrOverCap\":1","\"lastAdmissionLive\":6"})
        Check(stream.str().find(word)!=std::string::npos,"host Hunted status fields");
    std::puts("PASS r536 Hunted host comparison ticks, maximum, over-cap and fresh at-cap admissions");
    for(Id active:{0u,8u}){
        std::ostringstream hidden;es::CensusJson(hidden,active);
        Check(hidden.str()==",\"huntedHost\":null","guest or reconnect published old counts");
    }
    es::Census({8,111,3,6,6,2,true},true);
    std::ostringstream request;es::CensusJson(request,8);
    for(auto name:{"tick","stockCap","factor","effectiveCap","liveHostiles"})
        Check(request.str().find(std::string("\"")+name+"\":null")!=std::string::npos,"invented comparison");
    Check(request.str().find("\"lastAdmissionCap\":6")!=std::string::npos,"missing first request");
    std::puts("PASS r549 guest and reconnect hide old Hunted counts, request-first comparison unknown");
    Controls();if(dir.empty())return;
    AdmissionProgram();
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
        Check(f.eof()&&rows==186&&hidden[0]==21&&hidden[1]==25&&controls[0]==73&&controls[1]==20&&released==44,
              "all distinct host and guest frames including death cleanup");
    }
    std::puts("PASS r300 Police Basement visibility replays 21 and 25 hidden frames plus 93 visible controls on both seats at 1x and 2x");
}
}
