#pragma once
#include "aim_face_replay.hpp"
#include "../src/third_party/twelve_weeks_anim/anim-internal.hpp"
#include "../src/tw_face_stream_cache.hpp"
#include "../src/tw_player_idle_face.hpp"
#include <filesystem>
#include <string_view>

namespace idle_face_stream_tests {
namespace fixture = aim_face_replay_tests;
namespace players = standalone::r97_players;
using fixture::Address;
using fixture::Character;
using fixture::Draw;
using fixture::Graph;
using fixture::Read;
using fixture::Require;
using fixture::Route;
using fixture::Session;
using fixture::bodyName;
using fixture::current;
using fixture::faceName;
using fixture::patrol;
using fixture::young;

struct Content {
    std::uint32_t bytes;
    std::uint64_t hash;
};
struct Chunk {
    std::uint64_t sid;
    std::uint16_t frames;
    Content youngContent, adultContent;
};

// Independently fingerprinted numeric payloads from the two stock .stm files.
// Both rigs use the same clip names; the corresponding compressed poses differ.
inline constexpr Chunk ambient1{0xf7af3371fe17006bull,31,
    {56208,0xa9b262d5b8ef32a9ull},{287472,0x7479bfeeb3481445ull}};
inline constexpr Chunk ambient43{0xf5bf3ab2c11eb5f5ull,7,
    {31232,0x0de302f8e05aee3cull},{72112,0xc7829638fce9889eull}};
inline constexpr Chunk tense1{faceName,31,
    {58176,0x7f0af65d6cdd7a46ull},{40096,0x42a53247bfe54b90ull}};
inline constexpr Chunk tense40{0xddb776155b6dbbe8ull,31,
    {66336,0xa5365fcab40c35e8ull},{43472,0xa2c7638101e9f6b5ull}};
inline constexpr Chunk tense41{0xddb777155b6dbd9bull,31,
    {68400,0x7487192ff9697aafull},{46864,0x2d393492d5002f27ull}};

inline bool ReadOnly(std::uintptr_t at,std::size_t bytes) {
    MEMORY_BASIC_INFORMATION region{};
    if(!at||!VirtualQuery(reinterpret_cast<const void*>(at),&region,sizeof(region))||
       region.State!=MEM_COMMIT||region.Protect!=PAGE_READONLY) return false;
    const auto offset=at-reinterpret_cast<std::uintptr_t>(region.BaseAddress);
    return offset<region.RegionSize&&bytes<=region.RegionSize-offset;
}

inline std::uint64_t Fingerprint(std::uintptr_t data,std::size_t bytes) {
    std::uint64_t hash=0xcbf29ce484222325ull;
    for(const auto value:std::span(reinterpret_cast<const std::uint8_t*>(data),bytes))
        hash=(hash^value)*0x100000001b3ull;
    return hash;
}

inline std::uintptr_t CheckPlayback(Route& route,Character actor,const Chunk& chunk,
                                    float phase,bool intoOverlay,float bodyPhase=18.25f) {
    route.scene.sentFace.Set(chunk.sid,actor,chunk.frames);
    route.Send(Graph::blend,bodyPhase,phase,intoOverlay);
    const unsigned faceSlot=intoOverlay?0u:1u;
    const int blend=route.output.Find(8);
    Require(route.HasClip(route.scene.localBody,bodyPhase)&&route.ClipCount()==2&&blend>=0&&
            route.output.words[blend+1]==1u-faceSlot&&route.output.words[blend+2]==faceSlot&&
            route.output.words[blend+3]==0&&route.output.words[blend+4]==1&&
            route.output.words[blend+5]==std::bit_cast<std::uint32_t>(1.f),
            "the body and archive facial clip feed the original blend in the original pose slots");

    const Content expected=actor.rig==young.rig?chunk.youngContent:chunk.adultContent;
    for(unsigned i=3;i<route.output.End();) {
        const auto op=route.output.words[i],size=op>>16;
        Require(size&&size<=route.output.End()-i,"facial replay publishes complete commands");
        if((op&0xffffu)==7&&size==6&&route.output.words[i+4]==faceSlot) {
            const auto stored=Read<std::uintptr_t>(Address(route.output.words[i+2]));
            const auto actualPhase=std::bit_cast<float>(route.output.words[i+5]);
            Require(std::abs(actualPhase-phase)<=1.f/512.f,
                    "the receiver uses the owner's frame within the command codec's half-step tolerance");
            Require(ReadOnly(stored,0x58)&&Read<std::uint64_t>(stored+0x18)==chunk.sid&&
                    Read<std::uint32_t>(stored+0x50)==actor.rig,
                    "the observer uses a read-only local descriptor for the requested clip and physical rig");
            const auto data=Read<std::uintptr_t>(stored+0x38);
            Require(ReadOnly(data,expected.bytes)&&Read<std::uint32_t>(data+4)==actor.hierarchy&&
                    Read<std::uint32_t>(data+8)==expected.bytes&&Read<std::uint16_t>(data+0x22)==chunk.frames&&
                    Fingerprint(data,expected.bytes)==expected.hash,
                    "the evaluator receives the complete original numeric animation from the partner's own rig");
            return stored;
        }
        i+=size;
    }
    throw std::runtime_error("the partner facial pose slot has no resolved clip");
}

inline void CheckBodyEffect(fixture::Scene& scene,float phase) {
    const auto& cache=s_replay[0];
    Require(cache.fxPrevN==1&&cache.fxPrev[0].sid==bodyName&&
            cache.fxPrev[0].anim==scene.localBody.Pointer()&&cache.fxPrev[0].phase==phase,
            "a changing silent facial chunk preserves the body effect's identity and advancing phase");
}

inline void RecordedGaze(Character performer,Character spectator,bool guest) {
    namespace face=standalone::tw_idle_face;
    Session session;
    fixture::Scene scene(performer,spectator);
    current=&scene;
    Route route{scene,guest};
    route.SetGrip(false,0);
    const bool isYoung=performer.rig==young.rig;
    scene.sentFace.Set(face::AdultEyes,patrol,9);
    scene.localFace.Set(isYoung?face::YoungEyes:face::AdultEyes,performer,9);
    route.Send(Graph::recordedGaze,12.f,0.f);
    Require(route.ClipCount()==4&&route.HasClip(scene.localBody,12.f)&&
            route.HasClip(scene.localFace,4.f)&&route.HasClip(scene.localFace,5.f)&&route.HasClip(scene.localFace,2.f),
            "the three signed retail gaze phases reach the displayed participant's own nine-frame eye set");
    const std::array<float,5> weights{0.874733269f,0.544183493f,0.999955833f,1.f,1.f};
    unsigned blends{};
    for(unsigned i=3;i<route.output.End();i+=route.output.words[i]>>16){
        if((route.output.words[i]&0xffffu)!=8)continue;
        Require(blends<weights.size()&&std::abs(std::bit_cast<float>(route.output.words[i+5])-weights[blends])<0.0011f,
                "authenticated eye blend preserves the owner's sampled weights within the codec precision");
        ++blends;
    }
    Require(blends==weights.size(),"the complete gaze branch reaches the published pose");
    if(isYoung){
        scene.sentFace.Set(face::AdultEyes,young,9);
        route.Send(Graph::blend,13.f,4.f,true);
        route.Copied(1,13.f,1);
        scene.sentFace.Set(face::AdultEyes,patrol,9);
        scene.localFace.Set(face::YoungEyes,patrol,9);
        route.Send(Graph::blend,14.f,4.f,true);
        route.Copied(1,14.f,1);
        scene.localFace.Set(face::YoungEyes,young,8);
        route.Send(Graph::blend,15.f,4.f,true);
        route.Copied(1,15.f,1);
    }
}

inline void CheckHistories() {
    namespace face=standalone::tw_idle_face;
    face::History h;
    face::Binding owner{17,2,4};
    face::Marks marks{};
    auto& stream=marks[static_cast<unsigned>(face::Layer::Stream)];
    stream={ambient1.sid,0.f,1};
    h.Record(owner,200,marks,false);
    stream.phase=1.f;
    h.Record(owner,217,marks,false);
    h.Record(owner,217,marks,false);
    ++owner.generation;
    stream.phase=2.f;
    h.Record(owner,234,marks,false);
    stream.phase=3.f;
    h.Record(owner,110,marks,false);
    stream.phase=4.f;
    h.Record(owner,1800,marks,false);
    ++owner.session;
    stream.phase=5.f;
    h.Record(owner,1817,marks,false);
    stream={ambient43.sid,0.f,1};
    h.Record(owner,1834,marks,false);
    stream={ambient43.sid,1.f,2};
    h.Record(owner,1851,marks,true);
    const auto& counter=h.counts[0];
    Require(counter.frames==8&&counter.phaseAdvances==1&&counter.changedClip==1&&counter.multiple==1&&h.mappedGazeFrames==1,
            "duplicates, lifetime resets, clock rebases, long gaps and multi-pose samples cannot masquerade as facial phase advancement");
    face::History fast;
    stream={ambient1.sid,1.f,1};
    fast.Record(owner,217,marks,false,10);
    stream.phase=2.f;
    fast.Record(owner,217,marks,false,12);
    fast.Record(owner,217,marks,false,12);
    stream.phase=3.f;
    fast.Record(owner,234,marks,false,2);
    Require(fast.counts[0].frames==3&&fast.counts[0].phaseAdvances==1,
            "distinct captures in one clock tick count once each and recycling the publication generation cannot show progress");
}

inline void Direction(Character actor,Character spectator,bool ownerIsGuest,bool available) {
    Session session;
    fixture::Scene scene(actor,spectator);
    current=&scene;
    Route route{scene,ownerIsGuest};
    route.SetGrip(false,0);
    route.Good(2.f,7.25f); // an already valid engine registration has priority
    route.CheckGrip(0);
    constexpr auto blink=0x0f63df40b3d09996ull; // facial-ambi-single-blink--add, resident on both rigs
    scene.localFace.Set(blink,actor,21);
    scene.sentFace.Set(blink,actor,21);
    for(const auto phase:{0.f,10.f,20.f}) route.Good(3.f,phase);
    scene.faceAvailable=false;
    route.Send(Graph::blend,3.f,10.f,true);
    route.Copied(1,3.f,1); // a missing resident blink must never become a different streamed expression
    scene.localFace.Set(faceName,actor,31);
    scene.sentFace.Set(faceName,actor,31);
    if(!available) {
        route.Send(Graph::blend,3.f,7.25f,true);
        route.Copied(1,3.f,1);
        return;
    }

    const auto first=CheckPlayback(route,actor,ambient1,0.f,false);
    Require(CheckPlayback(route,actor,ambient1,29.875f,true)==first,
            "successive frames use the same immutable ambient resource");
    CheckPlayback(route,actor,ambient43,6.f,false);
    route.Send(Graph::blend,3.5f,6.25f,true);
    route.Copied(1,3.5f,1); // final chunk has seven frames, even when it is locally available

    // Consecutive Young Ellie cover evaluations 2, 3 and 4 in commands-107996-387223093.nac.
    // Adult Ellie exercises the same chunk transition against its independently pinned data.
    alignas(16) std::array<std::uint8_t,0x20> events{};
    fixture::Put(Address(events)+0x10,std::uint32_t{1});
    fixture::Put(scene.localBody.Pointer()+0x58,Address(events)); // real effect-list shape, observed via the previous-frame cache
    route.SetGrip(true,96);
    const auto before=CheckPlayback(route,actor,tense40,std::bit_cast<float>(0x41cdcb27u),false,16.f);
    CheckBodyEffect(scene,16.f);
    Require(CheckPlayback(route,actor,tense40,std::bit_cast<float>(0x41e8f612u),true,17.f)==before,
            "the advancing owner phase stays on its concrete chunk");
    CheckBodyEffect(scene,17.f);
    Require(CheckPlayback(route,actor,tense41,std::bit_cast<float>(0x40214602u),false,18.f)!=before,
            "the next signed sample uses a different chunk and its new local phase");
    CheckBodyEffect(scene,18.f);
    route.CheckGrip(96);

    scene.faceAvailable=true;
    scene.localFace.Set(faceName,spectator,31);
    CheckPlayback(route,actor,tense1,7.25f,true); // foreign registry copy shares this SID
    scene.localFace.Set(faceName,actor,31);
    route.Good(5.f,7.25f);
    CheckBodyEffect(scene,5.f); // same chunk from the live registry, still silent
    fixture::Put(scene.localFace.Pointer()+0x58,Address(events));
    route.Good(5.5f,7.5f);
    Require(s_replay[0].fxPrevN==2&&s_replay[0].fxPrev[1].sid==faceName&&
            s_replay[0].fxPrev[1].anim==scene.localFace.Pointer(),
            "a registered facial chunk carrying an authored effect remains in effect regeneration");
    fixture::Put(scene.localFace.Pointer()+0x58,std::uintptr_t{});
    scene.faceAvailable=false;
    scene.sentFace.Set(ambient1.sid,spectator,31);
    route.Send(Graph::blend,6.f,15.f,true);
    route.Copied(1,6.f,1); // only the exact sender namespace may draw an archive chunk

    scene.sentFace.Set(ambient1.sid,actor,31);
    fixture::Put(Address(scene.replica.hierarchy)+4,spectator.hierarchy);
    route.Send(Graph::blend,7.f,15.f,false);
    route.Copied(0,7.f,1);
    fixture::Put(Address(scene.replica.hierarchy)+4,actor.hierarchy);
    fixture::Put(Address(scene.replica.object)+0x180,std::uint64_t{0xdeadbeef});
    route.Send(Graph::blend,8.f,15.f,false);
    route.Copied(0,8.f,1);
    fixture::Put(Address(scene.replica.object)+0x180,actor.look);

    route.SetGrip(false,0);
    Require(CheckPlayback(route,actor,ambient1,0.5f,true)==first,
            "a valid bound look can immediately use its own intact facial stream again");
    route.CheckGrip(0);

    g_animInterp=1;
    route.Send(Graph::body,19.f,0.f);
    players::FrameStart();
    Require(CheckPlayback(route,actor,ambient1,1.5f,false)==first,
            "the normal interpolating path admits the same complete ambient resource");
    const auto capture=route.Snapshot(0x22,0),restore=route.Snapshot(0x21,0);
    Require(capture&&restore&&Read<std::uint32_t>(capture+24)==actor.hierarchy&&
            Read<std::uintptr_t>(capture) == Read<std::uintptr_t>(restore)&&
            Read<std::uintptr_t>(capture+16) == Read<std::uintptr_t>(restore+16),
            "the blended facial result and joint masks are captured on the displayed character's rig");
    Draw(scene.replica,true,route.output);
    Require(!route.ClipCount()&&!route.Snapshot(0x22,0)&&route.Snapshot(0x21,0)==restore,
            "the next render between packets restores the committed facial pose");
    route.CheckGrip(0);
}

inline void CheckArchiveFailures(const std::filesystem::path& game,bool youngAvailable) {
    namespace stream = tw_face_stream;
    std::array<unsigned char,5> plain{};
    constexpr std::array<unsigned char,4> valid{0x10,'a',1,0}; // overlapping back reference
    constexpr std::array<unsigned char,3> badDistance{0,1,0},shortLiterals{0x30,'a','b'};
    Require(stream::detail::DecodeLz4(valid,plain)&&std::all_of(plain.begin(),plain.end(),[](auto c){return c=='a';})&&
            !stream::detail::DecodeLz4(badDistance,plain)&&!stream::detail::DecodeLz4(shortLiterals,plain),
            "compressed archive blocks reject unavailable history and truncated literals");
    if(youngAvailable) {
        const auto* native=std::find_if(std::begin(stream::Streams),std::end(stream::Streams),
            [](const auto& bank){return bank.space==young.rig;});
        Require(native!=std::end(stream::Streams),"the expected Young Ellie stream is in the pinned archive manifest");
        auto wrongDigest=*native;
        wrongDigest.sha.back()^=1;
        Require(!stream::detail::Load(game,wrongDigest),"an intact stream with a mismatched digest cannot publish native assets");
    }
}

inline void Run(const std::filesystem::path& game,std::string_view available) {
    Require(available=="both"||available=="adult"||available=="young"||available=="none",
            "expected available banks: both, adult, young or none");
    CheckArchiveFailures(game,available=="both"||available=="young");
    CheckHistories();
    players::InitializeFaceStreams(game);
    for(const bool ownerIsGuest:{false,true}) {
        RecordedGaze(young,patrol,ownerIsGuest);
        RecordedGaze(patrol,young,ownerIsGuest);
        Direction(young,patrol,ownerIsGuest,available=="both"||available=="young");
        Direction(patrol,young,ownerIsGuest,available=="both"||available=="adult");
    }
}
}
