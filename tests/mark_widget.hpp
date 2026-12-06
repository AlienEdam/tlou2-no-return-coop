#pragma once
#include "../src/enemy_ping_marker.hpp"
#include "../src/enemy_ping_widget.hpp"
#include <cstdio>
#include <stdexcept>

namespace r252_mark_widget_tests {
namespace ping=standalone::enemy_ping;
namespace hud=standalone::enemy_ping_widget;
inline void Check(bool v,const char* m){if(!v)throw std::runtime_error(m);}
struct Actor{std::uint64_t id{};unsigned generation{};};
inline void Run(){
    std::array<hud::Id,48> record;record.fill(UINT64_MAX);
    const auto outside=record[0x108/8];
    hud::LabelOnly(record.data());
    const auto* data=reinterpret_cast<const unsigned char*>(record.data());
    std::array<float,4> offset{};std::memcpy(offset.data(),data+0x110,sizeof(offset));
    Check(record[0x10/8]&&!*reinterpret_cast<const char*>(record[0x10/8])&&
        !record[0x90/8]&&!record[0x130/8]&&!data[0x139]&&!data[0x13a]&&!data[0x13b],
        "enemy marker inherited an interaction glyph, secondary text or progress ring");
    Check(record[0x108/8]==outside&&offset==std::array<float,4>{0,.30f,0,0},"head offset and neighboring stock record fields");
    std::array<hud::Key,3> keyed{{{101,hud::Joint,hud::EnemyWidgetKey},{202,hud::Joint,hud::EnemyWidgetKey},{101,hud::Joint,0}}};
    Check(keyed[0]!=keyed[1]&&keyed[0]!=keyed[2]&&keyed[1]!=keyed[2]&&
          hud::OwnsKey(keyed[2],101)&&!hud::OwnsKey(keyed[0],101)&&!hud::OwnsKey(keyed[2],202),"separate enemy, ordinary and revive widget identities");
    for(bool host:{false,true}){
        ping::MarkerAnchors<Actor> slots;
        const std::uint64_t firstId=host?100:401,secondId=host?200:501;
        const ping::Visual first{{0xb0,1},{ping::Availability::Live,firstId,9,1},11,true};
        auto second=first;second.target.occurrence=2;second.body.id=secondId;second.body.slot=7;second.serial=12;
        unsigned binds{},draws{},gen=70;bool exists=true;
        const auto paint=[&](const ping::Visual& m,unsigned age,std::uint64_t now){
            return slots.Present(m,now,age,[&](std::uint64_t sid){
                ++binds;return std::pair{Actor{sid,gen},static_cast<std::uintptr_t>(sid+0x9000)};
            },[&](Actor a,std::uintptr_t b){return exists&&a.generation==gen&&b==a.id+0x9000;},
            [&](Actor a,float opacity){
                ++draws;return a.id==m.body.id&&opacity==ping::Opacity(age);
            });
        };
        Check(paint(first,1,100)&&paint(second,0,100)&&binds==2,"both current local actors bound once");
        Check(paint(first,120,219)&&paint(second,ping::LifetimeMs-500,ping::LifetimeMs-400)&&binds==2,"concurrent marks reused native bodies through fade");
        ++gen;Check(!paint(first,130,229)&&binds==2,"recycled actor inherited live mark");
        auto stale=first;stale.body.state=ping::Availability::Terminal;
        Check(!paint(stale,200,299)&&!paint(first,ping::LifetimeMs,6100),"terminal or expired mark requested draw");
        slots.Clear();Check(paint(first,0,8100)&&binds==3,"room/seat change didn't resolve fresh actor");
        exists=false;Check(!paint(first,42,8142)&&draws==5,"missing current actor drove marker");
        exists=true;slots.Clear();auto overlapping=first;overlapping.youngestAge=30;
        Check(paint(overlapping,ping::LifetimeMs-100,10000),"overlapping lease begins on the known actor");
        ++gen;Check(!paint(overlapping,200,10300),"older fade crossing transferred a younger active mark to a replacement");
        ping::VisibleChildren<unsigned> children;std::vector<unsigned> hidden;
        const auto hide=[&](unsigned child){hidden.push_back(child);};
        children.Keep(1,18,hide);children.Keep(7,33,hide);children.Finish(hide);
        children.Keep(7,33,hide);children.Finish(hide);
        Check(hidden==std::vector<unsigned>{18}&&children.Any(),"death/expiry retires exactly one child while the other stays");
        children.Keep(3,33,hide);children.Finish(hide);
        Check(hidden.size()==1,"moving a current child to a new roster slot hid the live mark");
        children.Finish(hide,true);children.Finish(hide);
        Check(!children.Any()&&hidden==std::vector<unsigned>({18,33}),"scope cleanup and empty frames must not repeat a retirement");
        children.Keep(7,33,hide);children.Finish(hide);
        Check(children.Any()&&hidden.size()==2,"expired actor can be marked again");
    }
    std::puts("PASS r252 enemy marks use distinct actor-anchored HUD widgets without actor highlights");
}
}
