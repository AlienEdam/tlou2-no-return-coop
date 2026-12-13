// r43 offline checks of the AnimCmdList translation rules (anim_census_core.hpp, ported from Twelve Weeks anim-tx.cpp).
// No game process. Prints one JSON line; exit code 1 on any failure.
#include "../src/lib/method6/enemy/anim_census_core.hpp"
#include <cstdio>
#include <string_view>
#include <vector>

using namespace nr_census;
static unsigned checks=0,failures=0;
static void Check(bool ok,const char* what){++checks;if(!ok){++failures;std::printf("FAIL: %s\n",what);}}
static void Put64(std::vector<std::uint32_t>& v,std::uint64_t x){v.push_back(static_cast<std::uint32_t>(x));v.push_back(static_cast<std::uint32_t>(x>>32));}
static std::uint64_t Get64(const std::uint32_t* p){return static_cast<std::uint64_t>(p[0])|(static_cast<std::uint64_t>(p[1])<<32);}
static void Header(std::vector<std::uint32_t>& v,std::uint32_t slots){v.push_back(MakeCmd(OpHeader,2));v.push_back(slots);}
static void Term(std::vector<std::uint32_t>& v){v.push_back(MakeCmd(OpTerm,2));v.push_back(0);}
static void Clip(std::vector<std::uint32_t>& v,std::uint64_t pointer,std::uint32_t slot){v.push_back(MakeCmd(OpClip,6));v.push_back(0);Put64(v,pointer);v.push_back(slot);v.push_back(0x3f000000u);}
static void Empty(std::vector<std::uint32_t>& v,std::uint32_t slot){v.push_back(MakeCmd(OpEmpty,2));v.push_back(slot);}
static void Blend(std::vector<std::uint32_t>& v){v.push_back(MakeCmd(OpBlend,6));v.push_back(0);v.push_back(1);v.push_back(0);v.push_back(1);v.push_back(0x3f000000u);}
static void Plugin(std::vector<std::uint32_t>& v,std::uint64_t sid,std::uint32_t size){
    v.push_back(MakeCmd(OpPlugin,size));v.push_back(0xdeadbeef);Put64(v,sid);v.push_back(7);v.push_back(7);
    for(std::uint32_t i=6;i<size;++i)v.push_back(0xA0000000u+i);}
static Result Run(const std::vector<std::uint32_t>& in,std::vector<std::uint32_t>& out,Subject subject=Subject::Player){
    out.assign(MaxDwords,0);
    return Translate(in.data(),static_cast<std::uint32_t>(in.size()),out.data(),[](std::uint64_t p,std::uint64_t& id,std::uint32_t& skel){
        if(p==0x1000){id=0x1111222233334444ULL;skel=0x55;return true;}return false;},subject);
}
int main(){
    std::vector<std::uint32_t> in,out;
    // 1 plain list: clip named in place (d2:d3 = nameId, d1 = the clip's own skeleton id)
    in.clear();Header(in,2);Clip(in,0x1000,0);Empty(in,1);Blend(in);Term(in);
    auto r=Run(in,out);
    Check(r.skip==Skip::None,"plain translated");Check(r.outDwords==18,"plain size");Check(Get64(&out[4])==0x1111222233334444ULL,"clip nameId");
    Check(out[3]==0x55,"clip skeleton id in d1");Check(out[6]==0,"clip slot kept");Check(r.clips==1&&r.blends==1&&r.slots==2,"plain counters");
    // 2 unnamed clip -> empty pose into the same slot
    in.clear();Header(in,2);Clip(in,0x2000,1);Term(in);r=Run(in,out);
    Check(r.skip==Skip::None&&r.unnamedClips==1,"unnamed clip translated");Check(out[2]==MakeCmd(OpEmpty,2)&&out[3]==1,"unnamed clip -> empty same slot");
    Check(r.outDwords==6,"unnamed clip size");
    // A named intermediate can coexist with an anonymous final base. An
    // export observes that slot and would not repair the lost body.
    in.clear();Header(in,2);Clip(in,0x1000,1);Clip(in,0x2000,0);
    in.insert(in.end(),{MakeCmd(Op22,4),0,0x1234,0x5678});Term(in);
    r=Run(in,out,Subject::Enemy);
    Check(r.skip==Skip::UnnamedOutput&&r.outDwords==0&&r.unnamedClips==1,"refuse anonymous published enemy base");
    Check(Run(in,out,Subject::Player).skip==Skip::None,"legacy player with anonymous base");
    in.resize(in.size()-2);Clip(in,0x1000,0);Term(in);
    Check(Run(in,out,Subject::Enemy).skip==Skip::None,"later named base remains publishable");
    in.clear();Header(in,2);Clip(in,0x1000,0);Clip(in,0x2000,1);Term(in);
    Check(Run(in,out,Subject::Enemy).skip==Skip::None,"anonymous auxiliary slot preserves named base");
    in.clear();Header(in,1);Clip(in,0x1000,0);Empty(in,0);Term(in);
    Check(Run(in,out,Subject::Enemy).skip==Skip::None,"authored reference pose remains publishable");
    // 3 plugins: leg-fix-ik carried with d1/d4/d5/d8:d9 cleared, joint-spring and weapon-ik-feather dropped, frame still translated
    in.clear();Header(in,1);Empty(in,0);Plugin(in,SidLegFixIk,10);Plugin(in,SidJointSpring,10);Plugin(in,SidWeaponIkFeather,16);Term(in);r=Run(in,out);
    Check(r.skip==Skip::None,"plugins translated");Check(r.pluginsCarried==1&&r.pluginsDropped==2,"plugin carry/drop counts");
    Check(r.outDwords==2+2+10+2,"plugin output size");Check(out[4]==MakeCmd(OpPlugin,10)&&Get64(&out[6])==SidLegFixIk,"leg-fix carried");
    Check(out[5]==0&&out[8]==0&&out[9]==0&&out[10]==0xA0000006u&&out[11]==0xA0000007u&&out[12]==0&&out[13]==0,"leg-fix d1, d4/d5 cleared, d6/d7 slots kept, d8:d9 cleared");Check(r.pluginKinds==3,"plugin kinds noted");
    // 4 leg-fix-ik with an unexpected size is dropped
    in.clear();Header(in,1);Empty(in,0);Plugin(in,SidLegFixIk,12);Term(in);r=Run(in,out);
    Check(r.skip==Skip::None&&r.pluginsCarried==0&&r.pluginsDropped==1,"odd-size leg-fix dropped");
    // 5 markers stripped
    in.clear();Header(in,1);in.push_back(MakeCmd(OpMarkLayer,4));in.push_back(0);in.push_back(0);in.push_back(0);
    in.push_back(MakeCmd(OpMarkSub,2));in.push_back(0);Empty(in,0);Term(in);r=Run(in,out);
    Check(r.skip==Skip::None&&r.markers==2&&r.outDwords==6,"markers stripped");
    // 6 joint pose -> fallback clip at phase 0 into its slot; raw 0x21 -> empty
    in.clear();Header(in,3);in.push_back(MakeCmd(OpJointPose,10));in.push_back(2);for(int i=0;i<8;++i)in.push_back(0x77);
    in.push_back(MakeCmd(Op21,4));in.push_back(1);in.push_back(0x11);in.push_back(0x22);Term(in);r=Run(in,out);
    Check(r.skip==Skip::None&&r.jointPose==1&&r.rawPointer==1,"pointer commands substituted");
    Check(out[2]==MakeCmd(OpClip,6)&&Get64(&out[4])==SidFallbackClip&&out[6]==2&&out[7]==0,"joint pose -> fallback clip");
    Check(out[8]==MakeCmd(OpEmpty,2)&&out[9]==1,"0x21 -> empty same slot");
    // A source-side snapshot export observes a slot. It never replaces it.
    in.clear();Header(in,2);Clip(in,0x1000,0);Clip(in,0x1000,1);Blend(in);Term(in);
    std::vector<std::uint32_t> expected;
    const auto reference=Run(in,expected,Subject::Enemy);
    for(const auto slot:{0u,1u}){
        const auto pos=slot?in.size()-8:in.size()-2;
        auto observed=in;
        observed.insert(observed.begin()+pos,{MakeCmd(Op22,4),slot,0x1234,0x5678});
        r=Run(observed,out,Subject::Enemy);
        Check(r.skip==Skip::None&&r.rawPointer==1&&r.ops[Op22]==1&&
              r.outDwords==reference.outDwords&&
              !std::memcmp(out.data(),expected.data(),r.outDwords*4ull),
              "enemy export preserves the full pose graph and masks");
        r=Run(observed,out,Subject::Player);
        Check(r.skip==Skip::None&&r.outDwords==reference.outDwords+2,"legacy player translation");
        observed[pos+1]=2;
        Check(Run(observed,out,Subject::Enemy).skip==Skip::Malformed,"reject unbound snapshot source");
    }
    // 7 feather: counts/factors cleared, local index kept
    in.clear();Header(in,2);in.push_back(MakeCmd(OpFeather,12));for(std::uint32_t i=1;i<12;++i)in.push_back(100+i);Term(in);r=Run(in,out);
    Check(r.skip==Skip::None&&r.feathers==1,"feather translated");Check(out[8]==0&&out[9]==0&&out[10]==0&&out[11]==0&&out[12]==110,"feather fields");
    // 8 skips
    in.clear();Header(in,1);in.push_back(MakeCmd(OpRetarget,20));for(int i=0;i<19;++i)in.push_back(0);Term(in);
    r=Run(in,out);Check(r.skip==Skip::Retarget&&r.unknownOp==OpRetarget,"retarget skips");
    in.clear();Header(in,1);in.push_back(MakeCmd(0x30,2));in.push_back(0);Term(in);r=Run(in,out);Check(r.skip==Skip::UnknownOp&&r.unknownOp==0x30,"unknown op skips");
    in.clear();Header(in,MaxPoseSlots+1);Term(in);r=Run(in,out);Check(r.skip==Skip::SlotCount,"slot count over 64 skips");
    in.clear();Header(in,MaxPoseSlots);Term(in);r=Run(in,out);Check(r.skip==Skip::None,"slot count 64 allowed");
    in.clear();Header(in,1);in.push_back(MakeCmd(OpEmpty,0));Term(in);r=Run(in,out);Check(r.skip==Skip::Malformed,"zero size skips");
    in.clear();Header(in,1);in.push_back(MakeCmd(OpEmpty,9));Term(in);r=Run(in,out);Check(r.skip==Skip::Malformed,"overrun skips");
    in.clear();Header(in,1);Header(in,1);Term(in);r=Run(in,out);Check(r.skip==Skip::Header,"second header skips");
    in.clear();Empty(in,0);Header(in,1);Term(in);r=Run(in,out);Check(r.skip==Skip::Header,"header not first skips");
    in.clear();Header(in,1);Empty(in,0);r=Run(in,out);Check(r.skip==Skip::Term,"missing terminator skips");
    in.clear();Header(in,1);Term(in);Term(in);r=Run(in,out);Check(r.skip==Skip::Term,"second terminator skips");
    in.clear();Header(in,1);Term(in);in.push_back(MakeCmd(OpMarkSub,2));in.push_back(0);r=Run(in,out);Check(r.skip==Skip::None,"marker after terminator is stripped");
    in.clear();Header(in,1);Term(in);Empty(in,0);r=Run(in,out);Check(r.skip==Skip::TermNotLast,"terminator not last skips");
    in.clear();r=Run(in,out);Check(r.skip==Skip::Empty,"empty list");
    in.assign(MaxDwords+2,MakeCmd(OpEmpty,2));r=Run(in,out);Check(r.skip==Skip::TooLong,"too long");
    Check(std::string_view(SkipName(Skip::SlotCount))=="slotCount","skip names");
    std::printf("{\"suite\":\"r43-census\",\"passed\":%s,\"checks\":%u,\"failures\":%u}\n",failures?"false":"true",checks,failures);
    return failures?1:0;
}
