#pragma once
#include <fstream>
#include <filesystem>
#include "../src/grapple_rescue_native.hpp"

namespace rescue_continuity_tests {
namespace g=standalone::grapple_rescue;
inline void Placement(){
    namespace pa=standalone::pair_alignment;
    g::RescueDraws lan{},pc{};
    lan[0].world={{-402.924f,14.702f,-164.15f,1},{0,.610999f,0,.791631f}};
    lan[1].world={{-401.526f,14.8006f,-163.464f,1},{0,-.786329f,0,.617808f}};
    lan[2].world={{-402.053f,14.702f,-163.73f,1},{0,.611727f,0,.791069f}};
    pc[0].world={{-402.771f,14.702f,-164.519f,1},{0,.994502f,0,.104715f}};
    pc[1].world={{-401.514f,14.8133f,-163.45f,1},{0,-.787113f,0,.616808f}};
    pc[2].world={{-402.046f,14.702f,-163.738f,1},{0,.61045f,0,.792055f}};
    g::Pose offset{},old{};
    Check(pa::Relative(lan[0].world,lan[2].world,offset)&&pa::Compose(pc[0].world,offset,old),"original helper placement");
    Check(std::abs(old.position[0]+402.392f)<.001f&&std::abs(old.position[2]+165.408f)<.001f,"recorded 1.705 m step reproduced");
    for(bool reverse:{false,true}){
        const auto& stock=reverse?pc:lan;
        const auto& shown=reverse?lan:pc;
        const auto plan=g::PlanCopies(stock,shown,true);
        Check(plan.refusal&&std::string_view(plan.refusal)=="helper turned away","turned helper returns both copies");
        Check(pa::SamePlayerPose(shown[2].world,plan.proposed[1]),"reference starts on displayed infected");
        g::continuity::placements.Add({{7,2,3,55,1000,false,reverse},13,stock[0].world,shown[0].world,
            {shown[1].world,shown[2].world},plan});
        const auto aligned=g::PlanCopies(stock,stock,true);
        Check(!aligned.refusal&&!g::PlanCopies(stock,stock,false).refusal,"ordinary rescue remains aligned");
        for(unsigned i:{0u,1u}){
            Check(pa::SamePlayerPose(aligned.proposed[i],stock[i+1].world),"ordinary copy follows signed formation");
            auto shifted=stock;shifted[i+1].world.position[0]+=.5f;
            Check(g::PlanCopies(stock,shifted,true).refusal&&g::PlanCopies(stock,shifted,false).refusal,"either bad root stops both");
            standalone::bystander::Handback hand{};hand.from=shown[i+1].world;
            auto target=hand.from;target.position[0]+=.723f;
            g::Pose draw{};
            Check(hand.Draw(target,1000,draw)&&pa::SamePlayerPose(hand.from,draw),"TW return starts exactly at last displayed root");
            Check(!hand.Draw(target,2000,draw)&&pa::SamePlayerPose(target,draw),"TW return reaches ordinary stream");
        }
        std::cout<<"PASS r617 P3 "<<(reverse?"reversed roles":"recorded roles")<<" 92.65 degree turn, both roots and TW return\n";
    }
}
inline std::ifstream Input(const wchar_t* key){
    wchar_t path[1024]{};
    const auto length=GetEnvironmentVariableW(key,path,1024);
    if(!length||length>=1024)return {};
    return std::ifstream(std::filesystem::path(path));
}
inline void Motion(){
    auto file=Input(L"NR_RESCUE_DRIFT");
    if(!file.is_open())return;
    for(const unsigned press:{17u,19u,21u}){
        const unsigned count=press==21?44:50;
        unsigned misses{};float peak{},step{},opening{},firstMiss{};
        g::PairDrift drift{};
        for(unsigned index=0;index<count;++index){
            unsigned id{};file>>id;
            g::RescueDraws stock{},shown{};
            for(auto* set:{&stock,&shown})for(auto& role:*set){
                auto& pose=role.world;pose.position[3]=1;
                for(unsigned j=0;j<3;++j)file>>pose.position[j];
                for(auto& q:pose.rotation)file>>q;
            }
            Check(file.good()&&id==press,"complete review sample");
            const auto old=g::PlanCopies(stock,shown,!index);
            const auto plan=g::PlanCopies(stock,shown,!index,&drift);
            Check(!plan.refusal,"moving helper-side placement remains admitted");
            const auto distance=[&](const auto& p,unsigned role){
                float sum{};
                for(unsigned j=0;j<3;++j){
                    const auto d=p.proposed[role].position[j]-shown[role+1].world.position[j];
                    sum+=d*d;
                }
                return std::sqrt(sum)*100;
            };
            const auto error=distance(old,0);
            if(!index)opening=error;
            if(old.refusal&&!misses++)firstMiss=error;
            peak=(std::max)(peak,error);
            for(unsigned i:{0u,1u})step=(std::max)(step,distance(plan,i));
        }
        Check(misses==11&&step<=18.01f,"reproduced all eleven misses and bounded both placements");
        std::cout<<"PASS r617 L"<<press<<" first cm "<<opening<<" later "<<count-1
                 <<" old misses "<<misses<<" first miss cm "<<firstMiss<<" peak cm "<<peak
                 <<" now 0 misses max applied cm "<<step<<"\n";
    }
}
inline void Run(){
    Placement();Motion();
    std::ostringstream out;
    g::continuity::placements.Json(out);
    for(const auto* field:{"signedHeadingRadians","localHeadingRadians","solvedReference","old","proposed","helper turned away"})
        Check(out.str().find(field)!=std::string::npos,"placement trace fields");
    std::puts("PASS r617 placement trace includes both headings, proposals and refusal");
}
}
