#pragma once
#include "../src/player_hit_feedback_native.hpp"
#include "partner_melee_camera.hpp"

namespace r265_hit_screen_tests {
namespace sf=standalone::player_feedback::screen;
namespace pf=standalone::player_feedback;
namespace fx=r21_enemy_evaluation_fixture;
namespace cm=standalone::partner_melee_camera;
using Id=pf::Id;
using Owner=pf::Owner;
struct Command {
    partner_melee_camera_tests::Event fx;
    alignas(8) std::array<std::uint8_t,0xd0> hitDefinition{};
    std::array<sf::Op,104> code{};
    std::array<Id,5> constants{};
    unsigned work{},call{94};
    Id cue{};
    void Build(Id setting,bool attacker,bool alternate=false){
        cue=setting;const bool event=cue==sf::Spike||cue==sf::Struggle;
        work=event?12:6;auto& v=fx.vm;v.argc=work;v.pc=call+1;
        fx.function={reinterpret_cast<Id>(code.data()),reinterpret_cast<Id>(constants.data()),nr_runner::Sid("function"),
            12+4*(code.size()+constants.size()),nr_runner::Sid(event?"melee-event-script-func":"melee-hit-func"),
            0xdeadbeef1337f00dULL,0,static_cast<unsigned>(code.size())};
        constants={sf::Override,cue,0,0,0};
        auto op=[&](unsigned i,unsigned codeId,unsigned d,unsigned a,unsigned b=0){
            code[i]={static_cast<std::uint8_t>(codeId),static_cast<std::uint8_t>(d),
                static_cast<std::uint8_t>(a),static_cast<std::uint8_t>(b),0};
        };
        for(unsigned i=0;i<3;++i)op(i,67,i,49+i);
        op(call,28,work,work,9);op(call-19,21,work,0);op(call-18,74,work+1,1);
        if(!event){
            const unsigned at=call-(cue==sf::Punch?47:73)-(alternate?6:0);
            constants[2]=nr_runner::Sid("is-player?");op(at,21,6,2);op(at+1,67,7,2);op(at+2,67,49,7);op(at+3,28,6,6,1);
            // The native six-argument producer supplies the definition's hit callback.
            v.reg[0]=reinterpret_cast<Id>(hitDefinition.data());fx::Store(v.reg[0]+0xc0,v.fn);
        }else if(cue==sf::Spike&&!alternate){
            const unsigned at=call-25;constants[2]=nr_runner::Sid("melee-fact-set-time");constants[3]=nr_runner::Sid("hold-screen-effects-time");
            op(at,21,12,2);op(at+1,67,13,attacker?1:2);op(at+2,74,14,3);
        }else{
            const unsigned at=call-(cue==sf::Struggle?27:49);
            constants[2]=nr_runner::Sid("melee-fact-get-float");constants[3]=nr_runner::Sid("wait-time-screen-effects");
            op(at,21,13,2);op(at+1,67,14,2);op(at+2,74,15,3);
        }
        v.reg[work]=cm::mem::game+sf::Object;v.reg[49]=cue;
    }
};
inline Owner heard{},nested{},afterNested{};
inline unsigned calls{};
inline unsigned rendered{};
inline Id __fastcall Render(Id,float,float,float,std::uint16_t,std::uint8_t,std::uint8_t,std::uint32_t){
    ++rendered;return 97;
}
inline Command* reenter{};
inline bool recycle{};
inline bool Stock(void* object,const Id* args,unsigned count,Id* result,void* context,Id caller){
    ++calls;
    const auto root=cm::mem::game;
    const auto previous=fx::state->partner.gen;
    if(recycle)fx::Store(fx::state->partner.address+0x94,previous+1);
    heard=sf::Authored(root+sf::PushReturn,args[0]);
    if(auto* other=std::exchange(reenter,nullptr)){
        const auto outer=heard;auto& v=other->fx.vm;
        sf::Dispatch<&Stock>(object,&v.reg[49],count,&v.reg[other->work],context,caller+1);
        nested=heard;afterNested=sf::Authored(root+sf::PushReturn,args[0]);heard=outer;
    }
    const auto before=rendered;
    const auto drawn=pf::PostFrom(root+sf::PushReturn,args[0],1,.3f,.6f,0,0,0,2);
    if(recycle)fx::Store(fx::state->partner.address+0x94,previous);
    Check(heard==Owner::Partner?(drawn==0&&rendered==before):(drawn==97&&rendered==before+1),
        "physical damage runs the original screen push once and the copied role runs none");
    *result=1;return true;
}
inline Owner Issue(Command& c,Id caller=cm::CallFfReturn){
    auto& v=c.fx.vm;
    const auto obj=cm::mem::game+sf::Object;v.reg[c.work]=obj;v.reg[49]=c.cue;
    const auto n=calls;
    Check(sf::Dispatch<&Stock>(reinterpret_cast<void*>(obj),&v.reg[49],9,&v.reg[c.work],
        reinterpret_cast<void*>(obj),caller)&&calls>=n+1&&v.reg[c.work]==1,"original visual command executes and returns stock success");
    return heard;
}
struct StockBody {
    float event{};int viewerHp{};unsigned calls{};bool physical{};
};
inline StockBody body{};
inline bool ReadDamage(float& value){return cm::mem::Read(reinterpret_cast<Id>(&body.event),value);}
inline bool WriteDamage(float value){return cm::mem::Write(reinterpret_cast<Id>(&body.event),value);}
__declspec(noinline) inline std::uintptr_t HurtBody(){
    ++body.calls;
    if(body.physical)body.viewerHp-=static_cast<int>(body.event);
    return 91;
}
inline void BodyAndScreen(fx::State& actors,bool copied){
    const auto owner=copied?Owner::Partner:Owner::Physical;
    Command command;command.Build(sf::Struggle,false);
    command.fx.Pair(&actors.npc,copied?&actors.partner:&actors.host);
    body={14.f,100,0,!copied};pf::Amount amount{};
    const auto bodyResult=pf::PresentHit(amount,owner,nullptr,&ReadDamage,&WriteDamage,&HurtBody);
    const auto before=rendered;
    Check(Issue(command)==owner&&bodyResult==91&&body.calls==1&&body.event==14.f&&
        body.viewerHp==(copied?100:86)&&rendered-before==(copied?0u:1u),
        "stock body response executes before its separate personal screen command and the struck viewer retains full damage");
}
inline void Native(fx::State& actors){
    const auto was=sf::ready.exchange(true);Check(sf::active.Prepare(),"allocate scoped screen proof");
    const auto oldPost=pf::stockPost;pf::stockPost=&Render;
    const auto base=cm::mem::game;const auto previous=fx::world::channel.Raw();
    Check(VirtualAlloc(reinterpret_cast<void*>((base+sf::Object)&~Id{4095}),4096,MEM_COMMIT,PAGE_READWRITE)!=nullptr,
        "commit the real override-render-settings object page in the fixture");
    fx::Store(base+sf::Object+8,base+sf::Primitive);
    const bool oldPractice=native_join::practiceProfile.exchange(false);
    for(const bool hosting:{false,true}){
        const Id now=GetTickCount64();nr_enemy::Link link{41,82,2,1,now,true,hosting,true};fx::world::channel.LinkState(link);
        nr_enemy::Packet offer{nr_enemy::Kind::Offer,!hosting,41,82,hosting?2u:1u,2,1};offer.capabilities=nr_enemy::CapAuthority;
        Check(fx::world::channel.Receive(offer,now),"peer is authenticated for this encounter");
        const auto before=rendered;
        Check(pf::Post(sf::Struggle,1,.3f,.6f,0,0,0,2)==97&&rendered==before+1,
            "predecessor passes unscoped non-local flash when seat and canonical handles are distinct");
        BodyAndScreen(actors,false);BodyAndScreen(actors,true);
        for(const Id setting:{sf::Punch,sf::PunchNoDof,sf::Struggle,sf::Spike}){
            for(const bool alternate:{false,true})for(const bool copied:{false,true}){
                const bool attacker=setting==sf::Spike&&!alternate;
                auto* player=copied?&actors.partner:&actors.host;
                Command c;c.Build(setting,attacker,alternate);c.fx.Pair(attacker?player:&actors.npc,attacker?&actors.npc:player);
                Check(Issue(c)==(copied?Owner::Partner:Owner::Physical),"only the damaged role owns the screen filter");
                Check(Issue(c,cm::CallFfReturn+1)==Owner::Unknown,"unknown VM entry retains prior behavior");
            }
        }
        Command outer,inner;outer.Build(sf::Struggle,false);inner.Build(sf::Struggle,false);
        for(const bool copied:{false,true}){
            outer.fx.Pair(&actors.npc,copied?&actors.partner:&actors.host);inner.fx.Pair(&actors.npc,copied?&actors.host:&actors.partner);
            reenter=&inner;nested=afterNested=Owner::Unknown;
            const auto owner=Issue(outer);Check(nested==Owner::Unknown&&afterNested==owner&&owner==(copied?Owner::Partner:Owner::Physical),
                "nested unrecognized override cannot borrow the outer recipient");
        }
        outer.fx.Pair(&actors.npc,&actors.partner);recycle=true;
        Check(Issue(outer)==Owner::Unknown,"replaced seat generation cannot issue the former player's post");
        recycle=false;outer.code[outer.call-18].arg=3;Check(Issue(outer)==Owner::Unknown,"changed authored cue keeps stock handling");
        outer.code[outer.call-18].arg=1;outer.fx.handles[1].generation++;
        fx::Store(outer.fx.vm.reg[10]+0x1108,outer.fx.handles);
        Check(Issue(outer)==Owner::Unknown,"unmatched action participant cannot retarget the observer");
        outer.fx.Pair(&actors.npc,&actors.partner);
        auto stale=link;stale.at-=nr_enemy::LinkFreshMs+1;fx::world::channel.LinkState(stale);
        Check(Issue(outer)==Owner::Unknown,"expired encounter falls through to the original filter");
    }
    native_join::practiceProfile=oldPractice;fx::world::channel.LinkState(previous);
    sf::ready=was;pf::stockPost=oldPost;
}
inline void Run(){
    fx::NativeBoundary(&Native);
    std::puts("PASS r265 only the struck player owns the authored melee screen effects through live hit and struggle roles");
}
}
