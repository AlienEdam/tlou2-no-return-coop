#pragma once
#include "tw_player_animation.hpp"
#include "../src/partner_body_stream.hpp"
#include "../src/third_party/twelve_weeks_anim/net-common.hpp"
#include "../src/partner_backpack_clips.hpp"
#include <thread>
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
    namespace pd=standalone::player_draw;
    unsigned outputOpcode{};bool complete{};
    const std::array<unsigned,10> cleared{0x20003,2,0x2000d,1,0x4000f,1,0,0,0x20004,0};
    const auto output=pd::RecordedLayer(cleared,[](auto){return pd::Fact::Unknown;},
        [](auto,bool,pd::Fact x){return x;},complete,false,&outputOpcode);
    if(!complete||output!=pd::Fact::No||outputOpcode!=15)throw std::runtime_error("empty output lost its slot-zero copy");
    pd::Journal drawHistory;
    pd::Row frame{};frame.seat=1;frame.first=frame.last=21;frame.base={pd::BaseRoute::Fresh,6};
    drawHistory.Draw(frame);
    frame.first=frame.last=22;drawHistory.Draw(frame);
    frame.first=frame.last=23;frame.base.publication=8;drawHistory.Draw(frame);
    frame.first=frame.last=24;frame.base={pd::BaseRoute::Bind,0};drawHistory.Draw(frame);
    const auto history=drawHistory.Report();
    if(history.find("\"firstPublication\":6,\"lastPublication\":8,\"repeatedSampleDraws\":1")==std::string::npos||
       history.find("\"baseRoute\":\"startup bind list\"")==std::string::npos)
        throw std::runtime_error("partner draw lost its sample history or bind-list transition");
    std::puts("PASS partner draw separates repeated received samples and explicit bind output");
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
        auto draw=[&](uint64_t sid,unsigned ns,bool expectBody=true,bool layered=false){
            Put(Address(owner->clip)+0x18,sid);Put(Address(owner->clip)+0x50,ns);
            local.Clear();remote.Clear();++seq;
            players::CreateFrame(false,Address(owner->object),Address(owner->control),Address(owner->ctx),Address(local.descriptor),layered?Layered:Stock);
            auto packet=players::CaptureFrame(seq,4000+seq*17);
            Require(players::IngestFrame(Address(puppet->object),seq,packet,4000.+seq*17),"signed partner test input");
            players::StateAlive(true);
            players::CreateFrame(true,Address(puppet->object),Address(puppet->control),Address(puppet->ctx),Address(remote.descriptor),Stock);
            auto pos=remote.Find(7);
            Require(remote.Find(13)<0&&((pos>=0)==expectBody),"held, native or resolved draw matches expected program");
            if(pos<0)return uintptr_t{};
            return Read<uintptr_t>(Address(remote.words[pos+2]));
        };
        constexpr uint64_t bankClip=0x0011cd8ece39c72eULL;
        constexpr unsigned bankSpace=0xa0209a36u;
        Require(standalone::backpack_clips::InBodyBank(bankClip,bankSpace),"fixture uses a signed backpack bank member");
        pc::resolve=true;
        Put(Address(optionalArt)+0x18,bankClip);Put(Address(optionalArt)+0x50,bankSpace);
        draw(clipName,source,false,true); // A resident primary cannot publish a partial inventory pose.
        pc::resolve=false;
        namespace fp=standalone::finisher_presentation;
        auto& gaps=fp::gaps[static_cast<unsigned>(fp::Gap::Missing)];
        auto before=gaps.load();
        draw(target,space,false);
        Require(gaps.load()==before+1,"legacy missingClip gap without prior body");
        pc::resolve=true;before=gaps.load();
        Require(draw(target,space)==Address(art)&&gaps.load()==before,"actor lookup removes the legacy missingClip gap");
        // Stock can resolve chunk zero on a partner layer while the global
        // table still lacks it. The numbered child then needs the stream.
        {
            constexpr char firstName[]="ellie-knife-stun-kill-vs-inf-head-stab--ellie-chunk-0";
            constexpr uint64_t child=0xd116939d56da81ebULL;
            constexpr unsigned author=0xaa644c88;
            std::array<uint8_t,256> firstArt{};
            constexpr size_t nameOffset=128;
            std::memcpy(firstArt.data()+nameOffset,firstName,sizeof(firstName));
            Put(Address(firstArt),static_cast<int64_t>(nameOffset));
            Put(Address(firstArt)+0x18,standalone::body_stream::archive::StringId(firstName));
            Put(Address(firstArt)+0x50,author);
            Put(Address(firstArt)+0x38,Address(data));
            Put(Address(data),0x41430102u);
            layer.asset=Address(firstArt);
            bool identified=false;
            auto request=[&]{
                return tw_anim_host::StreamedBody(Address(puppet->object),Address(puppet->control),
                    Address(puppet->skeleton),child,author,identified);
            };
            Put(Address(data)+4,source+1);
            Require(!request()&&!identified,"numbered stream refuses an incompatible partner layer");
            Put(Address(data)+4,source);
            const auto seedId=standalone::body_stream::archive::StringId(firstName);
            const auto warm=[&](uint64_t name){return tw_anim_host::WarmBodySeed(Address(puppet->object),
                Address(puppet->control),Address(puppet->skeleton),name,author);};
            const auto queuedBefore=standalone::body_stream::requests.load();
            Require(!warm(target),"ordinary animation cannot prefetch an unrelated melee stream");
            Require(warm(seedId)&&warm(seedId),"the resident first chunk queues the next chunk before a miss");
            Require(!request()&&identified,"resident partner layer identifies the pending numbered stream");
            Require(standalone::body_stream::requests.load()<=queuedBefore+1,"repeated draws share one worker request");
            layer.asset=Address(art);
        }
        // The human host reported a resident bank and two missing finisher roles.
        // Only the secondary table owns these descriptors in this control.
        for(uint64_t role:{0x32f684dd144a1e8cull,0x3b119ba053d0853aull}){
            Put(Address(art)+0x18,role);Put(Address(art)+0x50,0xaa644c88u);
            Require(players::HasDrawableRole(Address(puppet->object),role),"human finisher resolves on the current partner layer");
            Put(Address(data)+4,source+1);
            Require(!players::HasDrawableRole(Address(puppet->object),role),"mismatched human finisher hierarchy is refused");
            Put(Address(data)+4,source);
        }
        Put(Address(art)+0x18,target);Put(Address(art)+0x50,space);
        pc::resolve=false;
        const auto seed=draw(clipName,source);
        Require(draw(target,space)==seed,"baseline misses actor layer and holds preceding body");
        pc::resolve=true;
        Require(draw(target,space)==Address(art),"matching resident partner layer produces requested clip");
        draw(clipName,source);layer.asset=0;
        Require(draw(target,space)==seed,"unloaded table retries and holds the previous valid sample");
        const auto& missingOutput=pc::replayOutcomes[static_cast<unsigned>(pc::Fresh::Output)];
        const auto heldBefore=missingOutput.held.load();
        Require(draw(target+1,space)==seed,"absent receiver clip retains the held body");
        Require(missingOutput.held.load()==heldBefore+1,"saved replay cannot overwrite the fresh rejection");
        const auto rows=pc::journal.Snapshot();
        const auto row=std::find_if(rows.begin(),rows.end(),[&](const auto& r){return r.key.clip==target+1;});
        Require(row!=rows.end() && row->freshBlockers && row->tablesSearched>=2 && !row->returnedCandidates,
                "fresh blocking clip has measured receiver table coverage");
        layer.asset=Address(art);Put(Address(data)+4,source+1);
        Require(draw(target,space)==seed,"wrong hierarchy refuses resident clip");
        Put(Address(data)+4,source);Require(draw(target,space)==Address(art),"restored package resolves on a subsequent draw");
        draw(clipName,source);
        const auto previousPhase=clipPhase;
        clipPhase=0.79f;
        Require(draw(clipName,source,true,true)==seed,"streaming inventory retains preceding body");
        Require(std::abs(std::bit_cast<float>(remote.words[remote.Find(7)+5])-previousPhase)<0.002f &&
                remote.Find(0x0f)<0,"streaming inventory cannot cache a half-evaluated secondary");
        Put(Address(art)+0x18,bankClip);Put(Address(art)+0x50,bankSpace);
        draw(clipName,source,true,true);
        Require(std::abs(std::bit_cast<float>(remote.words[remote.Find(7)+5])-clipPhase)<0.002f &&
                remote.Find(0x19)>=0,"resident inventory publishes the new body and dependent IK");
        Put(Address(art)+0x18,target);Put(Address(art)+0x50,space);
        clipPhase=previousPhase;
        // Restore a simple held body for the disabled-layer probe.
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
        for(const auto& r:pc::journal.Snapshot())if(r.key.clip==target)
            Require(r.held>=3&&r.recovered>=3&&r.first<=r.last,"held outcome recorded once per observed draw");
        Put(Address(puppet->control)+0x20,0u);Put(Address(puppet->control)+0x28,uintptr_t{});
        Put(Address(puppet->object)+0x80,uintptr_t{});
    }
    static_assert(sizeof(pc::Draw)<=1536,"partner draw must fit its worker stack budget");
    {
        pc::Draw draw;
        for(unsigned i=0;i<20;++i)draw.Missing(100+i,1,2,pc::Route::Body)->modifierSkipped=true;
    }
    const auto folded=pc::journal.Snapshot();
    const auto other=std::find_if(folded.begin(),folded.end(),[](const pc::Row& row){return row.key.route==pc::Route::Other;});
    Require(other!=folded.end() && other->folded>=4 && other->modifierSkipped,"overflow retains input count and outcome");
    pc::Journal aggregation;
    pc::Observation observation{};
    observation.key.clip=123;observation.key.source=42;observation.missing=true;
    std::array<std::thread,4> writers;
    {
        // Hold the preferred slot for the entire run, as a preempted status reader could.
        std::lock_guard reader(aggregation.slots[aggregation.Home(observation.key)].lock);
        for(unsigned worker=0;worker<writers.size();++worker){
            writers[worker]=std::thread([&,worker]{
                auto input=observation;
                for(unsigned tick=worker+1;tick<=13049;tick+=4){
                    input.key.action=tick;
                    aggregation.Add(&input,1,tick,false,true);
                }
            });
        }
        for(auto& writer:writers)writer.join();
    }
    const auto totals=aggregation.Snapshot();
    Require(totals.size()==1 && !aggregation.dropped && totals.front().published==13049 &&
            totals.front().first==1 && totals.front().last==13049 && totals.front().key.action==13049,
            "contended workers preserve counts and newest context");
    std::cout<<"r378 review sizeof(Draw)="<<sizeof(pc::Draw)<<" observations="<<totals.front().count
             <<" contendedDrops="<<aggregation.dropped.load()<<" workers="<<writers.size()<<"\n";
    std::cout<<"PASS r378 archived partner clip identities with lookup off and on, missing secondary IK and overlay, advancing body and journal aggregation\n";
    std::puts("PASS r386 fresh partner draw rejection remains attributable after successful held replay");
    std::puts("PASS r481 resident seed prefetch and two archived human finisher role lookups on both seats");
    pc::resolve=false;standalone::finisher_presentation::noEmptyPose=false;
    players::BindFrameSeats(nullptr);players::ResetFrames();players::FrameStart();players::InstallFrames(0);
    nr_player_assets::engine.lookup=lookup;native_join::native::game=game;owner=puppet=nullptr;
    std::cout<<"PASS r376 partner layer lookup, unload, relocation, fresh encounter and held missing clip on both seats\n";
}
}
