#pragma once
#include "../src/player_traversal.hpp"
#include "player_traversal_encounter.hpp"
#include <filesystem>
#include <fstream>
#include <memory>
#include <stdexcept>

namespace player_traversal_tests {
namespace h=standalone::player_traversal;
inline void Check(bool ok){if(!ok)throw std::runtime_error("traversal draw fixture");}

inline void WriteSeat(const std::filesystem::path& file,bool host){
    auto tape=std::make_unique<h::Journal>();
    tape->Session(17,29);
    h::Subject joel{{17,29,123,456,811,1,3},4,91,host};
    h::Subject ellie{{17,29,123,456,912,1,5},7,82,!host};
    const auto& physical=host?joel:ellie;const auto& copy=host?ellie:joel;
    const auto base=host?1000000ULL:2500000ULL;
    h::Token late{};
    for(unsigned frame=1;frame<=2200;++frame){
        const auto us=base+frame*20000ULL;
        tape->Frame(frame);
        const bool moving=frame>=30&&frame<=50;
        const float ramp=frame<30?0.f:frame<50?float(frame-30)*.045f:.9f;
        const float ownerY=(host?4.f:9.f)+ramp;
        const auto action=moving?h::Action::Jump:h::Action::Other;
        tape->Open(physical,{frame,us,frame},{h::Gate::Owner,true,false,ownerY},action);
        if(frame==31){
            tape->NativeEntry(physical.lease,physical.generation,us);
            tape->StockEvent(physical.lease,physical.generation,us,host?h::Action::Vault:h::Action::Clamber);
        }
        const auto local=tape->Attachment(0,physical.lease);
        tape->Post(local,us+1000,ownerY,ownerY);
        const bool blocked=!host&&frame>=42&&frame<=80;
        const float sent=(host?9.f:4.f)+ramp;
        tape->Open(copy,{frame,us,frame},{blocked?h::Gate::Held:h::Gate::Ordinary,true,false,sent});
        tape->SetResult(frame,!blocked,!blocked,blocked?h::Missing:sent);
        const auto remote=tape->Attachment(1,copy.lease);
        Check(remote&&!tape->Attachment(1,copy.lease+1));
        if(blocked)tape->GroundWrite(remote,us+500,{sent,4.f,4.f});
        const float rig=blocked?4.f:sent+.025f;
        // The logical body and setter can both agree with the owner while the rig is low.
        tape->Post(remote,us+1000,sent,rig);
        if(frame==44){late=remote;tape->GroundWrite(remote,us+1500,{sent,888.f,888.f});}
        if(frame==45)tape->Post(late,us+1500,10000.f,10000.f);
    }
    tape->Frame(2201);
    const auto s=tape->Read(true);
    Check(s.episodes.size()==1&&s.episodes[0].nativeEntries==1&&s.episodes[0].closed&&
          s.episodes[0].action==(host?h::Action::Vault:h::Action::Clamber)&&
          s.episodes[0].frames==s.episodes[0].draws&&s.episodes[0].draws>120);
    Check(s.spans[0].size()<30&&s.spans[1].size()<40&&s.lost==0);
    std::filesystem::create_directories(file.parent_path());
    std::ofstream out(file);const auto role=host?"host":"guest";
    out<<"{\"processId\":"<<(host?20:40)<<",\"processCreationFiletime\":1234,\"role\":\""<<role
       <<"\",\"playerMovementTrace\":{\"role\":\""<<role<<"\",\"hostBoot\":\"17\",\"guestBoot\":\"29\"},\"playerTraversal\":";
    h::Write(out,s,true);out<<'}';Check(out.good());
    // Two close stock entries remain distinct. An unrelated generation cannot name an entry.
    const auto entry=base+2202*20000ULL;
    tape->NativeEntry(physical.lease,physical.generation,entry);
    tape->StockEvent(physical.lease,physical.generation+1,entry,h::Action::Vault);
    tape->NativeEntry(physical.lease,physical.generation,entry+20000);
    tape->StockEvent(physical.lease,physical.generation,entry+20000,h::Action::Clamber);
    const auto consecutive=tape->Read(false);
    Check(consecutive.episodes.size()==3&&consecutive.missedEntries==1&&
          consecutive.episodes[1].action==h::Action::ClimbJump&&consecutive.episodes[2].action==h::Action::Clamber);
    tape->Session(39,13);Check(tape->Read(true).spans[0].empty());
}
inline void Run(const std::filesystem::path& path){
    WriteSeat(path/"LAN/NoReturnStandalone.movement.json",true);
    WriteSeat(path/"PC1/NoReturnStandalone.movement.json",false);
    player_traversal_encounter_tests::Generate(path);
    std::cout<<"PASS r333 passive traversal captures both completed rigs across held roots, stale callbacks and ordinary travel\n";
}
}
