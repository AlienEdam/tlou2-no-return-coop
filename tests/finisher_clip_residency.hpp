#pragma once
#include "../src/paired_melee_assets.hpp"
#include "../src/terminal_tracks.hpp"
#include <map>

namespace finisher_clip_residency_tests {
namespace bank=standalone::paired_melee_assets;
namespace by=standalone::bystander;
namespace pose=standalone::clicker_pose;
namespace terminal=standalone::terminal_tracks;
using Id=std::uint64_t;
constexpr terminal::Pair Ellie{4785106002219962964ULL,17468643317872665465ULL};
constexpr terminal::Pair Joel{2687839718802675469ULL,14506105023408759001ULL};

struct Registry {
    std::map<std::string,unsigned> wants;
    bool mounted{};
    int WantNamed(const char* name){++wants[name];return 1;}
    int LoadedNamed(const char*)const{return mounted;}
    std::uintptr_t Resolve(Id clip,unsigned rig,unsigned imported,bool compatible=true)const{
        return bank::Resolve(rig,clip,[&](unsigned source,Id id)->std::uintptr_t{
            const auto p=bank::Package(id);
            return mounted&&p<bank::index::PackageCount&&wants.contains(bank::index::Names[p])&&source==imported?1:0;
        },[]{return std::uintptr_t{};},[&](auto){return compatible;});
    }
};
using Coordinates=std::array<float,4>; // x, y, z and yaw in degrees, translated to each encounter origin
struct Sample {unsigned wire;float ownerPhase,observerPhase;Coordinates ownerLocal,reference,owner;};
// The two recordings are independent. Each provides the other episode's phase-to-root fixture.
inline constexpr Sample episode100[]{
    {106,0.0000000f,0.0000000f,{-0.1897135f,-0.0631266f,0.6427207f,-179.9722915f},
     {0.0000000f,0.0000000f,0.0000000f,-139.9751805f},{-0.2680700f,-0.0631266f,-0.6141820f,40.0525280f}},
    {107,0.2220783f,0.2220783f,{-0.1357907f,0.0400734f,-0.2490613f,-179.9722955f},
     {0.0224600f,-0.0733356f,0.0374760f,-139.9751805f},{0.2866200f,-0.0332622f,0.1408690f,40.0525240f}},
    {108,0.3148724f,0.3148724f,{-0.1319862f,0.0532436f,-0.5690693f,-179.9722955f},
     {0.0223300f,-0.1170397f,0.0362550f,-139.9751805f},{0.4893800f,-0.0637960f,0.3871460f,40.0525240f}},
    {109,0.3422938f,0.3148724f,{-0.1385795f,0.0324164f,-0.6682593f,-179.9722955f},
     {0.0223300f,-0.1170397f,0.0362550f,-139.9751805f},{0.5582200f,-0.0846233f,0.4588620f,40.0525240f}},
};
inline constexpr Sample episode126[]{
    {134,0.0000000f,0.0000000f,{-0.2035548f,0.0000000f,0.6918026f,-179.9722938f},
     {0.0000000f,0.0000000f,0.0000000f,130.5309383f},{0.6580900f,0.0000000f,-0.2948610f,-49.4413555f}},
    {135,0.0000000f,0.0000000f,{-0.2007785f,0.0000000f,0.6379568f,-179.9722854f},
     {0.0000000f,0.0000000f,0.0000000f,130.5309383f},{0.6153600f,0.0000000f,-0.2619790f,-49.4413470f}},
    {136,0.0196489f,0.0196489f,{-0.1997133f,-0.0016117f,0.6253686f,-179.9722854f},
     {0.0001300f,0.0016117f,0.0000150f,130.5309383f},{0.6052300f,0.0000000f,-0.2545930f,-49.4413470f}},
    {137,0.0266158f,0.0266158f,{-0.1986545f,-0.0037794f,0.6118275f,-179.9722854f},
     {0.0000000f,0.0037794f,0.0000150f,130.5309383f},{0.5941200f,0.0000000f,-0.2465980f,-49.4413470f}},
    {138,0.0735352f,0.0735352f,{-0.2056698f,-0.0137777f,0.5385316f,-179.9722854f},
     {0.0001300f,0.0137777f,0.0001060f,130.5309383f},{0.5431000f,0.0000000f,-0.1935430f,-49.4413470f}},
    {139,0.0932312f,0.0932312f,{-0.1902486f,-0.0184841f,0.4521452f,-179.9722854f},
     {0.0000000f,0.0184841f,0.0001670f,130.5309383f},{0.4672900f,0.0000000f,-0.1490640f,-49.4413470f}},
    {140,0.1211020f,0.1211020f,{-0.1564616f,-0.0271263f,0.2887712f,-179.9722854f},
     {0.0042800f,0.0271263f,-0.0021060f,130.5309383f},{0.3254400f,0.0000000f,-0.0708470f,-49.4413470f}},
    {141,0.1894486f,0.1894486f,{-0.1324860f,-0.0563936f,-0.0789116f,-179.9722854f},
     {0.0044000f,0.0601511f,-0.0020910f,130.5309383f},{0.0305200f,0.0037575f,0.1498870f,-49.4413470f}},
    {142,0.1955797f,0.1955797f,{-0.1325910f,-0.0555449f,-0.1101570f,-179.9722854f},
     {0.0046400f,0.0617724f,-0.0021820f,130.5309383f},{0.0070800f,0.0062275f,0.1701810f,-49.4413470f}},
    {143,0.2226406f,0.2226406f,{-0.1359003f,-0.0543699f,-0.2519106f,-179.9722854f},
     {0.0051300f,0.0694294f,-0.0023960f,130.5309383f},{-0.0980200f,0.0150595f,0.2646020f,-49.4413470f}},
    {144,0.2483640f,0.2483640f,{-0.1336522f,-0.0521517f,-0.3506917f,-179.9722854f},
     {0.0056200f,0.0737486f,-0.0026710f,130.5309383f},{-0.1740700f,0.0215969f,0.3268120f,-49.4413470f}},
    {145,0.2612363f,0.2612363f,{-0.1313023f,-0.0517635f,-0.3949291f,-179.9722854f},
     {0.0058600f,0.0763178f,-0.0027470f,130.5309383f},{-0.2089800f,0.0245542f,0.3536980f,-49.4413470f}},
    {146,0.3314699f,0.3314699f,{-0.1346680f,-0.0511789f,-0.6342239f,-179.9722854f},
     {0.0114800f,0.1127233f,-0.0060430f,130.5309383f},{-0.3830500f,0.0615444f,0.5084680f,-49.4413470f}},
    {147,0.3452524f,0.3314699f,{-0.1388601f,-0.0459251f,-0.6765159f,-179.9722854f},
     {0.0114800f,0.1127233f,-0.0060430f,130.5309383f},{-0.4124700f,0.0667982f,0.5391380f,-49.4413470f}},
};
inline by::Pose WorldPose(Coordinates p){
    const auto half=p[3]*std::numbers::pi_v<float>/360.f;
    return {{p[0],p[1],p[2],1},{0,std::sin(half),0,std::cos(half)}};
}
inline by::Pose ClipAt(std::span<const Sample> donor,float phase){
    const auto it=std::lower_bound(donor.begin(),donor.end(),phase,[](const auto& s,float at){return s.ownerPhase<at;});
    if(it==donor.begin())return WorldPose(it->ownerLocal);
    if(it==donor.end())return WorldPose(donor.back().ownerLocal);
    const auto& a=*(it-1);
    const auto t=(phase-a.ownerPhase)/(it->ownerPhase-a.ownerPhase);
    Coordinates v{};
    for(unsigned i=0;i<v.size();++i)v[i]=a.ownerLocal[i]+t*(it->ownerLocal[i]-a.ownerLocal[i]);
    return WorldPose(v);
}
inline void Replay(unsigned episode,std::span<const Sample> rows,std::span<const Sample> donor,const Registry& banks){
    const auto origin=ClipAt(donor,0);
    const auto inverse=by::Solve(WorldPose({}),origin);
    by::ClipRoot root;
    unsigned draws{};float worstDistance{},worstYaw{};
    for(const auto& s:rows){
        pose::Demand d{pose::Role::Finisher,Ellie[0],1,s.observerPhase,2.5f,7,episode,s.wire,true};
        bool missing{};
        const auto drawn=pose::DrawRole(d,0x9a018a16,[&](unsigned rig,Id clip){
            return pose::ResolvedClip{banks.Resolve(clip,rig,0xaa644c88),121};
        },[&](const auto& next){return pose::SameStage(d,next);},[&](const auto& words,pose::ClipFrame frame){
            Check(words[2]==0x00060007&&words[3]==0x9a018a16&&words[4]==1,"observer emitted the selected owner clip on its receiver rig");
            by::Pose out{};
            const auto align=[&](float t,by::Pose& native){
                // Retail's aligned channel returns the root advance twice; supply that channel from the held-out run.
                const auto delta=by::Compose(inverse,ClipAt(donor,t));
                native=by::Compose(origin,by::Compose(delta,delta));return true;
            };
            Check(root.World(WorldPose(s.reference),frame.index/(frame.count-1),align,out),"resident role evaluated against the signed host reference");
            const auto want=WorldPose(s.owner);
            const auto dx=out.position[0]-want.position[0],dy=out.position[1]-want.position[1],dz=out.position[2]-want.position[2];
            const auto distance=std::sqrt(dx*dx+dy*dy+dz*dz),yaw=by::Degrees(by::Yaw(out)-by::Yaw(want));
            Check(distance<=.30f&&yaw<=15.f,"observer finisher root and yaw meet the scorer limits");
            worstDistance=(std::max)(worstDistance,distance);worstYaw=(std::max)(worstYaw,yaw);++draws;
            return std::uintptr_t{1};
        },missing);
        Check(drawn&&!missing,"first contact through release drew the signed player's finisher");
    }
    std::cout<<"Finisher episode "<<episode<<" owner clip "<<Ellie[0]<<" draws "<<draws<<"/"<<rows.size()
             <<" max root m "<<worstDistance<<" yaw deg "<<worstYaw<<" (cross-episode clip fixture)\n";
}
// r317 run 2, PC1 owner. Inputs are the owner's sampled locators. Targets are
// independent completed-rig captures at entry and release. The zero-phase
// replay tests the brief stationary opening, not a simulated observer draw.
inline void RecordedTerminalAnchors(){
    struct Row {Id wire,frame;terminal::Pair clips;by::Roots source,entryDraw,releaseDraw;};
    const Row rows[]{
        {9, 22430, {10379155562923261742ULL, 12768149704274710631ULL},
         by::Roots{by::Pose{{-414.336273f,-13.8010387f,-55.3498268f,1.0f},{0.0f,-0.796883166f,0.0f,0.604133427f}}, by::Pose{{-415.095886f,-13.7210054f,-55.7748299f,1.0f},{0.0f,0.604133308f,0.0f,0.796883285f}}},
         by::Roots{by::Pose{{-414.336273f,-13.8010387f,-55.3498268f,1.0f},{0.0f,-0.796883404f,0.0f,0.604133189f}}, by::Pose{{-415.096893f,-13.7210054f,-55.771843f,1.0f},{0.0f,0.604133308f,0.0f,0.796883285f}}},
         by::Roots{by::Pose{{-414.568909f,-13.7858162f,-55.419754f,1.0f},{0.0f,-0.796883345f,0.0f,0.604133248f}}, by::Pose{{-415.218353f,-13.7863035f,-55.7931328f,1.0f},{0.0f,0.604133308f,0.0f,0.796883285f}}}},
        {45, 39996, {11531136798680099091ULL, 17790744625084183350ULL},
         by::Roots{by::Pose{{6.34423113f,2.10446835f,-225.145828f,1.0f},{0.0f,-0.0113761527f,0.0f,0.999935269f}}, by::Pose{{6.1280098f,2.08409238f,-224.453629f,1.0f},{0.0f,-0.0113761555f,0.0f,0.999935269f}}},
         by::Roots{by::Pose{{6.34423113f,2.10446835f,-225.145828f,1.0f},{0.0f,-0.0113761527f,0.0f,0.999935269f}}, by::Pose{{6.13097572f,2.08409238f,-224.44989f,1.0f},{0.0f,-0.0113761565f,0.0f,0.999935269f}}},
         by::Roots{by::Pose{{6.35059738f,2.1045804f,-225.127228f,1.0f},{0.0f,-0.0113761527f,0.0f,0.999935269f}}, by::Pose{{6.13240004f,2.09317994f,-224.438522f,1.0f},{0.0f,-0.0113761555f,0.0f,0.999935269f}}}},
        {288, 47975, {2390677971123262123ULL, 14277101488118004634ULL},
         by::Roots{by::Pose{{22.25424f,2.33429074f,-258.35849f,1.0f},{0.0f,0.223223969f,0.0f,0.974767208f}}, by::Pose{{22.1939545f,2.33684754f,-257.690216f,1.0f},{0.0f,0.974767148f,0.0f,-0.223224014f}}},
         by::Roots{by::Pose{{22.25424f,2.33429074f,-258.35849f,1.0f},{0.0f,0.223223969f,0.0f,0.974767208f}}, by::Pose{{22.2137146f,2.33684754f,-257.668274f,1.0f},{0.0f,0.974767148f,0.0f,-0.223224014f}}},
         by::Roots{by::Pose{{22.3031521f,2.33329225f,-258.325439f,1.0f},{0.0f,0.223223969f,0.0f,0.974767208f}}, by::Pose{{22.2246475f,2.33684754f,-257.655334f,1.0f},{0.0f,0.974767148f,0.0f,-0.223224014f}}}}
    };
    for(const auto& row:rows){
        by::Frame frame{};frame.sequence=row.wire;frame.move.solved=true;frame.move.victim=1;
        frame.move.ticket.allocation=1;frame.move.ticket.generation={14,18};frame.move.clips=row.clips;
        by::PlacedPhases seen{};seen.sampledFrame=row.frame;
        for(unsigned i=0;i<2;++i)seen.Observe(i,1,row.clips[i],0,row.source[i]);
        Check(terminal::Matches(row.clips)&&by::UseDisplayedTerminal(frame,seen,{0,0},3,true),"both signed owner roles survived acquisition");
        for(unsigned i=0;i<2;++i)for(const auto* expected:{&row.entryDraw[i],&row.releaseDraw[i]}){
            const auto& input=frame.terminalRoles->world[i];
            Check(standalone::pair_alignment::SamePlayerPose(input,*expected,.09f,.99144486f),"owner input bounded by independently completed entry and release rig");
        }
        frame.terminalRoles.reset();
        Check(!by::UseDisplayedTerminal(frame,seen,{0,-1},3,true)&&!frame.terminalRoles,"absent infected layer stays unmeasured");
        Check(!by::UseDisplayedTerminal(frame,seen,{0,0},1,true)&&!by::UseDisplayedTerminal(frame,seen,{0,0},3,false),
              "one displayed role or an unregistered target cannot supply a pair");
    }
    std::puts("PASS r320 runner wires 9 45 288 owner anchor replay against twelve independently captured role draws");
}

inline void Run(){
    RecordedTerminalAnchors();
    namespace appearance=native_join::appearance;
    appearance::PartnerAnimationBanks host,guest;Registry onJoel,onEllie;
    const auto valid=[]{return true;};
    const auto noFace=[](std::string_view)->const tw_face_stream::Bank*{return nullptr;};
    Check(host.Poll(0x1b8811323cbfdd13ULL,1,onJoel,valid,noFace)&&guest.Poll(0x75dbb2fe9cc07dfeULL,1,onEllie,valid,noFace),
          "the two observers use the archived peer outfits");
    Check(onJoel.wants.contains("anim-melee-ellie-t2")&&!onJoel.wants.contains("anim-melee-joel-t2")&&
          onEllie.wants.contains("anim-melee-joel-t2")&&!onEllie.wants.contains("anim-melee-ellie-t2"),
          "each observer requested the peer's catalogue package");
    const auto available=[&](unsigned i,Id clip){return onJoel.Resolve(clip,i?0x2696d0b4:0x9a018a16,i?0x2696d0b4:0xaa644c88);};
    Check(terminal::Matches(Ellie)&&std::string_view(terminal::MissingRole(Ellie,available))=="finisher player role clip unavailable on observer",
          "a retained but cold package cannot start a signed finisher");
    onJoel.mounted=onEllie.mounted=true;
    Check(!terminal::MissingRole(Ellie,available)&&!terminal::MissingRole(Joel,[&](unsigned i,Id clip){
        return onEllie.Resolve(clip,i?0x2696d0b4:0x62a02cc0,i?0x2696d0b4:0x62a02cc0);
    }),"both role assets resolve on each observer in its own package");
    Check(std::string_view(terminal::MissingRole(Ellie,[&](unsigned i,Id clip){return !i&&available(i,clip);}))==
          "finisher infected role clip unavailable on observer"&&!onJoel.Resolve(Ellie[0],0x9a018a16,0xaa644c88,false),
          "an absent victim track or an incompatible donor hierarchy refuses playback");
    Check(bank::Resolve(9,Ellie[0],[](unsigned,Id){return 1;},[]{return 2;},[](auto art){return art==2;})==2,
          "an exact lookup on a wrong hierarchy allows the compatible actor-table import");
    Replay(100,episode100,episode126,onJoel);Replay(126,episode126,episode100,onJoel);
    by::Stage stage{};stage.action=1117;stage.stage=stage.ticket.allocation=1206;stage.target={7,8,9,0};
    stage.ticket.generation={76984,76984};stage.clips=Ellie;stage.solved=true;stage.victim=1;
    auto next=stage;next.stage=next.ticket.allocation=1208;
    Check(by::ContinuedFinisher(stage,next),"a fresh stage can retain its verified finisher attachment");
    ++next.ticket.generation[0];Check(!by::ContinuedFinisher(stage,next),"a recycled controller fences the continuation");
    next=stage;--next.stage;Check(!by::ContinuedFinisher(stage,next),"a reordered stage cannot regain the attachment");
    unsigned kb{};for(const auto& [name,n]:onJoel.wants){Check(n==1,"one want per catalogue package");for(unsigned i=0;i<bank::index::PackageCount;++i)if(name==bank::index::Names[i])kb+=bank::index::Kilobytes[i];}
    Check(kb==46996&&bank::Banks.kilobytes==59240,"both the Ellie load and the retained cross-outfit maximum fit the peer bank budget");
    std::puts("PASS r314 partner melee packages, observer finisher role refusals and scored runner episodes 100 and 126");
}
}
