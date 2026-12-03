// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "tests_tw_root_commit.hpp"
#include "src/player_secondary_pose.hpp"
#include "src/r17_victim_root.hpp"
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <locale>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>

namespace tw_root_hardware_tests {
namespace math=standalone::player_math;
namespace commit=tw_root_commit_tests;
using native_join::Body;
struct Record {
    std::string id,kind,receiver;
    std::uint32_t lower{},upper{};
    std::uint64_t tick{};
    Body desired{},competing{},injectedSkin{},preNext{};
};
inline Body FromPose(const math::Pose& p){
    return {{p.position[0],p.position[1],p.position[2],1.f,
              p.rotation[0],p.rotation[1],p.rotation[2],p.rotation[3]}};
}
inline math::Pose ToPose(const Body& b){
    return {{b.v[0],b.v[1],b.v[2],1.f},{b.v[4],b.v[5],b.v[6],b.v[7]}};
}
inline bool SameTransform(const Body& a,const Body& b){
    if(!native_join::ValidBody(a)||!native_join::ValidBody(b))return false;
    for(unsigned k=0;k<3;++k)if(std::fabs(a.v[k]-b.v[k])>.00001f)return false;
    bool same=true,opposite=true;
    for(unsigned k=4;k<8;++k){
        same&=std::fabs(a.v[k]-b.v[k])<.00001f;
        opposite&=std::fabs(a.v[k]+b.v[k])<.00001f;
    }
    return same||opposite;
}
// The recorded skeleton is a separate world transform. Model the consumer of
// the stock copied locator by preserving the rig's original relative affine,
// including translation, orientation, scale and shear. This is an offline
// consumer. Hardware confirmation reads the actual game's skeleton matrix.
class RigConsumer {
    Body before_;
    math::Matrix sampled_;
public:
    math::Matrix presented{};
    Body readback{};
    unsigned calls{};
    RigConsumer(const Body& original,const math::Matrix& actualSkin):before_(original),sampled_(actualSkin){}
    void operator()(std::uintptr_t actor,const void* cache){
        Body nativeCache{};
        if(!actor||!commit::ReadFixtureCache(cache,nativeCache))
            throw std::runtime_error("hardware fixture stock cache not readable");
        const auto prior=ToPose(before_),observed=ToPose(nativeCache);
        math::Pose root{};
        if(!standalone::victim_root::Rebase(sampled_,{prior.position,prior.rotation},
                {observed.position,observed.rotation},presented)||!math::RigidRoot(presented,root))
            throw std::runtime_error("hardware fixture could not solve downstream affine");
        readback=FromPose(root);
        ++calls;
    }
};
inline void RigControls(){
    const math::Pose previous{{2.f,-1.f,3.f,1.f},{0,.70710677f,0,.70710677f}};
    const math::Pose next{{5.f,2.f,-4.f,1.f},{0,1.f,0,0}};
    const math::Pose relative{{.75f,1.5f,-.5f,1.f},{0,0,.38268343f,.9238795f}};
    const auto previousWorld=standalone::player_secondary::WorldFrom(previous,relative);
    const auto nextWorld=standalone::player_secondary::WorldFrom(next,relative);
    const std::array<float,6> upper{1.15f,.2f,-.1f,.92f,.18f,1.05f};
    const auto source=math::MatrixFromAffine({previousWorld,upper});
    const auto before=FromPose(previous);
    const auto verify=[&](const Body& desired,const math::Matrix& expected,bool same){
        RigConsumer rig(before,source);
        const auto observed=commit::ReplayWith(desired,before,false,[&](auto actor,const void* cache){rig(actor,cache);});
        if(!observed.accepted||observed.stockCalls!=1||rig.calls!=1||
           !SameTransform(observed.physical,desired)||!SameTransform(observed.nextPhysical,desired)||
           (same?observed.authorityWrites!=0:observed.authorityWrites==0))
            throw std::runtime_error("hardware fixture aligned/turning commit control failed");
        for(std::size_t i=0;i<expected.size();++i)
            if(std::fabs(rig.presented[i]-expected[i])>.0001f)
                throw std::runtime_error("hardware fixture lost a translated/rotated affine rig");
    };
    verify(before,source,true);
    verify(FromPose(next),math::MatrixFromAffine({nextWorld,upper}),false);
}
inline bool ReadBody(std::istream& input,Body& body){
    body.v[3]=1.f;
    for(unsigned k=0;k<8;++k)if(k!=3&&!(input>>body.v[k]))return false;
    return native_join::ValidBody(body);
}
inline void WriteBody(std::ostream& out,const Body& body){
    if(!native_join::ValidBody(body))throw std::runtime_error("invalid hardware fixture output");
    for(unsigned k=0;k<8;++k)if(k!=3)out<<'\t'<<body.v[k];
}
inline void ReplayFile(const std::filesystem::path& input,const std::filesystem::path& output){
    RigControls();
    std::ifstream source(input);
    if(!source)throw std::runtime_error("cannot open private hardware replay input");
    std::ofstream out(output);
    if(!out)throw std::runtime_error("cannot create private hardware replay output");
    source.imbue(std::locale::classic());out.imbue(std::locale::classic());
    out<<std::setprecision(std::numeric_limits<float>::max_digits10)
       <<"# id lateAuthorityWrites physicalPost[7] downstreamSimulatedSkeleton[7] independentNextPhysical[7]\n";
    std::set<std::string> ids;
    std::array<std::array<unsigned,4>,2> counts{};
    const std::array<std::string,4> kinds{"native","rotation","held","resume"};
    std::string line;
    while(std::getline(source,line)){
        if(line.empty()||line.front()=='#')continue;
        std::istringstream row(line);row.imbue(std::locale::classic());
        Record rec;
        std::string excess;
        if(!(row>>rec.id>>rec.kind>>rec.receiver>>rec.lower>>rec.upper>>rec.tick)||
           !ReadBody(row,rec.desired)||!ReadBody(row,rec.competing)||!ReadBody(row,rec.injectedSkin)||
           !ReadBody(row,rec.preNext)||(row>>excess)||!ids.insert(rec.id).second)
            throw std::runtime_error("malformed private hardware replay input");
        const auto kind=std::find(kinds.begin(),kinds.end(),rec.kind);
        if(kind==kinds.end()||(rec.receiver!="host"&&rec.receiver!="guest")||!rec.tick||rec.lower==rec.upper)
            throw std::runtime_error("invalid hardware replay case identity");
        // R44's two physical observations stayed equal. Refuse a new recording
        // containing a further writer instead of pretending it was simulated.
        if(!SameTransform(rec.competing,rec.preNext))
            throw std::runtime_error("hardware replay input has an unmodeled second native write");
        RigConsumer rig(rec.competing,math::MatrixFrom(ToPose(rec.injectedSkin)));
        const bool held=rec.kind=="held";
        const auto result=commit::ReplayWith(rec.desired,rec.competing,held,
            [&](auto actor,const void* cache){rig(actor,cache);});
        if(!result.accepted||result.stockCalls!=1||rig.calls!=1||(held&&result.authorityWrites!=0))
            throw std::runtime_error("hardware replay ownership failed for "+rec.id);
        out<<rec.id<<'\t'<<result.authorityWrites;
        WriteBody(out,result.physical);WriteBody(out,rig.readback);WriteBody(out,result.nextPhysical);
        out<<'\n';
        ++counts[rec.receiver=="host"?0:1][static_cast<std::size_t>(kind-kinds.begin())];
    }
    for(const auto& view:counts)
        if(std::any_of(view.begin(),view.end(),[](unsigned count){return count==0;}))
            throw std::runtime_error("hardware fixture lacks a direction or ownership/rotation control");
    out.close();
    if(source.bad()||!out)throw std::runtime_error("hardware replay file I/O failed");
    std::cout<<"Private commit replay observed "<<ids.size()<<" cases across both receiver roles"
             <<" (stock cache downstream rig and independent next physical reread)\n";
}
}
