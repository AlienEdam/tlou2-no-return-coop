#pragma once
#include "../src/tw_player_pose_copy.hpp"
#include "../src/partner_layer_packages.hpp"
#include "../src/partner_body_stream.hpp"
#include "../src/finisher_handback.hpp"
#include "tw_player_animation.hpp"

namespace partner_layer_tests {
// A complete snapshot-restore program is readable by the diagnostic walker,
// while the legacy handback classifier leaves its contribution unknown.
inline std::uintptr_t __fastcall SnapshotProgram(std::uintptr_t,std::uintptr_t,std::uintptr_t list){
    using namespace tw_player_animation_tests;
    const std::array<unsigned,8> program{0x20003,1,0x40021,0,0,0,0x20004,0};
    const auto base=Read<std::uintptr_t>(list);
    std::memcpy(reinterpret_cast<void*>(base),program.data(),sizeof(program));
    Put(list+12,static_cast<unsigned>(program.size()));
    return base+4;
}
extern "C" std::uintptr_t __fastcall NR_TestCompletedPass(std::uintptr_t,std::uintptr_t);
extern "C" const unsigned char NR_TestEndReturn;
inline void HandbackLatch(){
    using namespace tw_player_animation_tests;
    namespace p=standalone::partner_packages;
    namespace d=standalone::player_draw;
    tw_player_animation_tests::Body replica(73,source);
    const auto actor=Address(replica.object);
    std::array<d::Id,10> manager{};
    manager[9]=900;
    const auto managerPtr=Address(manager);
    players::ResetFrames();
    players::InstallFrames(Address(managerPtr)-(0x4250bb0+sizeof(void*)));
    players::BindFrameSeats(nullptr);
    players::ApplyFrame(actor,nullptr,0);
    const auto guarded=standalone::finisher_presentation::noEmptyPose.exchange(true);
    const auto tail=players::knifeReturn.load();
    const auto watch=d::watches[1].load(),ownerWatch=d::ownerPartnerWatch.exchange({});
    const auto graph=d::graphs[1].load();
    const auto oldEnd=d::NR_ProgramEnd[1].load(),oldSerial=d::NR_ProgramSerial[1].load(),oldDone=d::NR_CompletedProgram[1].load();
    const auto stock=d::NR_StockProgramEnd;
    const auto caller=d::NR_ProgramCaller.exchange(Address(NR_TestEndReturn));
    d::NR_StockProgramEnd=+[](std::uintptr_t a,std::uintptr_t b){return a==b?std::uintptr_t{1}:0;};
    std::array<std::uint16_t,4> block{5,0,0,0};
    std::array<d::Id,5> context{};
    context[4]=Address(block);
    CommandList list;
    const auto end=Address(list.words[6]);
    auto draw=[&](bool pending,bool observed,bool watching){
        p::monitor.Detach();
        if(watching){
            p::monitor.Bind(811,actor,73);
            const auto token=p::monitor.Token(actor,73);
            p::monitor.LookupResult(token,0x1520e229e6fefa31ull,0x4f0cc758,source,false,1,p::ExactPackage);
            Check(p::monitor.Watching(token),"partner package monitor armed");
        }
        const auto now=GetTickCount64();
        players::KnifeReturn state{};
        if(pending){state.actor=actor;state.control=Address(replica.control);state.at=now-1;state.programSerial=72;}
        players::knifeReturn.store(state);
        d::watches[1].store(observed?d::Watch{1,2,3,4,now+10000}:d::Watch{});
        d::NR_ProgramSerial[1]=72;d::NR_CompletedProgram[1]=71;d::NR_ProgramEnd[1]=end+32;
        d::graphs[1].store({});p::graph.store({});
        list.Clear();
        Check(players::CreateFrame(true,actor,Address(replica.control),Address(replica.ctx),Address(list.descriptor),SnapshotProgram)
              ==Address(list.words[1]),"fixture produced the stock terminal program");
        const bool published=observed&&!pending;
        Check(d::NR_ProgramEnd[1]==(published?end:0)&&d::NR_ProgramSerial[1]==(published?73u:72u)&&
              d::NR_CompletedProgram[1]==71,"r396 latch values immediately after the draw");
        Check(!observed||d::graphs[1].load().frame==manager[9],"fixture reached observed publication decision");
        Check(NR_TestCompletedPass(Address(context),end)==1&&d::NR_CompletedProgram[1]==(published?73u:71u),
              "only the r396 published terminal can complete");
        Check(p::graph.load().Completed()==(published&&watching),"package evidence follows the gameplay publication");
    };
    for(bool watching:{false,true}){
        draw(true,true,watching);
        draw(false,false,watching);
        draw(false,true,watching);
    }
    p::monitor.Detach();p::graph.store({});players::knifeReturn.store(tail);
    d::watches[1].store(watch);d::ownerPartnerWatch.store(ownerWatch);d::graphs[1].store(graph);
    d::NR_ProgramEnd[1]=oldEnd;d::NR_ProgramSerial[1]=oldSerial;d::NR_CompletedProgram[1]=oldDone;
    d::NR_StockProgramEnd=stock;d::NR_ProgramCaller=caller;
    standalone::finisher_presentation::noEmptyPose=guarded;
    players::ResetFrames();players::InstallFrames(0);
    std::puts("PASS partner package monitor preserves pending handback completion latches");
}
inline void RosterPackages(){
    namespace p=standalone::partner_packages;
    for(const auto& look:nr::LookCatalog){
        const std::string_view outfit=look.name;
        const std::string family(outfit.substr(0,outfit.find('-')));
        Check(p::Allowed("anim-"+family+"-player-gestures"),"playable outfit family admitted");
        Check(p::Allowed("anim-melee-"+family+"-npc-t2"),"paired melee banks follow the playable roster");
        Check(!p::Allowed("anim-"+family+"-player-face-overlay"),"face excluded for every family");
    }
    for(auto name:{"anim-stranger-player-hands","anim-din-player-hands","anim-dina-npc-player-hands",
                   "anim-dina-performances","anim-lev-player-facial","anim-melee-npc-t2","anim-melee-inf-runner-t2"})
        Check(!p::Allowed(name),"non-roster or non-player layer refused");

    // Independent receiving PCs. The second lookup is a synthetic catalogue entry.
    for(bool receivingHost:{true,false}){
        struct Backend {
            std::vector<std::string> wants;
            int LoadedNamed(const char*)const{return 0;}
            int WantNamed(const char* name){wants.emplace_back(name);return 1;}
        } backend;
        p::Monitor receiver;
        const unsigned rig=receivingHost?0x5810a940u:0xc2770ea0u;
        const p::Id actor=receivingHost?101:202;
        receiver.Bind(3,actor,7);
        auto token=receiver.Token(actor,7);
        receiver.LookupResult(token,0x3a5c93c6c5ab643eull,0xaa644c88,rig,false,1,p::ExactPackage);
        auto synthetic=[](p::Id,unsigned){return p::Package{"anim-dina-player-gestures",8};};
        receiver.LookupResult(token,17,1,rig,false,2,synthetic);
        receiver.LookupResult(token,0xf9e7f9ac95dc0c2aull,0xaa644c88,rig,false,3,p::ExactPackage);
        receiver.LookupResult(token,0x82bcefea2606338full,rig,rig,false,4,p::ExactPackage);
        receiver.LookupResult(token,0x82bcefea2606338full,rig,rig,false,5,p::RolePackage,true);
        receiver.Poll(token,10,backend,true);
        receiver.Poll(token,110,backend,true);
        receiver.Poll(token,210,backend,true);
        receiver.Poll(token,310,backend,true);
        receiver.Poll(token,410,backend,true);
        Check(backend.wants==std::vector<std::string>{"anim-ellie-player-mm-explore","anim-dina-player-gestures",
                "anim-melee-ellie-npc-t2","anim-melee-player-shared-t2"},
              "each receiver requests the exact player and melee banks once");
    }
    struct Archived {p::Id name;unsigned source;const char* bank;};
    for(auto row:{Archived{0xcd14ccc1b4c91bf5ull,0x4f0cc758,"anim-abby-player-hands"},
                  Archived{0x1520e229e6fefa31ull,0x4f0cc758,"anim-abby-player-braid-collider"},
                  Archived{0x7aa4ec16569b7f9dull,0x4f0cc758,"anim-abby-player-pickups"},
                  Archived{0x9b3ff3249902bd70ull,0x4f0cc758,"anim-abby-player-gestures"}}){
        const auto pkg=p::ExactPackage(row.name,row.source);
        Check(pkg.name&&std::string_view(pkg.name)==row.bank&&p::Allowed(pkg.name),"archived Joel body package");
    }
    Check(!p::ExactPackage(0x941b82b399a5a5cbull,0xaa644c88).name,"uncatalogued face namespace");
    std::puts("PASS partner player packages follow the playable roster on either receiving seat");
}
inline void BodyStreamChecks(const std::filesystem::path& retail, const std::filesystem::path& fixture){
    namespace stream=standalone::body_stream;
    namespace archive=stream::archive;
    std::ifstream input(fixture/"numbered-body.bin",std::ios::binary);
    const std::vector<unsigned char> sample{std::istreambuf_iterator<char>(input),{}};
    Check(sample.size()==0xc0+832,"complete synthetic melee package");
    const auto parent=archive::StringId("fixture-melee");
    const auto child=stream::Extend(parent,"-chunk-1");
    const tw_face_stream::Bank bank{{},{},17,23,0,0,{}};
    const auto prepare=[&](auto& bytes){
        tw_face_stream::ClipEntry clip{};
        size_t extent{};
        return archive::PrepareNumberedPackage(bytes,0,bank,clip,extent,[&](auto sid,unsigned frames){
            return sid==child && frames==31;
        },parent) && extent==bytes.size();
    };
    for(const auto sid:{0x6b4a64ec425744b2ull,0x6b4a63ec425742ffull,0x6b4a62ec4257414cull,0x6b4a61ec42573f99ull}){
        const auto matched=stream::Identify(sid,0xaa644c88);
        Check(matched.id==0x6684b1a38ce8404cull && std::string_view(matched.bank.name)=="anim-melee-ellie-t2",
              "final kill chunk belongs to the same authored melee overlay");
        for(unsigned op:{0x60008u,0xc0009u}){
            std::array<unsigned,12> command{op,0,1,0,1,std::bit_cast<unsigned>(1.f)};
            std::array<unsigned,4> output{9,9,9,9};
            Check(!standalone::tw_player_pose::KeepBlendBase(command.data(),output.data(),true) && output[0]==9,
                  "weighted missing melee overlay cannot publish a base-only draw");
            command[5]=0;
            Check(standalone::tw_player_pose::KeepBlendBase(command.data(),output.data(),true)==4,
                  "a zero-weight missing overlay can preserve the base");
        }
    }
    std::puts("PASS r451 four archived melee chunks preserve the previous TW sample on a weighted overlay miss");
    auto bytes=sample;
    Check(prepare(bytes),"one authored row relocates");
    auto* descriptor=bytes.data()+0xc0+0x110;
    auto* info=archive::Read<const unsigned char*>(descriptor+0x58);
    Check(info==descriptor+0x68 && archive::Read<std::uint64_t>(info)==parent,"metadata parent and relocated header");
    auto* rows=archive::Read<const unsigned char*>(info+8);
    Check(rows==descriptor+0x80 && archive::Read<const unsigned char*>(rows+16)==descriptor+0x98 &&
          descriptor[0x98]==42,"nested row and value pointers relocated");
    for(auto offset:{0x2c,0x40,0xa8,0xac,0xbc,0xc0+0x110+0x68,0xc0+0x110+0x78,
                     0xc0+0x110+0x8c,0xc0+0x110+0x90,0xc0+0x50}){
        bytes=sample;
        bytes[offset]^=1;
        Check(!prepare(bytes),"invalid page, relocation, parent, value range or descriptor rejected");
    }
    std::puts("PASS numbered body fixture relocates the authored table and rejects malformed records");
    if(!std::filesystem::exists(retail/"build/pc/main/sp-common.psarc")){
        std::puts("SKIP retail numbered body streams (sp-common.psarc absent)");
        return;
    }
    struct Case {
        const char *bank,*name;
        stream::Id parent;
        unsigned author,hierarchy;
        std::array<stream::Id,3> children;
        unsigned lastFrames;
    };
    for(const Case& row:std::array<Case,3>{{
        {"anim-melee-ellie-inf-t2","ellie-knife-stun-kill-vs-inf-head-stab--ellie",
         0xc43dc7b1e5a2eb55,0xaa644c88,0x5abe1b4c,{0xd116939d56da81eb,0xd116949d56da839e,0xd116959d56da8551},5},
        {"anim-melee-player-shared-t2","ellie-2hblunt-wall-kill-baseball-swing--ellie",
         0x79c3ada3e4bb1637,0xaa644c88,0x5abe1b4c,{0x76dd313aef4f7609,0x76dd2e3aef4f70f0,0x76dd2f3aef4f72a3},16},
        {"anim-melee-inf-shared-t2","abby-shiv-clicker-struggle-save--abby",
         0xa86088737c5d6d1e,0x4f0cc758,0xc1cca4f4,{0xd71156ab94921908,0xd71159ab94921e21,0xd71158ab94921c6e},31}
    }}){
        stream::Request request{row.parent,row.author,row.hierarchy,{},row.bank};
        strcpy_s(request.name.data(),request.name.size(),row.name);
        Check(archive::StringId(row.name)==row.parent && !stream::Lookup(request,row.children[0]),"queue exact parent");
        stream::Service(retail);
        for(unsigned i=0;i<row.children.size();++i){
            const auto id=row.children[i];
            const auto match=stream::Identify(id,row.author);
            Check(match.id==row.parent && std::string_view(match.bank.name)==row.bank,"child maps to exact catalog bank");
            const auto* art=reinterpret_cast<const unsigned char*>(stream::Lookup(request,id));
            Check(art && archive::Read<stream::Id>(art+0x18)==id && archive::Read<unsigned>(art+0x50)==row.author,
                  "retail worker publishes exact authored child");
            const auto* data=archive::Read<const unsigned char*>(art+0x38);
            const auto* meta=archive::Read<const unsigned char*>(art+0x58);
            Check(archive::Read<unsigned>(data+4)==row.hierarchy && archive::Read<unsigned short>(data+0x22)==
                  (i==2?row.lastFrames:31) && archive::Read<stream::Id>(meta)==row.parent,
                  "retail hierarchy, frames and parent survive relocation");
        }
        Check(!stream::Lookup(request,row.parent),"parent is not published as a numbered child");
        std::cout<<"ready "<<row.name<<" "<<row.children.size()<<" exact children\n";
    }
    std::puts("PASS r434 retail worker resolves all three archived melee streams");
}

inline void Run(){
    namespace stream=standalone::body_stream;
    for(const auto [id,parent]:std::array<std::pair<std::uint64_t,std::uint64_t>,5>{{
         {0x47650970216e2ea3ull,0x7e75a4b2c1ec1bddull},{0x47650a70216e3056ull,0x7e75a4b2c1ec1bddull},
         {0x47650b70216e3209ull,0x7e75a4b2c1ec1bddull},{0x9cc96cc2d886d020ull,0xa3120145abcdb9c6ull},
         {0x9cc96fc2d886d539ull,0xa3120145abcdb9c6ull}}}){
        Check(stream::Identify(id,0xaa644c88).id==parent&&!stream::Identify(id,0x12345678).id,
              "archived numbered body clips have one exact source parent and concrete first chunk");
    }
    for(const auto child:{0xd71156ab94921908ull,0xd71159ab94921e21ull,0xd71158ab94921c6eull}){
        const auto parent=stream::Identify(child,0x4f0cc758);
        Check(parent.id==0xa86088737c5d6d1eull&&std::string_view(parent.bank.name)=="anim-melee-inf-shared-t2",
              "archived Joel chunks resolve to the shared infected melee parent");
    }
    wchar_t fixture[MAX_PATH]{};
    const auto size=GetEnvironmentVariableW(L"NR_BODY_STREAM_FIXTURE",fixture,MAX_PATH);
    if(size&&size<MAX_PATH){
        stream::Request r{};
        constexpr char name[]="fixture-melee";
        std::copy(std::begin(name),std::end(name),r.name.begin());
        r.parent=stream::archive::StringId(name);r.bank="anim-melee-fixture";r.source=17;r.hierarchy=23;
        const auto child=stream::Extend(r.parent,"-chunk-1");
        const char* result{};
        auto absent=r;absent.bank="anim-melee-absent";
        Check(!stream::Load(fixture,absent,&result)&&std::string_view(result)=="member lookup","missing stream names its failed archive gate");
        auto image=stream::Load(fixture,r,&result);
        Check(image&&std::string_view(result)=="ready","worker reports a fully validated stream");
        Check(image&&image->clips.size()==1&&stream::archive::Find(image->clips,child),"numbered archive resolves exact child");
        const auto* art=image->data.get()+image->clips.front().descriptor;
        Check(stream::archive::Read<std::uint64_t>(art+0x18)==child&&
              stream::archive::Read<unsigned>(art+0x50)==17,"prepared descriptor preserves the author and clip");
        const auto* data=stream::archive::Read<const unsigned char*>(art+0x38);
        Check(stream::archive::Read<unsigned>(data+4)==23&&stream::archive::Read<unsigned short>(data+0x22)==31,
              "prepared descriptor relocates to the original frame data");
        Check(!stream::Lookup(r,child),"first lookup queues disk work without blocking");
        stream::Service(fixture);
        Check(stream::Lookup(r,child)&&!stream::Lookup(r,child+1),"worker publishes only the requested family and exact child");
        r.hierarchy++;Check(!stream::Load(fixture,r),"stream rejects incompatible hierarchy");r.hierarchy--;
        r.source++;Check(!stream::Load(fixture,r),"stream rejects different author");r.source--;
        r.parent++;Check(!stream::Load(fixture,r),"stream rejects unrelated parent");
        std::puts("PASS r423 exact numbered melee stream loads off-thread and rejects incompatible descriptors");
    }
    std::puts("PASS r423 archived player finisher and shiv chunk identities on both receiving seats");
    RosterPackages();
    HandbackLatch();
    namespace p=standalone::partner_packages;
    using F=standalone::player_draw::Fact;
    struct Backend {
        bool loaded{};unsigned wants{},queries{};
        int LoadedNamed(const char*){++queries;return loaded;}
        int WantNamed(const char*){++wants;return 1;}
    } backend;
    constexpr p::Id braid=0x1520e229e6fefa31ull;
    constexpr unsigned source=0x4f0cc758,rig=0xc2770ea0;
    auto exact=p::ExactPackage(braid,source);
    Check(exact.name&&std::string_view(exact.name)=="anim-abby-player-braid-collider"&&
        !p::ExactPackage(braid,source+1).name,"package source must match the clip");
    for(auto name:{"anim-abby-player-gestures","anim-abby-player-hands","anim-ellie-player-throw","anim-shared-player-rope"})
        Check(p::Allowed(name),"catalogued player family");
    for(auto name:{"anim-melee-unknown-t2","anim-ellie-player-facial","hacked-player","level-player-room"})
        Check(!p::Allowed(name),"unrelated package refused");
    p::Monitor tracker;
    tracker.Bind(1,100,7);
    auto token=tracker.Token(100,7);
    tracker.LookupResult(token,braid,source,rig,false,10,p::ExactPackage);
    tracker.Held(token,11);tracker.Render(token,1,11,0,true);
    tracker.Poll(token,12,backend,false);
    Check(!backend.queries&&!backend.wants,"off leaves the stock backend alone");
    tracker.Poll(token,120,backend,true);
    tracker.Poll(token,240,backend,true);
    Check(backend.wants==1,"one stock want while pending");
    backend.loaded=true;tracker.Poll(token,340,backend,true);
    tracker.LookupResult(token,braid,source,rig,true,350,p::ExactPackage);
    p::Monitor::Targets target;
    Check(tracker.TargetsFor(token,target)&&target.Match(braid,source,rig)==1&&!target.Match(braid,source,rig+1),"resolved target matches both rigs");
    tracker.Held(token,360);tracker.Render(token,2,360,0,true);tracker.Render(token,3,361,1,false);tracker.Render(token,3,361,1,false);
    tracker.Detach();tracker.Render(token,4,370,1,false);
    auto state=tracker.Snapshot();auto bank=state.banks[0];
    Check(!tracker.Token(100,7)&&bank.requested==120&&bank.resident==340&&bank.held[0]==1&&bank.held[1]==1&&
        bank.empty[0]==1&&bank.empty[1]==1&&state.clips[0].firstResolved==350&&state.clips[0].draws==1,"teardown, distinct render and phase counts");
    tracker.Bind(2,200,8);auto next=tracker.Token(200,8);
    tracker.LookupResult(token,braid,source,rig,false,380,p::ExactPackage);
    Check(!tracker.Watching(next),"stale job cannot arm new run");
    tracker.LookupResult(next,braid,source,rig,false,390,p::ExactPackage);
    backend.loaded=false;tracker.Poll(next,400,backend,true);
    Check(backend.wants==1&&tracker.Snapshot().banks[0].retained,"bounded process retain survives partner teardown");
    Check(p::Blend(8,1,0.5f,false,{F::Yes,1},{F::Yes,2}).clips==3&&
        p::Blend(9,1,1.f,false,{F::Yes,1},{F::Yes,2}).clips==0&&
        p::Blend(8,1,0.f,false,{F::Yes,1},{F::Yes,2}).clips==1,"only proven output contributions");
    std::cout<<"PASS r399 partner body packages use exact bounded stock wants and trace completed draws\n";
}
}
