#pragma once
#include "../src/tw_player_state.hpp"
#include "../src/tw_player_weapon.hpp"
#include <iostream>
#include <stdexcept>

void OpenPuppetGripGate(std::uintptr_t,int);
int EmitWeaponIkFeather(std::uint32_t*,std::uint32_t,float);
namespace r259_anim_tests {
namespace player=standalone::r97_players;
namespace head=standalone::partner_head;
namespace wire=standalone::tw_state;
using Q=standalone::tw_movement::Q4;
inline void Need(bool ok,const char* reason){if(!ok)throw std::runtime_error(reason);}
template<class T> std::uintptr_t Addr(T& a){return reinterpret_cast<std::uintptr_t>(&a);}
template<class T> void Store(std::uintptr_t p,const T& v){std::memcpy(reinterpret_cast<void*>(p),&v,sizeof v);}
template<class T> T Load(std::uintptr_t p){T v{};std::memcpy(&v,reinterpret_cast<const void*>(p),sizeof v);return v;}
inline Q Turn(float degree){
    const auto half=degree*.008726646259971648f;
    return {0,std::sin(half),0,std::cos(half)};
}
struct Rig {
    alignas(16) std::array<std::uint8_t,0x5500> actor{};
    alignas(16) std::array<std::uint8_t,0x420> fg{},ac{},art{},hier{};
    alignas(16) std::array<std::uint8_t,48*20> rows{};
    std::array<std::array<std::uint64_t,2>,20> names{};
    std::array<std::uintptr_t,180> vtable{};
    std::array<std::uintptr_t,24> modifierTable{},container{};
    alignas(16) std::array<std::uint8_t,0x100> modifier{};
    static std::uintptr_t __fastcall Modifiers(std::uintptr_t who){return Load<std::uintptr_t>(who+0x300);}
    Rig(std::uint32_t generation,std::uint32_t skeleton,std::uint32_t hierarchy,std::uintptr_t base){
        using native_join::menu::Sid;
        Store(Addr(actor),Addr(vtable));Store(Addr(actor)+0x94,generation);Store(Addr(actor)+0x180,std::uint64_t{123+generation});
        Store(Addr(actor)+0x1b8,Addr(ac));Store(Addr(actor)+0x1c0,Addr(fg));Store(Addr(actor)+0x300,Addr(container));
        Store(Addr(fg)+0xe0,Addr(rows));Store(Addr(fg)+0x28,Addr(art));Store(Addr(fg)+0xd8,Addr(hier));
        Store(Addr(art)+0x34,skeleton);Store(Addr(art)+0x50,Addr(hier));Store(Addr(art)+0x68,Addr(names));
        Store(Addr(art)+0x44,std::uint32_t{20});Store(Addr(hier)+4,hierarchy);Store(Addr(hier)+0x10,std::uint16_t{20});
        const std::array ids={Sid("root"),Sid("spinea"),Sid("spineb"),Sid("spinec"),Sid("spined"),Sid("neck"),
            Sid("heada"),Sid("headb"),Sid("l_eyeball"),Sid("r_eyeball")};
        for(unsigned i=0;i<ids.size();++i)names[i][0]=ids[i];
        if(skeleton==0x9a018a16u){
            names[5][0]=Sid("l_strapdoffset_helper");names[6][0]=Sid("r_strapdoffset_helper");
            names[7][0]=Sid("neck");names[8][0]=Sid("heada");names[9][0]=Sid("headb");
            names[10][0]=Sid("l_eyeball");names[11][0]=Sid("r_eyeball");
        }
        for(unsigned i=0;i<20;++i)Set(i,Turn(0));
        vtable[0x540/8]=reinterpret_cast<std::uintptr_t>(&Modifiers);container[2]=Addr(modifier);
        Store(Addr(modifier),Addr(modifierTable));modifierTable[0x98/8]=base+0x6ab1a0;
    }
    void Set(unsigned i,const Q& q){Store(Addr(rows)+i*48+16,q);}
    Q Get(unsigned i){return Load<Q>(Addr(rows)+i*48+16);}
};
inline void UnresolvedDraw(){
    namespace mem=native_join::native;
    namespace weapon=standalone::tw_player_weapon;
    using native_join::menu::Sid;
    struct Restore {std::uintptr_t saved=mem::game;~Restore(){mem::game=saved;}} restore;
    // Back only the real seat table and weapon type-index slots the reader
    // consumes. An unresolved prop must return before any retail call.
    std::vector<std::uint8_t> image(0x4194b68-0x41227b0+8);
    mem::game=reinterpret_cast<std::uintptr_t>(image.data())-0x41227b0;
    alignas(16) std::array<std::uint8_t,0x3000> partner{};
    alignas(16) std::array<std::uint8_t,0xc0> component{};
    alignas(16) std::array<std::uint8_t,0x850> previous{};
    std::array<std::uintptr_t,8> typeTable{};
    std::array<std::uintptr_t,2> actorSlot{0,Addr(partner)},weaponSlot{0,Addr(previous)};
    const mem::Handle seat{Addr(actorSlot),20};
    Store(mem::game+0x41227b0+16,seat);Store(Addr(partner)+0x94,20u);
    Store(Addr(partner)+0x2f60,Addr(component));Store(Addr(component)+0x68,Addr(partner));
    Store(Addr(previous)+0x94,30u);Store(Addr(previous)+0x80,Addr(weaponSlot));Store(Addr(previous)+0x40,Addr(typeTable));
    Store(Addr(typeTable)+0x28,std::uint64_t{1});Store(Addr(previous)+0x840,Sid("rifle-vepr"));
    standalone::tw_player_inputs::Flags flags{};flags[11]=159;
    for(unsigned stage=0;stage<3;++stage){
        if(stage==1){Store(Addr(component)+0x90,Addr(weaponSlot));Store(Addr(component)+0x98,30u);component[0xb0]=1;}
        if(stage==2){component[0xb0]=0;Store(Addr(component)+0x70,Addr(weaponSlot));Store(Addr(component)+0x78,30u);}
        const auto actual=weapon::Selected(seat,Addr(partner));
        Need(actual.valid&&(stage==0?!actual.object&&!actual.switching:stage==1?actual.switching:actual.id==Sid("rifle-vepr")),
             "public sidearm fixture reached empty, switching and previous selected item");
        for(const bool aim:{false,true}){
            flags[0]=aim?1:0;weapon::ArmPose arm{true,false};
            const bool held=weapon::ApplyIf(seat,Addr(partner),Sid("pistol-revolver-joel-player"),false,[]{return true;},&flags,&arm);
            std::array<std::uint32_t,32> command{};
            Need(!held&&!arm.support&&!EmitWeaponIkFeather(command.data(),0,arm.Feather(flags[11]*(1.f/255.f))),
                 "a missing, switching or differently owned prop cannot emit either arm solver");
        }
    }
}
inline void Run(){
    UnresolvedDraw();
    using native_join::menu::Sid;
    constexpr std::uintptr_t base=0x140000000;
    player::ResetFrames();player::BindFrameSeats(nullptr);player::InstallFrames(base);player::FrameStart();
    join_flow::Bytes32 key{};key[1]=73;
    for(unsigned layout=0;layout<3;++layout){
        const bool guest=layout==1;
        const auto space=guest?0x9a018a16u:layout?0xaa644c88u:0xc2770ea0u;
        const auto hierarchy=guest?0x1fc2728fu:layout?0x5abe1b4cu:0x9c0d14d8u;
        const unsigned neck=guest?7:5,headA=neck+1,headB=neck+2,eye=neck+3;
        Rig owner(10,space,hierarchy,base),observer(20,space,hierarchy,base);
        wire::Frame f;f.ownerAlive=true;f.spineValid=true;
        player::OwnerSpine(Addr(owner.actor),f.spine.data());
        wire::PingClock capability;
        const std::array<std::uint8_t,8> ping{};
        wire::Header h{};join_flow::Span body;
        capability.ObserveHeader({wire::Kind::Pong});
        Need(!capability.HeadSupported(),"an old clock response keeps the original packet");
        const auto clock=wire::Wrap(wire::ClockHeader(wire::Kind::Ping),guest,key,ping);
        Need(wire::Open(clock,!guest,key,h,body),"capability ping must authenticate");
        capability.ObserveHeader(h);
        for(unsigned i=0;i<16;++i){
            const auto expected=Turn(4.f+static_cast<float>(i)),second=Turn(3.f);
            if(guest){owner.Set(5,Turn(71));observer.Set(5,Turn(-46));}
            owner.Set(neck,Turn(16));owner.Set(headA,expected);owner.Set(headB,second);player::OwnerPostFrame(Addr(owner.actor));
            owner.Set(headA,Turn(49)); // a later owner job is still evaluating
            Need(player::SolvedHead(Addr(owner.actor),f.head,f.spine.data())&&f.head.rotation[1]==expected,"completed owner sample");
            const auto legacy=wire::Encode(f);
            const auto bytes=wire::Encode(f,capability.HeadSupported());
            Need(legacy.size()==wire::StateBytes&&bytes.size()==legacy.size()+40&&bytes.size()+wire::HeaderBytes+wire::TagBytes<1200,
                "base and extended state packet sizes");
            const auto packet=wire::Wrap({wire::Kind::State,{{12,13,2},14,4},i+1,100+i},guest,key,bytes);
            wire::Frame received;
            Need(wire::Open(packet,!guest,key,h,body)&&wire::Decode(body,received),"receive extended head state");
            auto altered=packet;altered[wire::HeaderBytes+wire::StateBytes+9]^=1;
            Need(!wire::Open(altered,!guest,key,h,body),"unsigned head change rejected");
            auto legacyFrame=received;
            Need(wire::Decode(legacy,legacyFrame)&&!head::Valid(legacyFrame.head),"legacy movement remains readable without head");
            if(guest)Need(Load<Q>(Addr(legacyFrame.spine)+64)==Turn(71)&&Load<Q>(Addr(received.spine)+64)==Turn(16),
                             "legacy fifth row preserved on its wire; negotiated slot carries true neck");
            if(guest&&i==1){
                auto unsolvedStrap=f;unsolvedStrap.spineValid=false;std::fill(unsolvedStrap.spine.begin()+16,unsolvedStrap.spine.end(),0.f);
                wire::Frame clean;
                Need(wire::Decode(wire::Encode(unsolvedStrap,true),clean)&&clean.spineValid&&clean.head.rotation[0]==Turn(16)&&
                     wire::Encode(unsolvedStrap).size()==wire::StateBytes,"an unsolved strap cannot disable the negotiated neck");
            }
            observer.Set(headA,Turn(4.f+static_cast<float>(i)+(i%2?14.f:-14.f)));observer.Set(headB,Turn(-8));
            observer.Set(eye,Turn(9));observer.Set(12,Turn(6));
            player::ApplyFrame(Addr(observer.actor),received.spine.data(),.63f,&received.head);
            player::PostFrame(Addr(observer.actor));
            Need(observer.Get(neck)==Turn(16)&&observer.Get(headA)==expected&&observer.Get(headB)==second&&owner.Get(headA)==Turn(49)&&
                 observer.Get(eye)==Turn(9)&&observer.Get(12)==Turn(6)&&(!guest||observer.Get(5)==Turn(-46)),
                 "named neck and head corrected with strap, eye and body rows preserved");
        }
        head::Pose missing{};observer.Set(headA,Turn(42));
        player::ApplyFrame(Addr(observer.actor),f.spine.data(),.5f,&missing);player::PostFrame(Addr(observer.actor));
        Need(observer.Get(headA)==Turn(19),"one missing display sample holds the last complete head without resetting the clock");
        auto bad=f.head;bad.hierarchy^=1;observer.Set(headA,Turn(15));
        player::ApplyFrame(Addr(observer.actor),f.spine.data(),.5f,&bad);player::PostFrame(Addr(observer.actor));
        Need(observer.Get(headA)==Turn(15),"refuse cross-hierarchy head");
        bad=f.head;bad.skeleton^=1;player::ApplyFrame(Addr(observer.actor),f.spine.data(),.5f,&bad);player::PostFrame(Addr(observer.actor));
        Need(observer.Get(headA)==Turn(15),"refuse cross-skeleton head");
        observer.names[headA][0]=Sid("l_eyeball");player::ApplyFrame(Addr(observer.actor),f.spine.data(),.5f,&f.head);player::PostFrame(Addr(observer.actor));
        Need(observer.Get(headA)==Turn(15),"a relocated joint must never receive a head rotation");
        observer.names[headA][0]=Sid("heada");auto next=f.head;next.rotation[1]=Turn(35);
        auto mid=head::At(f.head,next,.5f);
        Need(standalone::tw_movement::detail::Dot(mid.rotation[1],Turn(27.f))>.99999f,"head and body share their interpolation bracket");
        // A missed owner attachment can reuse its last completed pose. An
        // exclusive action or a scene reset explicitly retires that sample.
        owner.Set(headA,Turn(77));Need(player::SolvedHead(Addr(owner.actor),f.head,f.spine.data())&&f.head.rotation[1]==Turn(19),"hold one missed owner attachment");
        player::RetirePostFrame(true);Need(!player::SolvedHead(Addr(owner.actor),f.head,f.spine.data()),"held owner's previous head retired");
        observer.Set(headA,Turn(15));player::RetirePostFrame(false);player::PostFrame(Addr(observer.actor));
        Need(observer.Get(headA)==Turn(15),"an exclusive observer callback cannot replay a queued ordinary head");
        head::Resume fence;fence.Hold(10,11,12,32);
        Need(!fence.Allow(10,11,12,31)&&!fence.Allow(10,11,12,32)&&fence.Allow(10,11,12,33),"pre-grab and revive samples stay fenced on release");
        fence.Hold(10,11,12,32);Need(fence.Allow(15,16,1,2),"new seat and stream start on their own sequence");
        capability.Reset();Need(!capability.HeadSupported(),"retired peer capability cleared");
        const auto seed=[&](unsigned type,bool aim,bool fire,bool reload,float fade){
            const auto arm=standalone::tw_player_weapon::GripFor(type,aim,fire,reload);
            const auto weight=arm.Feather(fade);
            player::ApplyFrame(Addr(observer.actor),f.spine.data(),weight,nullptr,arm.support);
            Store(Addr(observer.modifier)+0x2c,0.f); // retail's own modifier update
            OpenPuppetGripGate(0,0);
            std::array<std::uint32_t,64> command{};
            const auto words=EmitWeaponIkFeather(command.data(),0,weight);
            if(type==1&&(!(aim||fire)||reload))Need(!words,"relaxed handgun's second two-arm solver must also stay off");
            else Need((fade>0&&words>10&&std::bit_cast<float>(command[10])==fade)||(!fade&&!words),"keep genuine weapon IK and exact fade");
            return Load<float>(Addr(observer.modifier)+0x2c);
        };
        Need(seed(1,false,false,false,.625f)==0,"Holster-to-hand motion keeps the free arm");
        Need(seed(1,true,false,false,.75f)==1&&seed(1,false,true,false,1.f)==1,"genuine handgun aim and fire retain the support hand");
        Need(seed(1,true,false,true,.25f)==0&&seed(2,false,false,false,.375f)==1,"reload frees support hand and long-gun fade remains authored");
        Need(seed(1,false,false,false,0.f)==0&&Load<float>(Addr(owner.modifier)+0x2c)==0,"no seed or feather while stowed and no owner writes");
        player::ResetFrames();player::FrameStart();
    }
    player::InstallFrames(0);
    std::cout<<"PASS r259 observer head follows the completed owner pose in both directions\n";
    std::cout<<"PASS r259 pistol draw keeps the free arm and preserves two-handed aim\n";
}
}
