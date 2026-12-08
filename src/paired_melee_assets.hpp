#pragma once
#include "lib/method6/enemy/clip_packages.hpp"
#include "tw_face_banks.hpp"
#include <array>
#include <string_view>

namespace standalone::paired_melee_assets {
namespace index=nr_clip_packages;
constexpr const std::uint64_t* First(std::uint64_t clip){
    return std::lower_bound(std::begin(index::Clips),std::end(index::Clips),clip);
}
constexpr unsigned Package(std::uint64_t clip){
    const auto row=First(clip);
    return row!=std::end(index::Clips)&&*row==clip?index::Packages[row-index::Clips]:index::PackageCount;
}
// Each stock rescue family keeps both variants and all performers in its intro's package.
inline constexpr std::array RescuePackages{Package(8549224319039548228ULL),Package(11764041172630933082ULL),
                                           Package(15777585829887183822ULL)};
static_assert(std::all_of(RescuePackages.begin(),RescuePackages.end(),[](auto p){return p<index::PackageCount;}));
struct Bank {
    unsigned package{};
    std::string_view family;
    constexpr bool For(std::string_view peer)const{return family.empty()||family==peer;}
};
inline constexpr auto Banks=[]{
    struct List { std::array<Bank,index::PackageCount> entries{};unsigned count{},kilobytes{}; } out;
    for(unsigned p=0;p<index::PackageCount;++p){
        std::string_view name=index::Names[p];
        if(!name.starts_with("anim-melee-")||!name.ends_with("-t2"))continue;
        name.remove_prefix(11);name.remove_suffix(3);
        const bool shared=name=="player-shared"||name=="player-shared-inf"||name=="abby-inf"||name=="ellie-inf"||
            std::find(RescuePackages.begin(),RescuePackages.end(),p)!=RescuePackages.end();
        if(name.ends_with("-inf"))name.remove_suffix(4);
        if(!shared&&std::none_of(std::begin(tw_face_stream::Banks),std::end(tw_face_stream::Banks),
            [&](const auto& rig){return rig.family==name;}))continue;
        out.entries[out.count++]={p,shared?std::string_view{}:name};
        out.kilobytes+=index::Kilobytes[p];
    }
    return out;
}();
// Even retaining every supported outfit's wants for the process fits the peer animation budget.
static_assert(Banks.count<=16&&Banks.kilobytes<=64*1024);

// Twelve Weeks first resolves a clip locally. A table import or a source found in the
// retail index is usable only when the actual registered clip fits the drawing hierarchy.
template<class Exact,class Local,class Fits>
std::uintptr_t Resolve(std::uint32_t rig,std::uint64_t clip,Exact exact,Local local,Fits fits){
    if(!rig||!clip)return 0;
    if(auto asset=exact(rig,clip);asset&&fits(asset))return asset;
    if(auto asset=local();asset&&fits(asset))return asset;
    for(auto row=First(clip);row!=std::end(index::Clips)&&*row==clip;++row){
        const auto source=index::Namespaces[row-index::Clips];
        if(source!=rig)if(auto asset=exact(source,clip);asset&&fits(asset))return asset;
    }
    return 0;
}
}
