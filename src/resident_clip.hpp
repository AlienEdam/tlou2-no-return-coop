// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "coop_revive_performers.hpp"

namespace standalone::coop_revive_play::performers {
struct ClipCheck {
    Id art{},found{};
    unsigned bodyHierarchy{},clipHierarchy{};
    std::uint16_t frames{};
    float fps{},seconds{};
    const char* why{""};
    Id controller{},skeleton{},data{};
    bool complete{};
};
template<class Read,class Lookup>
inline ClipCheck InspectClip(bool ready,Id body,Id name,Read read,Lookup lookup){
    Id controller{},instance{},skeleton{},hierarchy{},data{};
    ClipCheck c{};
    const auto fail=[&](const char* why){c.why=why;return c;};
    if(!ready)return fail("lookup not verified");
    if(!body)return fail("invalid body");
    if(!name)return fail("invalid name");
    if(!read(body+0x1b8,controller))return fail("read controller");
    if(!controller)return fail("invalid controller");
    if(!read(body+0x1c0,instance))return fail("read instance");
    if(!instance)return fail("invalid instance");
    if(!read(instance+0x28,skeleton))return fail("read skeleton");
    if(!skeleton)return fail("invalid skeleton");
    if(!read(skeleton+0x50,hierarchy))return fail("read hierarchy");
    if(!hierarchy)return fail("invalid hierarchy");
    if(!read(hierarchy+4,c.bodyHierarchy))return fail("read body hierarchy");
    if(!c.bodyHierarchy)return fail("invalid body hierarchy");
    c.controller=controller;c.skeleton=skeleton;
    c.art=lookup(controller,name,&c.why);
    if(!c.art)return fail(*c.why?c.why:"lookup empty");
    if(!read(c.art+0x18,c.found))return fail("read resident name");
    if(!read(c.art+0x38,data))return fail("read clip data");
    if(!data)return fail("invalid clip data");
    if(!read(data+4,c.clipHierarchy))return fail("read clip hierarchy");
    if(!read(data+0x22,c.frames))return fail("read frames");
    if(!read(data+0x1c,c.fps))return fail("read rate");
    c.data=data;c.complete=true;
    c.seconds=Qualified(name,c.found,c.bodyHierarchy,c.clipHierarchy,c.frames,c.fps);
    if(name!=c.found)return fail("invalid clip match");
    if(c.bodyHierarchy!=c.clipHierarchy)return fail("invalid hierarchy match");
    if(c.frames<2)return fail("invalid frames");
    if(!std::isfinite(c.fps)||c.fps<12.f||c.fps>120.f)return fail("invalid rate");
    return c;
}
}
