#pragma once
// Included in the native playback fixture TU so these draws use the shipped r97 job.
namespace r23_native_face_fixture {
namespace ar=nr_replay;
namespace ac=nr_census;
constexpr unsigned slot=ar::RemotePlayerSlot;
constexpr std::uint64_t JesseLook=0x38d0ce9f2b6359ecULL,EllieLook=0x973b10e1bc98ab63ULL;
constexpr std::uint64_t Ambient=0x041fef1b8c3899d5ULL,UneasyChunk=0x1b4cd133d23c05e0ULL;
constexpr std::uint64_t TommyNeutral=0x94f9e9d302db6799ULL,Grip=0x6509ece60e63864fULL;
constexpr unsigned Jesse=0x2b99c2fa,JesseFace=0xb7cededd,Extra=0x44e343c6,ExtraFace=0xaace07c9;
constexpr unsigned Ellie=0xaa644c88,EllieFace=0x5abe1b4c,SharedAbby=0x4f0cc758,AbbyFace=0xc1cca4f4;
struct Clip {
    std::array<unsigned char,128> item{},data{};
    void SetTo(std::uint64_t sid,unsigned source,unsigned hier,std::uint16_t frames){
        Set(item,nr_player_face::ItemName,sid);Set(item,nr_player_face::ItemSource,source);
        Set(item,ar::ClipData,Address(data));Set(data,ar::HierarchyId,hier);Set(data,0x22,frames);
    }
    std::uintptr_t Ptr(){return Address(item);}
};
struct NativeTable {std::uintptr_t type{0x111111u},clip{};unsigned calls{};};
inline void* __fastcall TableLookup(std::uintptr_t address,void* out,std::uint64_t){
    auto& table=*reinterpret_cast<NativeTable*>(address);
    ++table.calls;std::memcpy(static_cast<unsigned char*>(out)+16,&table.clip,sizeof(table.clip));return out;
}
struct Tables {
    std::array<unsigned char,64> entries{},base{},facial{};
    NativeTable baseTable{},faceTable{};
    void Bind(LocalRig& r){
        Set(r.control,0x20,2u);Set(r.control,0x28,Address(entries));
        Set(entries,0,std::uint64_t{0x9a7ce19baa54c278});Set(entries,8,Address(base));
        Set(entries,32,std::uint64_t{0x121212});Set(entries,40,Address(facial));
        Set(base,0x10,Address(baseTable));Set(facial,0x10,Address(faceTable));
    }
};
struct Draw {
    bool rendered{};unsigned used{};std::array<std::uint32_t,64> words{};
    std::uintptr_t ClipAt(unsigned offset)const{
        if(offset+6>used||ac::CmdOp(words[offset])!=ac::OpClip)return 0;
        std::uintptr_t value{};std::memcpy(&value,words.data()+offset+2,sizeof(value));return value;
    }
};
template<class Lookup>
Draw Play(LocalRig& receiver,ar::human::Rig body,std::uint64_t look,std::uint64_t sid,
          unsigned source,float frame,Lookup&& lookup,bool addToBody=true){
    static std::uint64_t sequence=0xe230;
    const auto epoch=++sequence;
    Set(receiver.actor,0x180,look);Set(receiver.skel,0x34,body.skeleton);
    Set(receiver.skel,0x48,body.joints);Set(receiver.hier,4,body.hierarchy);
    ar::ClearHistory(slot,true);ar::humanEpochs[slot]=epoch;
    std::vector<std::uint32_t> graph{ac::MakeCmd(ac::OpHeader,2),addToBody?2u:1u};
    const auto clip=[&](std::uint64_t name,unsigned ns,unsigned dst,float at){
        graph.insert(graph.end(),{ac::MakeCmd(ac::OpClip,6),ns,static_cast<unsigned>(name),
            static_cast<unsigned>(name>>32),dst,ar::U(at)});
    };
    if(addToBody)clip(Grip,SharedAbby,0,0.f);
    clip(sid,source,addToBody?1u:0u,frame);
    if(addToBody)graph.insert(graph.end(),{ac::MakeCmd(ac::OpBlend,6),0,1,0,1,ar::U(.625f)});
    graph.insert(graph.end(),{ac::MakeCmd(ac::OpTerm,2),0});
    ar::Table names{};std::vector<std::uint8_t> payload;
    const auto n=static_cast<std::uint32_t>(graph.size());
    Require(ar::BuildTable(graph.data(),n,names)&&ar::Encode(graph.data(),n,names,true,payload,true),
        "native player face fixture encodes the owner's real portable graph");
    ar::human::Wrap(payload,body);
    const auto now=Count();
    Require(ar::Store(slot,77,2,1,static_cast<std::int64_t>(ar::NowUs())-3000,payload.data(),payload.size(),epoch,4),
        "face fixture stores the current owner's original signed-channel payload format");
    ar::Permit(slot,Address(receiver.actor),0,true,now,epoch,{},epoch);
    Draw draw;Job job{Address(draw.words)};auto skel=Address(receiver.skel);
    draw.rendered=ar::TryReplay(slot,Address(skel),Address(job),now,epoch,0,lookup,true)!=0;
    draw.used=job.cursor;
    ar::Deny(slot);
    return draw;
}
inline std::uintptr_t clockActor{};inline std::uint64_t bodyStamp{},gapStamp{};
inline std::uint64_t __fastcall BodyClock(std::uintptr_t actor){return actor==clockActor?bodyStamp:0;}
inline std::uint64_t __fastcall GapClock(std::uintptr_t actor){return actor==clockActor?gapStamp:0;}
template<class Lookup> void Timeline(LocalRig& peer,Clip& jesse,Lookup& lookup){
    constexpr std::uint64_t epoch=0xa238520;
    const ar::human::Rig rig{Jesse,JesseFace,304};
    Set(peer.actor,0x180,JesseLook);Set(peer.skel,0x34,Jesse);Set(peer.skel,0x48,304u);Set(peer.hier,4,JesseFace);
    ar::ClearHistory(slot,true);ar::humanEpochs[slot]=epoch;
    const auto base=static_cast<std::int64_t>(ar::NowUs())-90000;
    const auto feed=[&](unsigned seq,std::int64_t capture,float frame){
        const std::uint32_t graph[]{ac::MakeCmd(ac::OpHeader,2),1,ac::MakeCmd(ac::OpClip,6),
            Ellie,static_cast<unsigned>(Ambient),static_cast<unsigned>(Ambient>>32),0,ar::U(frame),ac::MakeCmd(ac::OpTerm,2),0};
        ar::Table names{};std::vector<std::uint8_t> wire;
        Require(ar::BuildTable(graph,10,names)&&ar::Encode(graph,10,names,true,wire,true),"two-sample native face encoding");
        ar::human::Wrap(wire,rig);
        Require(ar::Store(slot,97,2,seq,capture,wire.data(),wire.size(),epoch,31),"two successive facial endpoints enter the same signed action");
    };
    feed(1,base,1292.f);feed(2,base+40000,1295.f);
    const auto now=Count();
    clockActor=Address(peer.actor);bodyStamp=base+40000;gapStamp=bodyStamp+33333;
    const auto oldRoot=ar::playerRootTime.exchange(BodyClock),oldGap=ar::playerGapTime.exchange(GapClock);
    const auto held=ar::playerHoldLastGood.exchange(true);
    ar::Permit(slot,clockActor,0,true,now,epoch,{},epoch);
    const auto render=[&]{
        Draw d;Job job{Address(d.words)};auto skel=Address(peer.skel);
        d.rendered=ar::TryReplay(slot,Address(skel),Address(job),now,epoch,0,lookup,true)!=0;
        d.used=job.cursor;return d;
    };
    auto drew=render();
    Require(drew.ClipAt(2)==jesse.Ptr()&&ar::F(drew.words[7])==1846.f,
        "two observed forward Ellie phases continue to, and stop at, the actual Jesse variant's final native frame");
    const auto enabled=nr_pose_snap::enabled.exchange(true);
    nr_pose_snap::Node node;node.actor=clockActor;node.skeleton=Address(peer.skel);node.hierarchy=Address(peer.hier);node.generation=epoch;
    const auto priorNode=nr_pose_snap::nodes[slot].exchange(&node);
    gapStamp=bodyStamp;drew=render();
    Require(drew.ClipAt(2)==jesse.Ptr()&&std::abs(ar::F(drew.words[7])-1295.f/1296.f*1846.f)<.002f&&node.key[0].sequence==2,
        "the authenticated endpoint stores its own normalized pose after a projected draw");
    ar::Deny(slot);drew=render();
    Require(drew.rendered&&ac::CmdOp(drew.words[2])==0x21,
        "a same-look lease gap holds the completed native facial endpoint");
    Set(peer.actor,0x180,EllieLook);drew=render();
    Require(!drew.rendered&&!drew.used,
        "the same actor address, generation and physical rig cannot hold the old face after its look changed");
    nr_pose_snap::nodes[slot]=priorNode;nr_pose_snap::enabled=enabled;
    ar::playerHoldLastGood=held;ar::playerRootTime=oldRoot;ar::playerGapTime=oldGap;
}
inline void Run(){
    const auto enabled=ar::on.exchange(true),humans=ar::humans.exchange(true);
    const auto fallback=ar::playerFallback.exchange(true),hold=ar::playerHoldLastGood.exchange(false);
    const auto snapshots=nr_pose_snap::enabled.exchange(false);
    const auto rootClock=ar::playerRootTime.exchange(nullptr);
    const auto engine=nr_player_assets::engine;nr_player_assets::engine.lookup=TableLookup;
    const auto previousEpoch=ar::humanEpochs[slot].load();
    LocalRig peer,primary;Tables tables;tables.Bind(peer);
    Clip grip,donor,shown,wrong,silent;
    grip.SetTo(Grip,SharedAbby,AbbyFace,1);
    const ar::human::Rig festival{Jesse,JesseFace,304},ellie{Ellie,EllieFace,322};
    Set(primary.actor,0x180,EllieLook);
    auto globals=[&](unsigned ns,std::uint64_t name)->std::uintptr_t{
        if(name==Grip&&ns==SharedAbby)return grip.Ptr();
        if(name==Ambient&&ns==Ellie)return donor.Ptr();
        if(name==Ambient&&ns==Jesse)return shown.Ptr();
        return 0;
    };
    donor.SetTo(Ambient,Ellie,EllieFace,1297);shown.SetTo(Ambient,Jesse,JesseFace,1847);
    auto draw=Play(peer,festival,JesseLook,Ambient,Ellie,648.f,globals);
    Require(draw.rendered&&draw.used==22&&draw.ClipAt(2)==grip.Ptr()&&draw.ClipAt(8)==shown.Ptr()&&
        ar::F(draw.words[13])==923.f,"Jesse uses his playable face and the same normalized phase while the foreign Ellie definition is loaded");
    draw=Play(primary,ellie,EllieLook,Ambient,Ellie,648.f,globals);
    Require(draw.ClipAt(8)==donor.Ptr()&&ar::F(draw.words[13])==648.f,
        "rebinding the actual receiver to Ellie selects her exact source and preserves her absolute phase");
    draw=Play(peer,festival,JesseLook,Ambient,Jesse,923.f,globals);
    Require(draw.ClipAt(8)==shown.Ptr()&&ar::F(draw.words[13])==923.f,"same-character native clip and phase are identical");

    Clip optional;optional.SetTo(Ambient,Extra,ExtraFace,1847);
    const auto optionalFirst=[&](unsigned ns,std::uint64_t name){
        return name==Ambient&&ns==Extra?optional.Ptr():globals(ns,name);
    };
    draw=Play(peer,festival,JesseLook,Ambient,Extra,19.f,optionalFirst);
    Require(draw.ClipAt(8)==shown.Ptr(),"the optional Jesse NPC face cannot replace the playable Jesse head even with the same clip name");
    draw=Play(peer,{Extra,ExtraFace,199},JesseLook,Ambient,Extra,19.f,optionalFirst);
    Require(draw.ClipAt(8)==optional.Ptr(),"the same optional face is valid on its own actual bound rig");

    shown.SetTo(UneasyChunk,Jesse,JesseFace,31);wrong.SetTo(UneasyChunk,Jesse,ExtraFace,31);
    tables.baseTable.clip=wrong.Ptr();tables.faceTable.clip=shown.Ptr();
    auto wrongGlobal=[&](unsigned ns,std::uint64_t name){
        return name==UneasyChunk&&ns==Jesse?wrong.Ptr():globals(ns,name);
    };
    draw=Play(peer,festival,JesseLook,UneasyChunk,Jesse,17.f,wrongGlobal);
    Require(draw.ClipAt(8)==shown.Ptr()&&ar::F(draw.words[13])==17.f&&tables.baseTable.calls&&tables.faceTable.calls,
        "loaded exact and base guesses with a foreign hierarchy fail before the bound stock layer supplies the real streamed Jesse clip");
    tables.faceTable.clip=0;tables.baseTable.clip=0;
    draw=Play(peer,festival,JesseLook,UneasyChunk,Jesse,17.f,wrongGlobal);
    Require(draw.rendered&&draw.ClipAt(2)==grip.Ptr()&&draw.used==18&&ac::CmdOp(draw.words[8])==ac::OpEmpty&&
        ac::CmdOp(draw.words[10])==ac::OpBlend&&draw.words[12]==0&&ar::F(draw.words[15])==0.f,
        "a foreign-only facial layer contributes zero and the original working body draws");
    draw=Play(peer,festival,JesseLook,UneasyChunk,Jesse,17.f,wrongGlobal,false);
    Require(!draw.rendered&&!draw.used,"a required foreign facial producer returns the whole untouched job to native");
    ar::playerFallback=false;draw=Play(peer,festival,JesseLook,UneasyChunk,Jesse,17.f,wrongGlobal);
    Require(!draw.rendered&&!draw.used,"disabling missing-layer fallback honors the normal native-job refusal");
    ar::playerFallback=true;
    draw=Play(peer,festival,0xfefefefeULL,UneasyChunk,Jesse,17.f,wrongGlobal);
    Require(draw.rendered&&ac::CmdOp(draw.words[8])==ac::OpEmpty,"an unknown receiver look cannot prove a known facial asset");
    const auto afterSwap=[&](unsigned ns,std::uint64_t name){
        if(name==Ambient){Set(peer.actor,0x180,EllieLook);return shown.Ptr();}
        return globals(ns,name);
    };
    shown.SetTo(Ambient,Jesse,JesseFace,1847);
    draw=Play(peer,festival,JesseLook,Ambient,Jesse,19.f,afterSwap);
    Require(!draw.rendered&&!draw.used,"a receiving look changed inside the native resolver cannot commit a stale facial job");
    Timeline(peer,shown,globals);

    constexpr auto tommy=0x8f4dda62u,tommyHierarchy=0xd246f7b5u;
    constexpr auto tommyLook=0x0002ac1221e074b5ULL;
    silent.SetTo(TommyNeutral,tommy,tommyHierarchy,1);
    const auto tommyLookup=[&](unsigned ns,std::uint64_t name){
        return ns==tommy&&name==TommyNeutral?silent.Ptr():globals(ns,name);
    };
    draw=Play(peer,{tommy,tommyHierarchy,312},tommyLook,TommyNeutral,tommy,0.f,tommyLookup);
    Require(draw.ClipAt(2)==grip.Ptr()&&draw.ClipAt(8)==silent.Ptr(),
        "the observed Tommy stock list keeps shared-Abby pistol-grip retargeting and Tommy's exact neutral facial pose");
    constexpr std::uint64_t eye=0x45ae60e281f552cfULL;
    Clip eyes;eyes.SetTo(eye,SharedAbby,AbbyFace,9);
    const auto stockEye=[&](unsigned ns,std::uint64_t name){
        return name==eye&&ns==SharedAbby?eyes.Ptr():tommyLookup(ns,name);
    };
    draw=Play(peer,{tommy,tommyHierarchy,312},tommyLook,eye,SharedAbby,4.f,stockEye);
    Require(draw.ClipAt(8)==eyes.Ptr()&&ar::F(draw.words[13])==4.f,
        "Tommy's observed nine-frame shared-Abby eye retarget retains the original pointer despite its different facial hierarchy");
    eyes.SetTo(eye,SharedAbby,ExtraFace,9);
    draw=Play(peer,{tommy,tommyHierarchy,312},tommyLook,eye,SharedAbby,4.f,stockEye);
    Require(!draw.ClipAt(8),"the actual recipient and donor do not authorize a different nine-frame eye hierarchy");
    // Same physical actor, generation and hierarchy, different look. Both the
    // endpoint cache and gap pose must relinquish the old face before reuse.
    nr_pose_snap::Node pose;pose.actor=Address(peer.actor);pose.skeleton=Address(peer.skel);
    pose.hierarchy=Address(peer.hier);pose.generation=13;pose.look=JesseLook;
    pose.key[0]={12,2};pose.key[1]={17,3};pose.gap.source=12;
    const auto oldNode=nr_pose_snap::nodes[slot].exchange(&pose);
    nr_pose_snap::enabled=true;
    {
        nr_pose_snap::Access access;
        Require(access.Lock(slot,pose.actor,pose.skeleton,pose.hierarchy,13,nr_pose_snap::stats[0],&JesseLook)&&
            access.Find({12,2})==0&&pose.gap.source,"an unchanged bound look keeps its already solved endpoint and gap pose");
    }
    {
        nr_pose_snap::Access access;
        Require(access.Open(slot,pose.actor,pose.skeleton,pose.hierarchy,13,0,22,nr_pose_snap::stats[0],&EllieLook)&&
            access.Find({12,2})<0&&access.Find({17,3})<0&&!pose.gap.source,
            "a new receiver look on the same allocation cannot reuse solved native output from the previous face");
    }
    nr_pose_snap::nodes[slot]=oldNode;
    ar::ClearHistory(slot,true);ar::humanEpochs[slot]=previousEpoch;nr_player_assets::engine=engine;
    ar::playerRootTime=rootClock;nr_pose_snap::enabled=snapshots;ar::playerHoldLastGood=hold;
    ar::playerFallback=fallback;ar::humans=humans;ar::on=enabled;
}
}
void R23NativePlayerFacePlayback(){r23_native_face_fixture::Run();}
