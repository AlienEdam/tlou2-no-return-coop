#pragma once
#include "idle_face_stream.hpp"
#include "aim_bank_selection.hpp"

namespace playable_face_tests {
namespace stream = tw_face_stream;
namespace fixture = aim_face_replay_tests;
using fixture::Require;

struct Case {
    const char* look;
    const char* body;
    const char* package;
    unsigned chunks;
    bool longStream;
};
// Independent retail inventory counts. The resolver never uses these roster cases.
inline constexpr Case Roster[]{
    {"ellie-patrol","ellie-skel","anim-ellie-facial-idles",172,false},
    {"ellie-seattle-skin","ellie-14-skel","anim-ellie-14-player-facial",129,false},
    {"abby","abby-skel","anim-abby-player-facial",183,true},
    {"joel-player-t1-hospital","joel-player-skel","joel-player-skel",305,true},
    {"dina-player","dina-player-skel","dina-player-skel",172,false},
    {"jesse-player","jesse-player-skel","jesse-player-skel",305,true},
    {"tommy-player","tommy-player-skel","tommy-player-skel",305,true},
    {"lev-player","lev-player-skel","lev-player-skel",172,false},
    {"yara-player","yara-player-skel","yara-player-skel",172,false},
    {"manny-player","manny-player-skel","manny-player-skel",305,true},
    {"mel-player","mel-player-skel","mel-player-skel",172,false},
    {"bill-player","bill-player-skel","bill-player-skel",305,true},
    {"marlene-player","marlene-player-skel","marlene-player-skel",172,false},
    {"abby-santabarbara-prisoner","abby-prisoner-skel","abby-prisoner-skel",61,true},
    {"joel-guitar-player","joel-guitar-player-skel","joel-guitar-player-skel",43,false},
};

inline std::uint64_t Look(std::string_view name) {
    for(const auto& row:nr::LookCatalog) if(name==row.name)return row.id;
    throw std::runtime_error("missing actual outfit in facial roster fixture: "+std::string(name));
}

inline const stream::Bank& Preload(const Case& sample,std::uint64_t look){
    using namespace native_join::appearance;
    const auto family=std::string_view(sample.look).substr(0,std::string_view(sample.look).find('-'));
    aim_bank_selection_tests::Memory memory;
    memory.Outfit(look,sample.body);
    const auto read=[&](auto at,auto& result){return memory.Read(at,result);};
    const auto* bank=FaceFromLookRecord(look,family,memory.Record,read);
    Require(bank&&bank->count&&bank->body==sample.body,"the actual look selects its authored body");
    memory.Rig(look,bank->space,bank->hierarchy);
    Require(FaceFromBoundActor(look,family,memory.Actor,read)==bank&&
            !FaceFromBoundActor(look+1,family,memory.Actor,read),"only the bound matching rig can select this bank");
    aim_bank_selection_tests::Registry registry;
    PartnerAnimationBanks banks;
    registry.loaded[sample.package]=1;
    Require(banks.Poll(look,10,registry,[]{return true;},[&](auto){return bank;})&&
            registry.wants[sample.package]==1&&banks.Status().faceReady>=1,"the real preload requests the playable package");
    unsigned chunks{};
    for(const auto& member:stream::StreamsFor(*bank))chunks+=member.clips;
    Require(chunks==sample.chunks,"the pinned members cover the audited numbered clips");
    return *bank;
}

// A small synthetic one-clip package exercises the same item preparation and
// validation as retail. Only the metadata is modeled; no skinning is simulated.
inline std::vector<unsigned char> Package(const stream::Bank& bank,std::string_view name,
                                          std::uint32_t flags,std::uint16_t frames){
    constexpr unsigned pageStart=0xb0, pageSize=0x260, anim=0x90, exports=0x220;
    std::vector<unsigned char> bytes(16+pageStart+pageSize);
    std::memcpy(bytes.data()+4,"ANIMMAGICSTR",12);
    const auto package=reinterpret_cast<std::uintptr_t>(bytes.data()+16),page=package+pageStart;
    const auto u32=[](auto at,std::uint32_t v){fixture::Put(at,v);};
    u32(package,0xa79);u32(package+4,0xa8);u32(package+0xc,exports);
    u32(package+0x10,1);u32(package+0x14,0x2c);u32(package+0x18,8);u32(package+0x1c,0x38);
    u32(package+0x2c,pageStart);u32(package+0x30,pageSize);u32(package+0x3c,0xa0);
    u32(package+0x40,1);u32(package+0xa4,anim+0x38);
    fixture::Put(page+0x12,std::uint16_t{3});
    unsigned next=0x160;
    const auto label=[&](std::string_view value){
        const auto start=next;
        Require(next+value.size()+1<=exports,"fixture strings fit");
        std::memcpy(reinterpret_cast<void*>(page+next),value.data(),value.size());
        next+=static_cast<unsigned>(value.size()+1);
        return std::uint64_t{start};
    };
    constexpr unsigned offsets[]{anim,anim+104,anim+168};
    constexpr std::string_view types[]{"ANIM","PAK_LOGIN_TABLE","VRAM_DESC_TABLE"};
    for(unsigned i=0;i<3;++i){
        const auto entry=page+0x14+16*i,item=page+offsets[i];
        const auto text=label(i?types[i]:name);
        fixture::Put(entry,text);u32(entry+8,offsets[i]);
        fixture::Put(item,text);fixture::Put(item+8,label(types[i]));
        fixture::Put(item+0x18,0x1234500012345ull);fixture::Put(item+0x20,0x1234500012345ull);
    }
    u32(page+exports+0x30,1);u32(page+exports+0x3c,anim);
    fixture::Put(page+anim+0x38,std::uint64_t{0x50});u32(page+anim+0x34,flags);
    u32(page+anim+0x50,bank.space);u32(page+0x54,bank.hierarchy);u32(page+0x58,0x40);
    fixture::Put(page+0x72,frames);
    return bytes;
}

struct ScopedImage {
    std::atomic<const stream::detail::Image*>& slot;
    const stream::detail::Image* prior;
    ScopedImage(unsigned index,const stream::detail::Image* image):slot(stream::detail::images[index]),prior(slot.exchange(image)){}
    ~ScopedImage(){slot.store(prior);}
};
inline void DrawArchive(fixture::Route& route,std::uint64_t sid,std::uint16_t frames,
                        float bodyPhase,float phase,std::uintptr_t expected){
    route.scene.sentFace.Set(sid,route.scene.character,frames);
    route.Send(fixture::Graph::blend,bodyPhase,phase,true);
    Require(route.HasClip(route.scene.localBody,bodyPhase)&&route.ClipCount()==2&&route.output.Find(8)>=0,
            "the advancing body and the requested facial take reach the observer blend");
    for(unsigned i=3;i<route.output.End();i+=route.output.words[i]>>16){
        if((route.output.words[i]&0xffff)==7&&route.output.words[i+4]==0&&
           fixture::Read<std::uintptr_t>(fixture::Address(route.output.words[i+2]))==expected&&
           std::abs(std::bit_cast<float>(route.output.words[i+5])-phase)<1.f/512.f)return;
    }
    throw std::runtime_error("missing observer facial descriptor or wrong owner phase");
}
inline void CheckResident(fixture::Route& route,const stream::Bank& bank,std::span<const std::uint64_t> keys,bool gaze){
    for(const auto sid:keys){
        const auto track=nr_player_face::FindTrack(sid);
        for(auto* row=track.first;row!=track.last;++row){
            if(row->source!=bank.space||row->hierarchy!=bank.hierarchy||row->frames<2)continue;
            route.scene.sentFace.Set(sid,route.scene.character,row->frames);
            route.scene.localFace.Set(sid,route.scene.character,row->frames);
            route.Good(17.f,1.f);
            if(gaze){
                route.Send(fixture::Graph::recordedGaze,18.f,0.f);
                Require(row->frames==9&&route.ClipCount()==4&&route.HasClip(route.scene.localBody,18.f)&&
                        route.HasClip(route.scene.localFace,4.f)&&route.HasClip(route.scene.localFace,5.f)&&
                        route.HasClip(route.scene.localFace,2.f),"all three signed gaze samples reach the character's own eye set");
            }
            return;
        }
    }
    // No separately authored moving layer is available on this rig. Its next
    // ordinary body draw must still advance if the signed overlay is unavailable.
    route.scene.sentFace.Set(keys.front(),route.scene.character,9);
    route.scene.faceAvailable=false;
    route.Send(fixture::Graph::blend,19.f,2.f,true);
    route.Copied(1,19.f,1);
    route.scene.faceAvailable=true;
}

inline void RosterReplay(const Case& sample){
    const auto look=Look(sample.look);
    const auto& bank=Preload(sample,look);
    const fixture::Character actor{look,bank.space,bank.hierarchy};
    const auto other=actor.rig==fixture::patrol.rig?fixture::young:fixture::patrol;
    const auto group=bank.body=="abby-prisoner-skel"?"facial-exhausted-idle-streaming-chunk-":"facial-ambi-idle-streaming-chunk-";
    const auto name=std::string(group)+(sample.longStream?"61":"43");
    const auto sid=stream::detail::StringId(name);
    const auto frames=static_cast<std::uint16_t>(sample.longStream?17:7);
    auto bytes=Package(bank,name,sample.longStream?0x39:0x19,frames);
    stream::Member member=stream::StreamsFor(bank).front();
    member.size=static_cast<std::uint32_t>(bytes.size());member.clips=1;
    auto foreign=Package(bank,name,0x19,frames);
    std::vector<stream::ClipEntry> rejected;
    Require(!stream::detail::PrepareStream(foreign,*stream::ForRig(other.rig,other.hierarchy),member,rejected),
            "a matching clip name on a foreign hierarchy cannot publish");
    auto wrongFrames=Package(bank,name,0x19,static_cast<std::uint16_t>(frames-1));
    Require(!stream::detail::PrepareStream(wrongFrames,bank,member,rejected),"a mismatched terminal duration cannot publish");
    stream::detail::Image image;
    image.data.reset(static_cast<unsigned char*>(VirtualAlloc(nullptr,bytes.size(),MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE)));
    Require(static_cast<bool>(image.data),"test image allocation");
    std::memcpy(image.data.get(),bytes.data(),bytes.size());
    Require(stream::detail::PrepareStream({image.data.get(),bytes.size()},bank,member,image.clips),
            "the local stream resolves its own clip, rig and catalogued terminal duration");
    DWORD old{};
    Require(VirtualProtect(image.data.get(),bytes.size(),PAGE_READONLY,&old)!=0,"read-only fixture");
    ScopedImage hold(bank.first,&image);
    const auto expected=stream::Lookup(bank,sid);
    Require(expected&&idle_face_stream_tests::ReadOnly(expected,0x60),"prepared stream pointer is immutable");
    for(bool guest:{false,true}){
        fixture::Session session;fixture::Scene scene(actor,other);fixture::current=&scene;
        fixture::Route route(scene,guest);route.SetGrip(false,0);
        CheckResident(route,bank,stream::Blinks,false);CheckResident(route,bank,stream::Gazes,true);
        scene.localFace.Set(sid,other,frames); // same name, incompatible native descriptor
        DrawArchive(route,sid,frames,20.f,0.f,expected);
        DrawArchive(route,sid,frames,21.f,static_cast<float>(frames-1),expected);
        route.Send(fixture::Graph::blend,22.f,static_cast<float>(frames),true);
        route.Copied(1,22.f,1);
        ScopedImage unavailable(bank.first,nullptr);
        route.Send(fixture::Graph::blend,23.f,2.f,false);route.Copied(0,23.f,1);
        scene.localFace.Set(sid,actor,frames);route.Good(24.f,3.f);
    }
}
inline void NoIdleData(){
    const auto* bank=stream::ForBody("abby","young-abby-skel");
    Require(bank&&!bank->count&&bank->packages[0]==stream::NoPackage,"the archived rig has no facial idle member");
    for(bool guest:{false,true}){
        const fixture::Character actor{Look("abby"),bank->space,bank->hierarchy};
        fixture::Session session;fixture::Scene scene(actor,fixture::patrol);fixture::current=&scene;
        fixture::Route route(scene,guest);route.SetGrip(false,0);
        scene.faceAvailable=false;
        for(const auto phase:{2.f,3.f}){
            route.Send(fixture::Graph::blend,phase,0.f,true);
            route.Copied(1,phase,1);
        }
    }
}
inline void RetailTommy(const std::filesystem::path& root){
    const auto* bank=stream::ForBody("tommy","tommy-player-skel");
    const auto& member=stream::StreamsFor(*bank).front();
    if(!std::filesystem::exists(root/member.archive))return;
    auto wrongKey=member;
    wrongKey.nameHash.front()^=1;
    Require(!stream::detail::Load(root,*bank,wrongKey),"a different member at the same archive index is refused");
    auto wrongHash=member;
    wrongHash.sha.back()^=1;
    Require(!stream::detail::Load(root,*bank,wrongHash),"the complete retail member must match its pin");
    // The normal worker must turn the game-thread request into a ready bank.
    const auto pending=stream::requestedBanks.exchange(0);
    std::jthread worker([&root](std::stop_token stop){standalone::r97_players::ServeFaceStreams(root,stop);});
    stream::Request(*bank);
    const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(20);
    while(!stream::ReadyMembers(*bank)&&std::chrono::steady_clock::now()<deadline)
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    worker.request_stop();
    worker.join();
    stream::requestedBanks.fetch_or(pending);
    Require(stream::ReadyMembers(*bank)==1,"the pinned 305-clip Tommy retail member loaded");
    const auto* image=stream::detail::images[bank->first].load();
    Require(image&&image->clips.size()==305,"all Tommy stream packages prepared");
    const fixture::Character actor{Look("tommy-player"),bank->space,bank->hierarchy};
    for(bool guest:{false,true}){
        fixture::Session session;fixture::Scene scene(actor,fixture::patrol);fixture::current=&scene;
        fixture::Route route(scene,guest);route.SetGrip(false,0);scene.faceAvailable=false;
        for(bool last:{false,true}){
            const auto sid=last?0xf5c5c4b2c1240c21ull:0xf7af3371fe17006bull;
            const auto clip=stream::Lookup(*bank,sid);
            Require(clip&&idle_face_stream_tests::ReadOnly(clip,0x60),"the original retail descriptor is immutable");
            const auto data=fixture::Read<std::uintptr_t>(clip+0x38);
            const auto size=last?36656u:49952u;
            Require(idle_face_stream_tests::ReadOnly(data,size)&&fixture::Read<unsigned>(data+8)==size&&
                    idle_face_stream_tests::Fingerprint(data,size)==(last?0x2e34b11bad3a5d6full:0x0f6037c1ae095477ull),
                    "the selected first and last Tommy poses retain their archived numeric payloads");
            DrawArchive(route,sid,last?17:31,last?31.f:30.f,last?16.f:0.f,clip);
        }
    }
    std::puts("PASS complete retail Tommy facial stream and original first and last numeric poses on both observers");
}
inline void FullArchiveReplay(const std::filesystem::path& root){
    // A complete offline asset root exercises every real member. The normal
    // private fixture may contain just the original extracted Tommy member.
    for(const auto file:{L"sp-common.psarc",L"world-rogue.psarc",L"world-flashback-guitar.psarc"})
        if(!std::filesystem::is_regular_file(root/L"build/pc/main"/file))return;
    for(const auto& sample:Roster){
        const auto look=Look(sample.look);
        const auto& bank=Preload(sample,look);
        const auto members=stream::StreamsFor(bank);
        if(!std::filesystem::exists(root/members.front().archive))continue; // optional guitar freeplay archive
        stream::LoadBank(root,bank);
        Require(stream::ReadyMembers(bank)==bank.count,"every available retail member prepares on the mounted rig");
        const fixture::Character actor{look,bank.space,bank.hierarchy};
        for(bool guest:{false,true}){
            fixture::Session session;
            fixture::Scene scene(actor,actor.rig==fixture::patrol.rig?fixture::young:fixture::patrol);
            fixture::current=&scene;
            fixture::Route route(scene,guest);route.SetGrip(false,0);scene.faceAvailable=false;
            for(const auto& member:members){
                const auto* image=stream::detail::images[&member-stream::Members].load();
                Require(image&&image->clips.size()==member.clips,"all indexed clips came from this member");
                const auto ends=std::minmax_element(image->clips.begin(),image->clips.end(),
                    [](auto a,auto b){return a.descriptor<b.descriptor;});
                for(const auto entry:{ends.first,ends.second}){
                    const auto clip=reinterpret_cast<std::uintptr_t>(image->data.get()+entry->descriptor);
                    const auto data=fixture::Read<std::uintptr_t>(clip+0x38);
                    const auto frames=fixture::Read<std::uint16_t>(data+0x22);
                    DrawArchive(route,entry->sid,frames,24.f,static_cast<float>(frames-1),clip);
                }
            }
        }
    }
    std::puts("PASS retail playable facial members and their first and final authored chunks on both observers");
}
inline void Run(const std::filesystem::path& root){
    Require(stream::Banks[0].space==fixture::patrol.rig&&stream::Banks[1].space==fixture::young.rig,
            "the existing adult and young Ellie status rows retain their positions");
    for(const auto& sample:Roster)RosterReplay(sample);
    NoIdleData();
    RetailTommy(root);
    FullArchiveReplay(root);
    std::puts("PASS r291 playable facial banks, numbered stream phases, resident layers and missing-data recovery on both seats");
}
}
