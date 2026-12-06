#pragma once
#include "enemy_ping_transport.hpp"
#include <cstdio>
#include <sstream>

namespace mark_timing_tests {
template<class Sign> void Exercise(bool host,const Sign& sign){
    using namespace enemy_ping_tests;
    Seat<Sign> owner(host,sign),observer(!host,sign);
    Require(owner.Publish(Runner,71,1000),"owner publishes timed mark");
    const auto offer=owner.Send(1001).at(0);
    Require(observer.Read(offer,41004)&&observer.channel.Timing().markCount==0,"offer alone cannot mark");
    Require(owner.Read(observer.Send(41005).at(0),1010),"mark challenge");
    const auto confirm=owner.Send(1011).at(0);
    Require(observer.Read(confirm,41015)&&observer.Read(confirm,41016),"mark confirmed twice");
    owner.channel.ObserveFrameGap(0,1000);owner.channel.ObserveFrameGap(1000,1149);
    owner.channel.ObserveFrameGap(1050,1000);owner.channel.ObserveFrameGap(1010,4559);
    owner.channel.ObserveFrameGap(1010,4559);
    observer.channel.ObserveFrameGap(41000,41150);
    owner.Draw(4560);observer.Draw(41151);
    const auto local=owner.channel.Timing(),remote=observer.channel.Timing();
    const auto a=local.marks[0],b=remote.marks[0];
    Require(local.markCount==1&&remote.markCount==1&&a.tick==1000&&b.tick==41015&&a.serial==b.serial&&
            a.target==Runner&&b.target==Runner&&a.run==b.run&&a.encounter==b.encounter&&a.originBoot==b.originBoot&&
            a.originBoot==(host?owner.room.link.hostBoot:owner.room.link.joinBoot)&&
            a.originHost==host&&b.originHost==host&&a.local&&!b.local,"match each mark on its own PC clock");
    Require(local.gapCount==1&&local.gaps[0].from==1010&&local.gaps[0].to==4559&&remote.gapCount==1&&
            remote.gaps[0].to==41150,"zero, reversed, short and duplicate frame gaps are excluded");
    for(Id i=0;i<24;++i)owner.channel.ObserveFrameGap(5000+i*200,5150+i*200);
    owner.channel.Set({},10000);owner.channel.ObserveFrameGap(9800,10000);
    const auto saved=owner.channel.Timing();std::ostringstream json;saved.Write(json);
    Require(saved.gapCount==25&&saved.markCount==1&&json.str().find("[1010,4559]")==std::string::npos&&
            json.str().find("[9600,9750]")!=std::string::npos,"preserve a bounded history through disconnect");
}
template<class Sign> void Run(const Sign& sign){
    Exercise(true,sign);Exercise(false,sign);
    std::puts("PASS r252 accepted enemy marks and long frame gaps use comparable local clocks on both roles");
}
}
