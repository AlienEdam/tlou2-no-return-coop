#pragma once
#include "clicker_performer_pose.hpp"
#include "finisher_victim_ticket.hpp"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
namespace standalone::finisher_victim {
using Id=std::uint64_t;
enum class Release { Keep, End, Lease, Body, Physical, Asset, Count };
inline constexpr const char* names[]{"held","signed player END","signed lease lost","body or rig changed","physical takeover","clip unavailable"};
struct Clock {
    Id since{},deadline{},episode{},wire{};
    float phase{},seconds{};
    float At(Id now)const{return std::clamp(phase+static_cast<float>(now-since)*.001f/seconds,0.f,1.f);}
    clicker_pose::Demand Demand(Id clip,Id scope,Id now)const{
        return {clicker_pose::Role::Finisher,clip,since,At(now),seconds,scope,episode,wire,true};
    }
    Release Check(Id now,bool sameLease,bool sameBody,bool physical,bool ended)const{
        if(ended)return Release::End;
        if(!sameBody)return Release::Body;
        if(physical)return Release::Physical;
        if(!sameLease||now<since||now>deadline)return Release::Lease;
        return Release::Keep;
    }
};
}
