#pragma once
#include <filesystem>
#include <fstream>

namespace human_stock_fixture {
namespace hc=standalone::human_clip;
namespace ar=nr_replay;
using r23_native_face_fixture::Clip;
using r23_native_face_fixture::Tables;
using hc::Id;
constexpr unsigned slot=31;
constexpr Id identity=77,look=23;
constexpr unsigned generation=341;
struct World {
    LocalRig actor,donor;
    Tables tables;
    Clip asset,exact;
    std::array<unsigned char,96> row{},masks{};
    Id maskBits=1;
    unsigned char enabled=1,map=1;
    hc::Pair pair{};
    bool registered=true;
    Id epoch=100;
    void SetPair(hc::Pair p){
        pair=p;registered=true;enabled=1;
        tables.Bind(actor);tables.baseTable.clip=asset.Ptr();tables.faceTable.clip=0;
        Set(actor.actor,0x94,generation);Set(actor.actor,0xc0,identity);Set(actor.actor,0x180,look);
        Set(actor.skel,0x34,p.body.skeleton);Set(actor.skel,0x48,p.body.joints);Set(actor.hier,4,p.body.hierarchy);
        Set(donor.skel,0x34,p.source);Set(donor.skel,0x38,p.authored);Set(donor.hier,4,p.authored);
        Set(donor.skel,0x48,180u);Set(donor.skel,0x78,Address(donor.clipData));Set(donor.skel,0x94,96u);
        const hc::Layout target{192,192,8,2,0,3},source{208,208,10,3,0,4};
        Set(actor.hier,0x10,target);Set(donor.hier,0x10,source);
        Set(row,8,p.source);Set(row,12,p.body.skeleton);Set(row,0x18,Address(map));Set(row,0x38,std::uint16_t{});
        Set(row,0x3c,1.12f);Set(row,0x40,Address(masks));maskBits=1;
        for(unsigned offset:{0u,32u}){
            Set(masks,offset,Address(maskBits));Set(masks,offset+8,Id{3});Set(masks,offset+0x18,1u);
        }
        Set(actor.instance,0x28,Address(actor.skel));
    }
    void SetClip(Id sid){
        for(auto* item:{&asset,&exact}){
            item->SetTo(sid,pair.source,pair.authored,65535);
            Set(item->data,8,128u);Set(item->data,0xc,std::uint16_t{1});Set(item->data,0x14,0x30u);
        }
    }
    void Queue(Id sid,float phase){
        ++epoch;ar::ClearHistory(slot,true);
        auto& bound=ar::twinReceivers[slot];bound.gate=nullptr;bound.handle=0;
        bound.id=identity;bound.generation=generation;bound.look=look;bound.binding=epoch;
        ar::humanEpochs[slot]=epoch;ar::captureBindings[slot]=epoch;ar::ordinaryTwinActors[slot]=Address(actor.actor);
        Append(sid,phase,1,static_cast<std::int64_t>(ar::NowUs())-2000);
        ar::Permit(slot,Address(actor.actor),0,true,Count(),epoch,{},epoch);
    }
    void Append(Id sid,float phase,unsigned sequence,std::int64_t time){
        const unsigned words[]{0x20003,1,0x60007,pair.source,static_cast<unsigned>(sid),static_cast<unsigned>(sid>>32),
                               0,ar::U(phase),0x20004,0};
        ar::Table table{};std::vector<std::uint8_t> packet;
        Require(ar::BuildTable(words,10,table)&&ar::Encode(words,10,table,true,packet,true),"signed human clip program encoded");
        ar::human::Wrap(packet,pair.body);
        Require(ar::Store(slot,5,0,sequence,time,packet.data(),packet.size(),epoch),"signed human clip program stored");
    }
};
inline World* current{};
inline Id Row(Id,unsigned source,unsigned body){
    return current->registered&&source==current->pair.source&&body==current->pair.body.skeleton?Address(current->row):0;
}
inline Id Source(Id,unsigned source){return source==current->pair.source?Address(current->donor.skel):0;}
enum class Change {None,Recycle,Body,Deny};
inline bool Draw(World& w,Id sid,float phase,Change change=Change::None,unsigned capacity=32){
    std::array<unsigned,32> out;out.fill(0xddddddddu);const auto pristine=out;
    Job job{Address(out),capacity};
    auto skel=Address(w.actor.skel);
    const auto lookup=[&](unsigned source,Id clip){
        Require(source==w.pair.source&&clip==sid,"wire retains the requested source and SID");
        if(change==Change::Recycle)Set(w.actor.actor,0x94,generation+1);
        if(change==Change::Body)Set(w.actor.instance,0x28,Address(w.donor.skel));
        if(change==Change::Deny)ar::Deny(slot);
        return w.exact.Ptr();
    };
    const auto result=ar::TryReplay(slot,Address(skel),Address(job),Count(),w.epoch,0,lookup,true,nullptr,{Row,Source});
    if(!result){
        Require(!job.cursor&&out==pristine,"refusal leaves the native command buffer untouched");
        return false;
    }
    Id operand{};std::memcpy(&operand,out.data()+4,sizeof(operand));
    Require(job.cursor==10&&out[2]==0x60007&&operand==w.asset.Ptr()&&out[6]==0&&out[7]==ar::U(phase)&&out[8]==0x20004,
            "ordinary op 7 retained the actor-table asset, destination and phase through submit");
    return true;
}
inline void Run(){
    World world;current=&world;
    const auto previousEngine=nr_player_assets::engine;
    nr_player_assets::engine.lookup=r23_native_face_fixture::TableLookup;
    const auto previousImage=hc::retargetImage.exchange(Address(world.enabled)-standalone::retail::human_clip::RetargetEnabled);
    const bool oldMode=hc::stockMode.load(),oldOn=ar::on.exchange(true),oldHumans=ar::humans.exchange(true);
    auto ini=std::filesystem::absolute("build/human-clip-lookup-test.ini");
    const auto option=[&](const wchar_t* v,bool expected){
        Require(WritePrivateProfileStringW(L"NoReturnCoop",L"HumanClipLookup",v,ini.c_str())!=0,"write offline lookup option");
        hc::ReadLookupOption(ini.c_str());Require(hc::stockMode.load()==expected,"missing lookup selects stock and explicit non-stock values select strict");
    };
    option(L"stock",true);option(nullptr,true);option(L"strict",false);option(L"stock-extra",false);
    const auto path=std::filesystem::path(__FILE__).parent_path()/"fixtures/human-clip-operands.tsv";
    std::ifstream input(path);Require(input.good(),"open r359 clip and native operand oracle");
    char kind{};hc::Rig body{};unsigned draws{},complete{},samples{},operands{},expectedOps{},drawOps{},forward{},reverse{};
    std::map<std::pair<unsigned,unsigned>,unsigned> nativePairs;
    Id savedSid{};hc::Pair savedPair{};unsigned weightedCross{},weightedSame{},weightedReverse{};
    unsigned nativeCross{},nativeSame{};
    while(input>>kind){
        if(kind=='D'){
            Require(drawOps==expectedOps,"all previous program operands accounted for");
            unsigned frame{},done{};
            input>>frame>>body.skeleton>>body.hierarchy>>body.joints>>done>>expectedOps;
            Require(frame&&body&&(done||!expectedOps),"archived body and native completion");
            ++draws;complete+=done;nativeCross=nativeSame=drawOps=0;
        }else if(kind=='O'){
            Id sid{};unsigned source{},hierarchy{},dst{};float phase{};
            input>>sid>>source>>hierarchy>>dst>>phase;
            world.asset.SetTo(sid,source,hierarchy,65535);
            const auto address=world.asset.Ptr();
            const unsigned words[]{0x20003,dst+1,0x60007,0,static_cast<unsigned>(address),static_cast<unsigned>(address>>32),
                                   dst,ar::U(phase),0x20004,0};
            const auto stock=hc::ReadStock(words,[](Id at,auto& v){return nr_player_assets::Read(at,v);});
            const auto& op=stock.ops[0];
            Require(stock.native&&stock.count==1&&!stock.retargetOps&&op.asset.valid==7&&op.asset.clip==sid&&op.asset.source==source&&
                    op.asset.hierarchy==hierarchy&&op.slot==dst&&op.frame==phase,"independently decoded ordinary native operand");
            ++nativePairs[{source,body.skeleton}];++drawOps;++operands;
            if(hierarchy!=body.hierarchy)++nativeCross;else ++nativeSame;
        }else{
            Require(kind=='S',"recognized archive record");
            Id sid{};unsigned source{},authored{},dst{},consumer{};
            input>>sid>>source>>authored>>dst>>consumer;
            Require(sid&&source!=body.skeleton&&authored!=body.hierarchy&&dst<64&&(consumer==4||consumer==25),
                    "required archived actor-table miss");
            const hc::Pair pair{source,authored,body};world.SetPair(pair);world.SetClip(sid);
            hc::stockMode=false;world.Queue(sid,1.25f);Require(!Draw(world,sid,1.25f),"strict keeps each archived required miss");
            hc::stockMode=true;world.Queue(sid,1.25f);Require(Draw(world,sid,1.25f),"stock uses the proven ordered table direction");
            if(source==0x2696d0b4u){++forward;weightedCross+=nativeCross;weightedSame+=nativeSame;}
            else{++reverse;weightedReverse+=nativeSame;Require(!nativeCross,"reverse has no guest-native cross witness");}
            savedSid=sid;savedPair=pair;++samples;
        }
        Require(input.good(),"complete archived operands and samples");
    }
    Require(drawOps==expectedOps&&draws==15&&complete==14&&samples==34&&operands==173&&forward==32&&reverse==2&&
            weightedCross==155&&weightedSame==195&&weightedReverse==32&&nativePairs.size()==3,"r359 frozen population and both directions");
    const auto reset=[&]{world.SetPair(savedPair);world.SetClip(savedSid);world.Queue(savedSid,3.f);};
    const auto refused=[&]{Require(!Draw(world,savedSid,3.f),"invalid candidate remains on strict fallback");};
    auto unseen=savedPair;++unseen.body.skeleton;++unseen.body.hierarchy;
    world.SetPair(unseen);world.SetClip(savedSid);world.Queue(savedSid,3.f);world.registered=false;refused();
    reset();world.registered=false;refused();
    reset();Set(world.row,8,savedPair.body.skeleton);Set(world.row,12,savedPair.source);refused();
    reset();world.tables.baseTable.clip=0;refused(); // the exact result still has the right identity
    reset();world.tables.faceTable.clip=world.tables.baseTable.clip;world.tables.baseTable.clip=0;
    Require(Draw(world,savedSid,3.f),"a validated table on a bound layer can supply the clip");
    reset();Set(world.asset.item,0x18,savedSid+1);refused();
    reset();Set(world.asset.item,0x50,savedPair.source+1);refused();
    reset();world.enabled=0;refused();
    reset();Set(world.row,0x18,Id{});refused();
    reset();world.maskBits=0;refused();
    reset();Set(world.row,0x3c,-1.f);refused();
    reset();Set(world.asset.data,8,~0u);refused();
    reset();Set(world.actor.hier,0x10,std::uint16_t{65535});refused();
    reset();Set(world.donor.skel,0x94,~0u);refused();
    reset();Set(world.donor.skel,0x38,savedPair.authored+1);refused();
    reset();Require(!Draw(world,savedSid,3.f,Change::None,9),"final composed list fits the native capacity");
    for(auto change:{Change::Recycle,Change::Body,Change::Deny}){
        reset();Require(!Draw(world,savedSid,3.f,change),"life, receiving body and ownership rechecked before write");
    }
    namespace cont=standalone::continuity;
    // A busy snapshot writer forces the portable path. Pin the presentation
    // clock so the submitted phase is independent of fixture scheduling.
    reset();
    ar::ClearHistory(slot,true);
    world.Append(savedSid,10.f,1,1000000);
    world.Append(savedSid,12.f,2,1020000);
    nr_pose_snap::Node busy{};
    busy.actor=Address(world.actor.actor);busy.skeleton=Address(world.actor.skel);
    busy.hierarchy=Address(world.actor.hier);busy.generation=world.epoch;
    const auto oldNode=nr_pose_snap::nodes[slot].exchange(&busy);
    const auto oldEnabled=nr_pose_snap::enabled.exchange(true);
    AcquireSRWLockShared(&busy.writer);
    const auto submitAt=[&](Id target,float phase,unsigned sequence,cont::Commands expected){
        nr_enemy::segmented::RootClock clock{1000000,1020000,-static_cast<std::int64_t>(ar::NowUs()),target,
            [](Id time,Id){return static_cast<std::int64_t>(time);}};
        ar::Permit(slot,busy.actor,0,true,Count(),world.epoch,clock,world.epoch);
        standalone::human_layers::Trace trace{};trace.actor=busy.actor;
        auto* prior=standalone::human_layers::tracing.Set(&trace);
        const bool drawn=Draw(world,savedSid,phase);
        standalone::human_layers::tracing.Set(prior);
        const auto& result=trace.result;
        Require(drawn&&result.peer&&result.sequence==sequence&&!result.after&&!result.alpha&&
                !result.fallback&&result.decision.commands==expected,"single pick and submitted command provenance");
    };
    submitAt(1010000,11.f,1,cont::Commands::Interpolated);
    submitAt(1020000,12.f,2,cont::Commands::Direct);
    submitAt(1030000,13.f,2,cont::Commands::Advanced);
    ReleaseSRWLockShared(&busy.writer);
    nr_pose_snap::nodes[slot]=oldNode;nr_pose_snap::enabled=oldEnabled;
    std::cout<<"PASS r647 busy snapshot writer, command midpoint, direct endpoint and advanced phase\n";
    // A valid held program can fail at submission even after an earlier required miss.
    const auto probe=[&](unsigned cursor){
        standalone::human_layers::Trace trace{};
        trace.actor=Address(world.actor.actor);trace.result.required=true;
        auto* prior=standalone::human_layers::tracing.Set(&trace);
        std::array<unsigned,32> out{};
        Job job{Address(out),32};job.cursor=cursor;
        auto skel=Address(world.actor.skel);
        const auto lookup=[&](unsigned,Id){return world.exact.Ptr();};
        const auto drawn=ar::TryReplay(slot,Address(skel),Address(job),ar::enemyLastGood[slot].atMs,
                                       world.epoch,0,lookup,true,nullptr,{Row,Source});
        standalone::human_layers::tracing.Set(prior);
        Require(!drawn&&job.cursor==cursor,"refused retry leaves cursor intact");
        return trace.result.decision;
    };
    reset();Require(Draw(world,savedSid,3.f),"prime human retry");
    ar::permission[slot].until=0;
    const auto submission=probe(1);
    Require(submission.gap==unsigned(ar::HoldReason::Permit)&&submission.check==cont::HeldSubmit,
            "lapsed permit and held cursor refusal stay separate");
    world.registered=false;
    const auto resolution=probe(0);
    Require(resolution.gap==unsigned(ar::HoldReason::Permit)&&resolution.check==cont::HeldResolve,
            "same initial gap, failed held resolution");
    world.registered=true;
    ar::Permit(slot,Address(world.actor.actor),0,true,Count(),world.epoch,{},world.epoch);
    ar::ClearHistory(slot,true);
    const auto cleared=probe(0);
    Require(cleared.gap==unsigned(ar::HoldReason::Empty)&&cleared.check==cont::CacheStream&&
            cleared.receiver==slot+1&&cleared.epoch==world.epoch&&cleared.stream==submission.stream+1&&
            cleared.reset==((world.epoch<<32)|(Id(cleared.stream)<<4)|cont::Clear),
            "same receiver recorded exact clear revision and empty first gap");
    std::cout<<"PASS r647 held cursor, resolution and same-binding clear in native replay\n";
    reset();Require(Draw(world,savedSid,3.f),"clean fresh pose");
    ar::permission[slot].until=0;Set(world.actor.actor,0x94,generation+1);
    Require(!Draw(world,savedSid,3.f),"held pose cannot pass a recycled generation");
    ar::Deny(slot);ar::ClearHistory(slot,true);ar::ordinaryTwinActors[slot]=0;ar::humanEpochs[slot]=0;
    ar::captureBindings[slot]=0;ar::twinReceivers[slot].binding=0;
    std::ostringstream summary;hc::totals.Write(summary);
    for(const auto* reason:{"stock ordered map","strict hierarchy","unproven rig pair","wrong SID","wrong source",
                            "unreadable or invalid clip","source rig unavailable","pose dimensions","segment masks","joint map","translation scale"})
        Require(summary.str().find(reason)!=std::string::npos,"per-pair decision retained");
    ar::on=oldOn;ar::humans=oldHumans;hc::retargetImage=previousImage;hc::stockMode=oldMode;nr_player_assets::engine=previousEngine;
    current=nullptr;
    std::cout<<"PASS r364 human actor-table lookup, 34 archived required samples, 173 native operands, both directions and guarded submissions\n";
}
}
void HumanStockPlaybackTests(){human_stock_fixture::Run();}
