#pragma once
#include "../src/coop_revive_pose.hpp"
#include <stdexcept>
namespace r249_revive_play_tests {
namespace rv=standalone::coop_revive;
namespace art=standalone::coop_revive_play;
inline void Check(bool value,const char* why){if(!value)throw std::runtime_error(why);}
inline void Run(){
    art::Sequence owner,other;
    art::Tune tune;
    rv::View patient{},helper{};
    patient.binding=4;helper.binding=21;
    patient.negotiated=helper.negotiated=true;
    patient.localDown=helper.remoteDown=true;
    patient.localEpisode=helper.remoteEpisode=7;
    Check(owner.Select(patient,100,tune)==art::Fall&&other.Select(helper,100,tune)==art::Free,"only the physical patient falls");
    Check(owner.Select(patient,900,tune)==art::Crawl,"downed owner can crawl");
    patient.beingHelped=helper.helping=true;
    for(const unsigned ms:{0u,1200u,4600u}){
        patient.progressMs=helper.progressMs=ms;
        Check(owner.Select(patient,1000+ms,tune)==(ms==0?art::ReceiveEnter:ms==1200?art::ReceiveLoop:art::ReceiveFinish),"patient's phase");
        Check(other.Select(helper,1000+ms,tune)==(ms==0?art::GiveEnter:ms==1200?art::GiveLoop:art::GiveFinish),"rescuer's matching phase");
    }
    patient.beingHelped=helper.helping=false;patient.progressMs=helper.progressMs=0;
    Check(owner.Select(patient,5700,tune)==art::Crawl&&other.Select(helper,5700,tune)==art::Free,"release during pull returns the patient to crawl and the helper to locomotion");
    patient.beingHelped=helper.helping=true;
    Check(owner.Select(patient,7000,tune)==art::ReceiveEnter&&other.Select(helper,7000,tune)==art::GiveEnter,"second attempt restarts both halves");
    patient.progressMs=helper.progressMs=4500;
    Check(owner.Select(patient,11500,tune)==art::ReceiveFinish&&other.Select(helper,11500,tune)==art::GiveFinish,"pull begins before booking");
    patient.localRescuedEpisode=helper.remoteRescuedEpisode=7;
    patient.localDown=helper.remoteDown=patient.beingHelped=helper.helping=false;
    Check(owner.Select(patient,12000,tune)==art::ReceiveFinish&&other.Select(helper,12000,tune)==art::GiveFinish,"owner confirms recover without restarting the pull");
    Check(owner.Select(patient,12400,tune)==art::Free&&other.Select(helper,12400,tune)==art::Free,"both release their physical actor");
    Check(owner.Select(patient,12500,tune)==art::Free&&other.Select(helper,12500,tune)==art::Free,"duplicate recovery does not replay");
    rv::View down=patient;down.localDown=true;down.localEpisode=8;
    Check(owner.Select(down,13000,tune)==art::Fall,"a fresh owner episode can fall again");
    down.negotiated=false;down.beingHelped=true;
    Check(owner.Select(down,13900,tune)==art::Crawl,"loss of peer keeps physical owner prone and ignores stale help");
    down.terminal=true;
    Check(owner.Select(down,14000,tune)==art::Free,"terminal releases action ownership");
    patient.binding++;
    Check(owner.Select(patient,14100,tune)==art::Free,"new room does not replay a previous recovery");
    art::HoldInput button{};
    Check(button.Read(true,false,false,0x8000),"mapped controller press");
    Check(button.Read(false,false,false,0x8200),"same button held after press pulse");
    Check(!button.Read(false,false,false,0x0200),"holding another control cannot revive after release");
    Check(button.Read(false,true,false,0),"native DualSense / remapped hold needs no XInput");
    Check(!button.Read(false,false,true,0),"raw E never starts a remapped interaction on its own");
    Check(button.Read(true,false,true,0)&&button.Read(false,false,true,0)&&!button.Read(false,false,false,0),"mapped keyboard press held until release");
    const auto a=art::Anchor({1,2,3},{1,2,4.5f},0,false),b=art::Anchor({1,2,3},{1,2,4.5f},0,true);
    Check(a.valid&&b.valid&&a.at==std::array<float,3>{1,2,3}&&std::abs(b.at[2]-3.7f)<.001f,"patient anchor fixed and helper faces them at reach");
    Check(!art::Anchor({1,2,3},{11,2,3},0,true).valid,"no pair warp on a bad seat position");
}
}
