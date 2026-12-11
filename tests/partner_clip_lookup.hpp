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
// A real capture/ingest/draw fixture. Slot zero advances on a resident body.
// A second clip feeds both in-place foot IK and a blend into the main pose.
inline std::array<std::uint8_t,128> optionalArt{};
inline uintptr_t __fastcall Layered(uintptr_t ac,uintptr_t ctx,uintptr_t descriptor){
    auto header=Stock(ac,ctx,descriptor);
    if(ac!=Address(owner->control))return header;
    auto start=reinterpret_cast<std::uint32_t*>(header)-1;
    start[1]=2;
    const std::array<std::uint32_t,24> tail{
        0x60007,0,0,0,1,0,
        0xa0019,0,0x9eb0b934,0xae11f3fb,0,0,0,1,0,0,
        0x60008,0,1,0,0,0x3f000000,0x20004,0};
    std::copy(tail.begin(),tail.end(),start+8);
    Put(Address(start[10]),Address(optionalArt));
    Put(descriptor+12,Read<unsigned>(descriptor+12)+22u);
    return header;
}
struct ArchivedLayer { unsigned seat; std::uint64_t clip; unsigned space; };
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
        const ArchivedLayer layers[]{
                {0,0x7d49163cb9a3bea6ULL,0xaa644c88u},
                {0,0x867e16789f8c0921ULL,0xaa644c88u},
                {0,0x72b3c84edb83326bULL,0x2696d0b4u},
                {0,0x8b07f23d73c931faULL,0x2696d0b4u},
                {0,0x17df8467b369d21bULL,0xaa644c88u},
                {0,0x96df57b9be41aa53ULL,0xaa644c88u},
                {0,0xa50bb425739c2aebULL,0xaa644c88u},
                {0,0xb4254d1287017aa3ULL,0xaa644c88u},
                {0,0x4b67f8ed34c773e3ULL,0xaa644c88u},
                {0,0x9c0c0d92324699fbULL,0xaa644c88u},
                {0,0xd116939d56da81ebULL,0xaa644c88u},
                {0,0xd116949d56da839eULL,0xaa644c88u},
                {0,0xd116959d56da8551ULL,0xaa644c88u},
                {1,0x7057e3f4b131d19eULL,0x4f0cc758u},
                {1,0x1520e229e6fefa31ULL,0x4f0cc758u},
                {1,0x09ff83d26fba10c4ULL,0x4f0cc758u},
                {1,0x6af84ef305754037ULL,0x4f0cc758u},
                {1,0xfa92bc7e413849e2ULL,0x4f0cc758u},
                {1,0xfa92bb7e4138482fULL,0x4f0cc758u},
                {1,0x9b3ff3249902bd70ULL,0x4f0cc758u},
                {1,0x2d51766fd32b43f9ULL,0x62a02cc0u},
                {1,0x7fc4294c80b1ff07ULL,0x62a02cc0u},
                {1,0xcd14ccc1b4c91bf5ULL,0x4f0cc758u},
                {1,0x45ae60e281f552cfULL,0x4f0cc758u},
                {1,0x2d19e094b560fcc1ULL,0xaa644c88u},
                {1,0x2d19dd94b560f7a8ULL,0xaa644c88u},
                {1,0x2d19de94b560f95bULL,0xaa644c88u},
        };
        for(const auto& recorded:layers){
            if(recorded.seat!=seat)continue;
            Put(Address(optionalArt)+0x18,recorded.clip);
            Put(Address(optionalArt)+0x50,recorded.space);
            for(bool retry:{false,true}){
                pc::resolve=retry;
                clipPhase=0.1f+0.01f*(seq%60);
                Put(Address(owner->clip)+0x18,clipName);
                Put(Address(owner->clip)+0x50,source);
                local.Clear();remote.Clear();++seq;
                players::CreateFrame(false,Address(owner->object),Address(owner->control),Address(owner->ctx),Address(local.descriptor),Layered);
                auto packet=players::CaptureFrame(seq,4000+seq*17);
                Require(players::IngestFrame(Address(puppet->object),seq,packet,4000.+seq*17),"archived clip layered input");
                players::StateAlive(true);
                players::CreateFrame(true,Address(puppet->object),Address(puppet->control),Address(puppet->ctx),Address(remote.descriptor),Stock);
                const auto pos=remote.Find(7);
                Require(pos>=0 && Read<uintptr_t>(Address(remote.words[pos+2]))==seed &&
                    std::abs(std::bit_cast<float>(remote.words[pos+5])-clipPhase)<0.002f &&
                    remote.Find(0x19)<0 && remote.Find(0x0f)>=0,
                    "missing auxiliary IK and blend inputs preserve the newly received body phase");
            }
        }
        pc::resolve=true;
        draw(clipName,source);
        clipPhase=0;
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
    pc::Journal aggregation;
    pc::Observation observation{};
    observation.key.clip=123;observation.key.source=42;observation.missing=true;
    for(unsigned tick=1;tick<=13049;++tick){
        observation.key.action=tick;
        aggregation.Add(&observation,1,tick,false,true);
    }
    Require(aggregation.used==1 && !aggregation.dropped && aggregation.rows[0].published==13049 &&
            aggregation.rows[0].key.action==13049,"repeat clip aggregation across signed actions");
    std::cout<<"PASS r378 archived partner clip identities with lookup off and on, missing secondary IK and overlay, advancing body and journal aggregation\n";
    pc::resolve=false;standalone::finisher_presentation::noEmptyPose=false;
    players::BindFrameSeats(nullptr);players::ResetFrames();players::FrameStart();players::InstallFrames(0);
    nr_player_assets::engine.lookup=lookup;native_join::native::game=game;owner=puppet=nullptr;
    std::cout<<"PASS r376 partner layer lookup, unload, relocation, fresh encounter and held missing clip on both seats\n";
}
}
