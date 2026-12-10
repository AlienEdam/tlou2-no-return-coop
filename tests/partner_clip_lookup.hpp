#pragma once
#include "tw_player_animation.hpp"
#include "../src/lib/method6/enemy/player_assets.hpp"
namespace partner_clip_tests {
using namespace tw_player_animation_tests;
using tw_player_animation_tests::Body;
namespace pc=standalone::partner_clips;
struct Table {uintptr_t type{0xabcde},asset{};};
inline void* __fastcall Lookup(uintptr_t table,void* out,uint64_t){
    Put(reinterpret_cast<uintptr_t>(out)+16,reinterpret_cast<Table*>(table)->asset);return out;
}
inline void Run(){
    const auto game=native_join::native::game;
    const auto lookup=nr_player_assets::engine.lookup;
    nr_player_assets::engine.lookup=Lookup;
    native_join::native::game=reinterpret_cast<uintptr_t>(&Exact)-0x1351a30;
    Body first(81,source),second(92,source);
    players::InstallFrames(native_join::native::game);
    standalone::finisher_presentation::noEmptyPose=true;
    for(unsigned seat=0;seat<2;++seat){
        owner=seat?&second:&first;puppet=seat?&first:&second;
        std::array<uintptr_t,2> handle{0,Address(puppet->object)};
        Put(Address(puppet->object)+0x80,Address(handle));
        players::BindFrameSeats(+[](unsigned i){return i?Address(puppet->object):Address(owner->object);});
        players::ResetFrames();players::FrameStart();
        std::array<float,20> spine{};players::OwnerSpine(Address(owner->object),spine.data());
        players::ApplyFrame(Address(puppet->object),nullptr,0);
        const uint64_t target=seat?0x079c23b94fa9793dULL:0x0069102aad19c441ULL;
        const unsigned space=seat?0x4f0cc758u:0xaa644c88u;
        Table base,layer;
        std::array<uintptr_t,8> entries{},baseLayer{},secondLayer{};
        entries[0]=0x9a7ce19baa54c278ULL;entries[1]=Address(baseLayer);
        entries[4]=9;entries[5]=Address(secondLayer);
        Put(Address(entries)+0x14,uint8_t{1});Put(Address(entries)+0x34,uint8_t{1});
        baseLayer[2]=Address(base);secondLayer[2]=Address(layer);
        Put(Address(puppet->control)+0x20,2u);Put(Address(puppet->control)+0x28,Address(entries));
        Put(Address(puppet->fg)+0xd8,Address(puppet->hierarchy));
        std::array<uint8_t,128> art{},data{};
        Put(Address(art)+0x18,target);Put(Address(art)+0x50,space);
        Put(Address(art)+0x38,Address(data));Put(Address(data)+4,source);Put(Address(data)+0x22,uint16_t{30});
        layer.asset=Address(art);
        CommandList local,remote;unsigned seq{};
        auto draw=[&](uint64_t sid,unsigned ns,bool expectBody=true){
            Put(Address(owner->clip)+0x18,sid);Put(Address(owner->clip)+0x50,ns);
            local.Clear();remote.Clear();++seq;
            players::CreateFrame(false,Address(owner->object),Address(owner->control),Address(owner->ctx),Address(local.descriptor),Stock);
            auto packet=players::CaptureFrame(seq,4000+seq*17);
            Require(players::IngestFrame(Address(puppet->object),seq,packet,4000.+seq*17),"signed partner test input");
            players::StateAlive(true);
            players::CreateFrame(true,Address(puppet->object),Address(puppet->control),Address(puppet->ctx),Address(remote.descriptor),Stock);
            auto pos=remote.Find(7);
            Require(remote.Find(13)<0&&((pos>=0)==expectBody),"held, native or resolved draw matches expected program");
            if(pos<0)return uintptr_t{};
            return Read<uintptr_t>(Address(remote.words[pos+2]));
        };
        pc::resolve=false;
        namespace fp=standalone::finisher_presentation;
        auto& gaps=fp::gaps[static_cast<unsigned>(fp::Gap::Missing)];
        auto before=gaps.load();
        draw(target,space,false);
        Require(gaps.load()==before+1,"legacy missingClip gap without prior body");
        pc::resolve=true;before=gaps.load();
        Require(draw(target,space)==Address(art)&&gaps.load()==before,"actor lookup removes the legacy missingClip gap");
        pc::resolve=false;
        const auto seed=draw(clipName,source);
        Require(draw(target,space)==seed,"baseline misses actor layer and holds preceding body");
        pc::resolve=true;
        Require(draw(target,space)==Address(art),"matching resident partner layer produces requested clip");
        draw(clipName,source);layer.asset=0;
        Require(draw(target,space)==seed,"unloaded table retries and holds the previous valid sample");
        Require(draw(target+1,space)==seed,"absent receiver clip retains the held body");
        layer.asset=Address(art);Put(Address(data)+4,source+1);
        Require(draw(target,space)==seed,"wrong hierarchy refuses resident clip");
        Put(Address(data)+4,source);Require(draw(target,space)==Address(art),"restored package resolves on a subsequent draw");
        draw(clipName,source);
        Put(Address(entries)+0x34,uint8_t{0});
        Require(draw(target,space)==seed,"disabled layer is not a resident source");
        Body moved(Read<unsigned>(Address(puppet->object)+0x94),source);
        Body* prior=puppet;puppet=&moved;handle[1]=Address(moved.object);Put(Address(moved.object)+0x80,Address(handle));
        players::ApplyFrame(Address(moved.object),nullptr,0);
        Require(draw(target,space)==Address(moved.clip),"relocated body re-resolves held seed on the new rig");
        puppet=prior;
        const auto status=pc::Status();
        const auto name=seat?"anim-abby-player-gestures":"anim-ellie-player-gestures";
        Require(status.find(name)!=std::string::npos,"archive names the missing clip's package");
        for(const auto& r:pc::journal.rows)if(r.key.clip==target)
            Require(r.held>=3&&r.recovered>=3&&r.first<=r.last,"held outcome recorded once per observed draw");
        Put(Address(puppet->control)+0x20,0u);Put(Address(puppet->control)+0x28,uintptr_t{});
        Put(Address(puppet->object)+0x80,uintptr_t{});
    }
    pc::resolve=false;standalone::finisher_presentation::noEmptyPose=false;
    players::BindFrameSeats(nullptr);players::ResetFrames();players::FrameStart();players::InstallFrames(0);
    nr_player_assets::engine.lookup=lookup;native_join::native::game=game;owner=puppet=nullptr;
    std::cout<<"PASS r376 partner layer lookup, unload, relocation, fresh encounter and held missing clip on both seats\n";
}
}
