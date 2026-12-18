// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "../src/solo_rescue_native.hpp"

namespace solo_rescue_tests {
namespace pd=standalone::player_dodge;
namespace mem=native_join::native;
using W=s::Id;
using Handle=mem::Handle;
inline void* expected{};
inline W returned{};
inline unsigned calls{},paired{},observations{};
inline W __fastcall Original(void* args){
    Check(args==expected&&GetLastError()==431,"solo constructor arguments and incoming error");
    ++calls;SetLastError(743);return returned;
}
inline void Dispatch(){
    namespace getter=standalone::melee_getter;
    namespace world=standalone::enemies;
    namespace trace=standalone::human_melee_trace;
    const auto address=[](auto& value){return reinterpret_cast<W>(&value);};
    const auto put=[](W at,auto v){std::memcpy(reinterpret_cast<void*>(at),&v,sizeof v);};
    std::array<Handle,2> seats{};
    const auto image=std::exchange(mem::game,address(seats)-0x41227b0);
    const auto practice=native_join::practiceProfile.exchange(false);
    const auto allowed=native_join::shared.actorAllowed.exchange(false);
    const auto active=world::worldActive.exchange(false);
    const auto stock=std::exchange(pd::original,&Original);
    const auto contest=std::exchange(trace::actionBirth,+[](void*,W){++paired;SetLastError(1);});
    const auto observer=std::exchange(pd::soloBirth,+[](void* args,W result){
        ++observations;s::Birth(args,result);SetLastError(2);
    });
    calls=paired=observations=0;
    std::array<std::array<W,0x3200/8>,3> bodies{};
    std::array<std::array<W,2>,7> slots{};
    std::array<std::array<W,64>,3> controllers{},roots{},agents{},data{};
    std::array<W,0xf00/8> table{};
    std::array<W,32> npc{},resource{};
    std::array<Handle,3> actors{};
    for(unsigned i=0;i<3;++i){
        const W b=address(bodies[i]),c=address(controllers[i]),root=address(roots[i]);
        slots[i][1]=b;actors[i]={address(slots[i]),31+i};
        put(b+0x80,actors[i].slot);put(b+0x94,31+i);put(b+0xc0,W{11}+i);
        put(b+0x1c0,root);put(root+0x28,address(resource));
        put(root+0x40,standalone::animation::Matrix{1,0,0,0,0,1,0,0,0,0,1,0,
            i==0?3.f:i==1?2.f:0.f,0,i==0?4.f:0.f,1});
        if(!i){
            seats[0]=actors[i];put(b,mem::game+standalone::tw_player_locator::PlayerVtable);
            put(b+0x3108,c);put(c,mem::game+standalone::tw_player_paired::ControllerTable);put(c+0x118,b);
        }else{
            put(b,address(table));put(address(table)+getter::Slot,mem::game+getter::NpcGetter);
            put(b+0x1bc8,address(agents[i]));agents[i][1]=address(data[i]);data[i][5]=c;
            put(c,address(npc));put(address(npc)+0xe8,mem::game+getter::NpcControllerAction);
        }
    }
    const auto [player,enemy,helper]=actors;
    const W physical=address(controllers[0])+0x130,grabber=address(controllers[1])+0x18,buddy=address(controllers[2])+0x18;
    std::array<std::array<W,0x1200/8>,4> actions{};
    std::array<std::array<W,32>,4> definitions{};
    std::array<std::array<W,6>,8> clips{};
    struct Descriptor {W definition;std::array<Handle,4> roles;};
    const auto commit=[&](unsigned index,W name,Handle first,Handle second,W clip,W other,bool fail=false){
        const W a=address(actions[index]),def=address(definitions[index]);
        const Handle h{address(slots[index+3]),70+index};
        slots[index+3][1]=a;
        Descriptor args{def,{first,second}};
        put(a+0x94,h.generation);put(a+0xe90,def);put(a+0xe98,address(resource));put(a+0xea0,W{1});
        put(a+0x1108,args.roles);put(def,name);put(def+8,index?s::Bank:0);
        clips[index*2][4]=clip;clips[index*2+1][4]=other;
        put(def+0x68,address(clips[index*2]));put(def+0x70,address(clips[index*2+1]));
        const auto before=calls;expected=&args;returned=fail?0:a;
        SetLastError(431);
        const auto result=pd::CommitImplementation(&args);
        Check(GetLastError()==743&&result==returned&&calls==before+1,"one unchanged constructor return and error");
        return h;
    };
    const auto hold=nr_runner::Sid("npc-infected-standing-struggle");
    const auto prior=s::count;
    native_join::practiceProfile=true;commit(0,hold,enemy,player,40,41);
    native_join::practiceProfile=false;world::worldActive=true;commit(0,hold,enemy,player,40,41);
    world::worldActive=false;commit(0,hold,enemy,player,40,41,true);
    Check(!observations&&paired==1&&s::count==prior,"only paired construction runs the contest callback");
    for(const auto& move:standalone::grapple_rescue::Moves){
        const auto held=commit(0,hold,enemy,player,40,41);
        put(physical,held);put(grabber,held);
        auto& g=s::Current();
        Check(g.Active()&&g.held.player.actor==11&&g.held.enemy.actor==12,"physical stock hold");
        commit(1,move.entry,helper,enemy,move.intro,0,true);
        Check(!g.start,"failed construction leaves the helper absent");
        put(buddy,commit(1,move.entry,helper,enemy,move.intro,0));
        put(physical,commit(2,move.victim,player,enemy,move.clips[1],0));
        const auto sync=commit(3,move.sync,helper,enemy,move.clips[0],move.clips[2]);
        put(grabber,sync);put(buddy,sync);
        Check(g.start&&g.start<=g.saved&&g.saved<=g.sync&&g.entry.helper.actor==13&&
              g.entry.helperMove.action==move.entry&&g.entry.helperMove.clip==move.intro&&
              g.entry.enemyMove.clip==40&&g.entry.playerMove.clip==41&&
              g.victim.playerMove.action==move.victim&&g.victim.playerMove.clip==move.clips[1]&&
              g.pair.helperMove.action==move.sync&&g.pair.helperMove.clip==move.clips[0]&&
              g.pair.enemyMove.action==move.sync&&g.pair.enemyMove.clip==move.clips[2],"three separate stock stages and role clips");
        put(physical,Handle{});s::Frame(g.sync+100);s::Frame(g.sync+220);
        std::ostringstream row;s::Row(row,g);
        Check(g.release==g.sync+100&&row.str().find("\"startToReleaseMs\":"+std::to_string(g.release-g.start))!=std::string::npos&&
              row.str().find("\"metres\":2,\"degrees\":90")!=std::string::npos&&
              row.str().find("\"metres\":5,\"degrees\":36.8699")!=std::string::npos,"both start bearings and confirmed release");
    }
    commit(0,hold,enemy,player,40,41);
    commit(0,nr_runner::Sid("npc-infected-standing-struggle-success-ellie"),enemy,player,42,43);
    auto& g=s::Current();
    Check(g.escape&&!g.start&&s::count==prior+7&&paired==1&&observations==26,"self escape without a helper");
    const auto tick=g.escape+1;
    s::Frame(tick);s::Frame(tick+120);
    Check(g.release==tick,"self release");
    const auto camera=std::exchange(s::camera::soloSample,&s::NativeCamera);
    s::camera::Sample sample{};sample.event="input";sample.target=address(bodies[0]);
    sample.tick=tick+130;sample.seat=player.slot;sample.life=player.generation;
    s::camera::history.Begin({871,951,43,true},tick);
    s::camera::Publish(871,sample);
    const auto total=s::camera::solo.Read().total;
    Check(s::camera::history.Read().rows.back().owner==0&&s::camera::solo.Read().rows.back().owner==1,
          "physical input ownership belongs only to the solo copy");
    standalone::speech::Record line{};line.tick=sample.tick;line.key.request=999;line.event="stock script";
    s::NativeSpeech(line);world::worldActive=true;
    s::camera::Publish(871,sample);++sample.life;s::camera::Publish(871,sample);
    ++line.key.request;s::NativeSpeech(line);--line.key.request;line.event="VOX end";s::NativeSpeech(line);
    s::Frame(sample.tick);world::worldActive=false;--sample.life;s::camera::Publish(871,sample);
    ++line.key.request;line.event="stock script";s::NativeSpeech(line);
    Check(s::camera::solo.Read().total==total&&s::camera::history.Read().rows.back().owner==0&&
          g.lineCount==1&&g.lines[0].end==line.tick,"route change ends the solo tail except for attached ends");
    s::camera::history.Stop(sample.tick,"done");s::camera::soloSample=camera;
    pd::original=stock;pd::soloBirth=observer;trace::actionBirth=contest;
    world::worldActive=active;native_join::practiceProfile=practice;native_join::shared.actorAllowed=allowed;mem::game=image;
    std::puts("PASS r614 solo stock dispatch, six companion saves, paired isolation, self escape and route handback");
}
}
