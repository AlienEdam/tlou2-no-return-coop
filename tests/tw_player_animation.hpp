#pragma once
#include "../src/players.hpp"
#include "../src/finisher_presentation.hpp"
#include "../src/tw_movement.hpp"
#include "../src/tw_player_paired.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
#include <cstring>
#include <stdexcept>
#include <vector>
extern volatile long g_nowMs; // frame time published by the real TW hook
namespace tw_player_animation_tests {
namespace players=standalone::r97_players;
constexpr std::uint64_t clipName=0x1029384756abcdefULL;
constexpr std::uint32_t source=0x10203040;
template<class T> std::uintptr_t Address(T& object){return reinterpret_cast<std::uintptr_t>(&object);}
template<class T> void Put(std::uintptr_t address,T value){std::memcpy(reinterpret_cast<void*>(address),&value,sizeof value);}
template<class T> T Read(std::uintptr_t address){T value{};std::memcpy(&value,reinterpret_cast<const void*>(address),sizeof value);return value;}
inline void Require(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
struct Body {
    alignas(16) std::array<std::uint8_t,0x3110> object{};
    alignas(16) std::array<std::uint8_t,0x210> fg{};
    alignas(16) std::array<std::uint8_t,0x200> control{},skeleton{},clip{},ctx{};
    alignas(16) std::array<std::uint8_t,0x300> hierarchy{},transforms{};
    Body(std::uint32_t generation,std::uint32_t rig){
        Put(Address(object),native_join::native::game+standalone::tw_player_locator::PlayerVtable);
        Put(Address(object)+0x94,generation);
        Put(Address(object)+0x1b8,Address(control));Put(Address(object)+0x1c0,Address(fg));
        Put(Address(fg)+0x28,Address(skeleton));Put(Address(fg)+0xe0,Address(transforms));
        Put(Address(skeleton)+0x34,rig);Put(Address(skeleton)+0x50,Address(hierarchy));
        Put(Address(hierarchy)+4,rig);Put(Address(hierarchy)+0x12,std::uint16_t{8});
        Put(Address(hierarchy)+0x18,std::uint16_t{1});Put(Address(hierarchy)+0x20,std::uint32_t{0x50});
        Put(Address(clip)+0x18,clipName);Put(Address(clip)+0x50,source);Put(Address(ctx),Address(skeleton));
        for(unsigned j=1;j<=5;++j)for(unsigned k=0;k<4;++k)
            Put(Address(transforms)+48*j+16+4*k,static_cast<float>(4*j+k)*.025f);
    }
};
struct CommandList {
    alignas(16) std::array<std::uint32_t,192> words{};
    alignas(16) std::array<std::uint8_t,40> descriptor{};
    CommandList(){Clear();}
    void Clear(){words.fill(0xdeadbeef);Put(Address(descriptor),Address(words));Put(Address(descriptor)+12,std::uint32_t{3});}
    unsigned End(){return Read<std::uint32_t>(Address(descriptor)+12);}
    int Find(unsigned op){
        for(unsigned i=3;i<End();){auto word=words[i];if((word&0xffff)==op)return static_cast<int>(i);
            if(!(word>>16)||i+(word>>16)>End())return -1;i+=word>>16;}
        return -1;
    }
};
inline Body* owner{};inline Body* puppet{};inline float clipPhase{};
inline bool missCapture{};inline unsigned originals{},lookups{};
inline void* __fastcall Exact(void* out,std::uint32_t skeleton,std::uint64_t name){
    ++lookups;
    Put(reinterpret_cast<std::uintptr_t>(out)+16,(skeleton==source&&name==clipName)?Address(puppet->clip):std::uintptr_t{});
    return out;
}
inline std::uintptr_t __fastcall Stock(std::uintptr_t ac,std::uintptr_t,std::uintptr_t descriptor){
    ++originals;
    const auto data=Read<std::uintptr_t>(descriptor);
    const auto from=Read<std::uint32_t>(descriptor+12);
    if(ac!=Address(owner->control)||missCapture)return data+4*(from+1);
    const std::array<std::uint32_t,10> cmd={0x20003,1,0x60007,0,0,0,0,std::bit_cast<std::uint32_t>(clipPhase),0x20004,0};
    std::memcpy(reinterpret_cast<void*>(data+4*from),cmd.data(),sizeof cmd);
    Put(data+4*(from+4),Address(owner->clip));Put(descriptor+12,from+static_cast<std::uint32_t>(cmd.size()));
    return data+4*(from+1);
}
inline void Units(){
    struct ImageScope {
        std::uintptr_t saved=native_join::native::game;
        ~ImageScope(){native_join::native::game=saved;}
    } image;
    native_join::native::game=reinterpret_cast<std::uintptr_t>(&Exact)-0x1351a30;
    Body a(81,source),b(92,0x2a011);
    owner=&a;puppet=&b;clipPhase=7.25f;missCapture=false;originals=lookups=0;
    // The source's exact (skeleton,name) native lookup resolves through this
    // ordinary C++ fixture function. No retail process is opened by the test.
    players::ResetFrames();players::BindFrameSeats(nullptr);
    players::InstallFrames(reinterpret_cast<std::uintptr_t>(&Exact)-0x1351a30);
    standalone::tw_movement::peer.Reset();
    players::FrameDelta(1.f/60.f);
    std::array<float,20> captured{},overrides{};
    players::FrameStart();players::OwnerSpine(Address(a.object),captured.data());
    Require(captured.front()==.1f&&captured.back()==23.f*.025f,"native five-spine FK capture");
    players::ApplyFrame(Address(b.object),nullptr,0);
    CommandList src,dst;
    const auto draw=[&](Body& body,bool peer,CommandList& list){
        list.Clear();
        const auto r=players::CreateFrame(peer,Address(body.object),Address(body.control),Address(body.ctx),Address(list.descriptor),&Stock);
        Require(r==Address(list.words)+16&&list.words[2]==0xdeadbeef,"native command cursor and return pointer");
    };
    Require(players::CaptureFrame(90,1000).empty(),"no fabricated player commands before native capture");
    draw(b,true,dst);
    Require(!originals&&dst.End()==9&&dst.Find(0xd)==5&&dst.Find(4)==7,"first peer draw is upstream bind-pose list");
    draw(a,false,src);
    Require(originals==1&&src.Find(7)==5,"local owner always calls its own original generator");
    const auto bytes=players::CaptureFrame(91,1008);
    // Original bit fields from 461f22b net-protocol.hpp / anim-codec.cpp:
    // packed flag, source ID, one-slot header, first dictionary definition,
    // top-relative slot zero, phase Q8.8 (7.25), and unmodified terminator.
    constexpr std::array<std::uint8_t,20> gold{136,16,24,32,106,13,128,2,5,39,8,234,213,121,189,228,29,3,48,0};
    Require(bytes.size()==31&&Read<std::uint32_t>(Address(bytes[0]))==source&&
        Read<std::uint32_t>(Address(bytes[0])+4)==1008&&Read<std::uint16_t>(Address(bytes[0])+9)==156&&
        std::equal(gold.begin(),gold.end(),bytes.begin()+11),"auth-body msg7 matches original 156-bit clip-definition packet");
    Require(players::IngestFrame(Address(b.object),91,bytes,100.0),"first ordered msg7");
    Require(!players::IngestFrame(Address(b.object),91,bytes,100.3)&&
        !players::IngestFrame(Address(b.object),90,bytes,100.7),"duplicate and reordered player animation packets remain inert");
    players::StateAlive(true);
    const auto beforeReplay=players::grabSharedReplay.load(),beforeGap=players::grabSharedNativeOnGap.load();
    const auto ordinaryDemand=players::performerDemand.exchange(+[](std::uintptr_t actor,std::uint64_t,standalone::clicker_pose::Demand& d){
        if(!puppet||actor!=Address(puppet->object))return false;
        d={standalone::clicker_pose::Role::GrabbedPlayer,clipName,0,.5f,2.f,8,1,22,true,true};
        return true;
    });
    draw(b,true,dst);
    players::performerDemand.store(ordinaryDemand);
    Require(players::grabSharedReplay==beforeReplay+1&&players::grabSharedNativeOnGap==beforeGap,
            "an ordinary receiver with a fresh full owner pose draws through the existing player dispatcher");
    auto clip=dst.Find(7);
    Require(originals==1&&lookups&&clip>=0&&dst.words[clip+5]==std::bit_cast<std::uint32_t>(7.25f)&&
        Read<std::uintptr_t>(Address(dst.words[clip+2]))==Address(b.clip),"receiver resolves clip locally and preserves owner frame phase");
    overrides.fill(.375f);players::ApplyFrame(Address(b.object),overrides.data(),.5f);
    players::PostFrame(Address(b.object));
    for(unsigned j=1;j<=5;++j)for(unsigned k=0;k<4;++k)
        Require(Read<float>(Address(b.transforms)+48*j+16+4*k)==.375f,"post-native five spine quaternions");
    Require(Read<float>(Address(a.transforms)+64)==.1f&&Read<float>(Address(b.transforms)+60)==0.f,
        "local player and puppet translations retain their native owners");
    players::FrameStart();players::OwnerSpine(Address(a.object),captured.data()); // game-thread snapshot allocation after the first replay
    draw(b,true,dst);
    Require(dst.Find(0x22)>=0&&dst.Find(0x21)>=0&&dst.Find(0x19)>=0,"native snapshot capture/restore and weapon IK emission");
    clipPhase=8.5f;draw(a,false,src);
    const auto next=players::CaptureFrame(92,1025);
    Require(players::IngestFrame(Address(b.object),92,next,117.),"next authored pose");
    draw(b,true,dst);clip=dst.Find(7);
    Require(clip>=0&&dst.words[clip+5]==std::bit_cast<std::uint32_t>(8.5f)&&dst.Find(8)>=0,"new clip phase and prior/current-pose blend");
    draw(b,true,dst);
    Require(dst.Find(7)<0&&dst.Find(0x22)<0&&dst.Find(0x21)>=0&&dst.Find(8)>=0,
        "frame between lists restores/interpolates both native stores instead of running NPC idle");
    unsigned sequence=93;
    for(unsigned repeat=0;repeat<8;++repeat)(void)players::CaptureFrame(sequence++,1040);
    const auto delta=players::CaptureFrame(sequence++,1050);
    Require(delta.size()==23&&Read<std::uint16_t>(Address(delta[0])+9)==92,
        "converged dictionary omits precisely its 64-bit definition");
    missCapture=true;
    for(unsigned i=0;i<3;++i){
        draw(a,false,src);
        Require(players::CaptureFrame(sequence++,1060+i).empty()==(i==2),"two failed captures carry, third leaves a gap");
    }
    missCapture=false;draw(a,false,src);
    auto crossRig=players::CaptureFrame(sequence++,1080);
    Put(Address(crossRig[0]),std::uint32_t{0x2a011});
    Require(players::IngestFrame(Address(b.object),sequence,crossRig,138.),"puppet generation accepted from authenticated header");
    draw(b,true,dst);
    Require(dst.Find(7)>=0&&dst.Find(0x22)>=0,"first cross-rig pose uses receiving puppet resource");
    // An expired state stream and an unusable current draw release the
    // puppet to its native idle. On the first usable output the extension
    // reacquires immediately, avoiding stock winmm's two native-graph flashes.
    players::StateAlive(false);g_nowMs=g_nowMs+8200;
    dst.Clear();Put(Address(dst.descriptor),std::uintptr_t{});
    const auto stockBefore=originals;
    (void)players::CreateFrame(true,Address(b.object),Address(b.control),Address(b.ctx),Address(dst.descriptor),&Stock);
    Require(originals==stockBefore+1,"stale released puppet's native graph allowed to run");
    draw(b,true,dst);
    Require(originals==stockBefore+1&&dst.Find(0x21)>=0,"first good draw reacquires without a native-graph flash");
    players::ResetFrames();players::FrameStart();players::OwnerSpine(Address(a.object),captured.data());players::ApplyFrame(Address(b.object),nullptr,0);
    Require(players::CaptureFrame(1,2000).empty(),"new binding drops previous owner's captured commands");
    draw(b,true,dst);Require(dst.Find(0xd)>=0&&dst.Find(7)<0,"previous puppet's held pose retired with lifecycle");
    namespace fp=standalone::finisher_presentation;
    alignas(16) std::array<std::uintptr_t,2> partnerHandle{0,Address(b.object)};
    Put(Address(b.object)+0x80,Address(partnerHandle));
    players::BindFrameSeats(+[](unsigned seat){return seat?Address(puppet->object):Address(owner->object);});
    fp::noEmptyPose=true;
    const auto startup=originals;
    draw(b,true,dst);
    Require(originals==startup+1&&dst.Find(13)<0,"guarded startup delegates the empty partner base");
    draw(a,false,src);Require(src.Find(7)>=0&&originals==startup+2,"physical owner still uses stock and captures its clip");
    const auto firstValid=players::CaptureFrame(1,4000);
    Require(players::IngestFrame(Address(b.object),1,firstValid,4000.),"guarded partner accepts ordinary input");
    players::StateAlive(true);draw(b,true,dst);Require(dst.Find(7)>=0,"valid ordinary partner sample");
    Body relocated(92,0x2a011);puppet=&relocated;partnerHandle[1]=Address(relocated.object);
    Put(Address(relocated.object)+0x80,Address(partnerHandle));
    players::ApplyFrame(Address(relocated.object),nullptr,0);
    draw(relocated,true,dst);Require(dst.Find(13)<0&&dst.Find(7)>=0,"verified relocated partner retains a body sample");
    Put(Address(relocated.object)+0x94,93u);players::ApplyFrame(Address(relocated.object),nullptr,0);
    const auto recycled=originals;draw(relocated,true,dst);
    Require(originals==recycled+1&&dst.Find(13)<0&&dst.Find(7)<0,"recycled generation cannot replay the retained bank or sample");
    fp::noEmptyPose=false;players::BindFrameSeats(nullptr);
    players::ResetFrames();players::FrameStart();players::OwnerSpine(0,captured.data());players::InstallFrames(0);
    standalone::tw_movement::peer.Reset();owner=puppet=nullptr;
}
}
