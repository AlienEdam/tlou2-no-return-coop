// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "../src/tw_player_trace.hpp"
#include "../src/player_pose_math.hpp"
#include <deque>
#include <filesystem>
#include <fstream>
#include <memory>

namespace tw_duplex_tests {
namespace movement=standalone::tw_movement;
namespace trace=standalone::tw_trace;
using Pose=movement::Locator;
constexpr std::uint64_t FixtureSession=51;
constexpr std::uint32_t PeerLifeStart=1;
struct Packet {std::uint32_t seq{};double sent{};Pose body{};};
struct Endpoint {
    explicit Endpoint(bool host):scope{9007199254741429ULL,9007199254741443ULL,100,122,host?8001u:9002u,7,host?13u:31u},
        frameMs(host?1000./60.:1000./82.),localHost(host){tape.StartSession(scope.hostBoot,scope.guestBoot,host);}
    trace::Scope scope;
    double frameMs{},now=10000.;
    bool localHost{};
    std::uint32_t seq{};
    movement::Timeline timeline;
    trace::Recorder tape;
    std::deque<Packet> inbound;
    Pose lastRemote{},lastOwner{};
    Pose OwnPose()const{
        const double t=(now-10000.)/1000.;
        const double halfYaw=t*(localHost?.33:-.51);
        return {{static_cast<float>((localHost?9.:-3.)+.85*t),1.f,static_cast<float>((localHost?4.:17.)+.3*std::sin(t))},
                {0.f,static_cast<float>(std::sin(halfYaw)),0.f,static_cast<float>(std::cos(halfYaw))}};
    }
    static Pose Skin(const Pose& body,bool host){
        const auto delta=standalone::player_math::Rotate(body.rotation,{host?.15f:-.18f,host?.9f:.63f,.12f,1.f});
        auto shown=body;
        for(unsigned i=0;i<3;++i)shown.position[i]+=delta[i];
        return shown;
    }
    void Attach(bool owner,const Pose& body,bool rigHost){
        const auto entry=tape.Attachment(owner,1);
        const auto token=tape.ObservePost(entry);
        const auto skin=Skin(body,rigHost);
        tape.Post(token,&body,&skin);
    }
    void Frame(Endpoint& peer){
        ++seq;
        tape.BeginTick(1,seq);
        if(const auto prev=tape.Previous(1,seq)){
            const auto skin=Skin(lastRemote,peer.localHost);
            tape.Next(prev,{FixtureSession,peer.scope.stream,PeerLifeStart},&lastRemote,&skin);
        }
        if(const auto prev=tape.PreviousOwner(1,seq)){
            const auto skin=Skin(lastOwner,localHost);
            tape.Next(prev,{FixtureSession,scope.stream,0},&lastOwner,&skin);
        }
        while(!inbound.empty()&&inbound.front().sent+3.<=now){
            const auto p=inbound.front();inbound.pop_front();
            timeline.State(p.seq,p.body,nullptr,now);
            timeline.Animation(p.seq,static_cast<std::uint32_t>(p.sent),now+.001);
        }
        const auto body=OwnPose();lastOwner=body;
        tape.Owner(scope,1,seq,seq,true,body,FixtureSession);
        peer.inbound.push_back({seq,now,body});
        movement::Display draw;
        if(timeline.Draw(now+.01,3.,draw,frameMs)&&draw.locatorValid){
            tape.BeforeSet(1);lastRemote=draw.locator;
            tape.Receiver(peer.scope,1,seq,draw,&lastRemote,draw.sourceInterpolated,true,FixtureSession,PeerLifeStart);
            Attach(false,lastRemote,peer.localHost);
        }
        Attach(true,body,localHost);
        now+=frameMs;
    }
    void Save(const std::filesystem::path& path)const{
        std::ofstream out(path);out<<tape.Json();out.close();
        if(!out)throw std::runtime_error("cannot persist the duplex transform fixture");
    }
};
inline void TracePair(const std::filesystem::path& build){
    auto host=std::make_unique<Endpoint>(true);
    auto guest=std::make_unique<Endpoint>(false);
    while((std::min)(host->now,guest->now)<21000.){
        if(host->now<=guest->now)host->Frame(*guest);else guest->Frame(*host);
    }
    host->Save(build/"tw-duplex-host.json");guest->Save(build/"tw-duplex-guest.json");
}
}
