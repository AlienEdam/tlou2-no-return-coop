#pragma once
#include "encounter_scoreboard.hpp"
#include "lib/action-follow/look_catalog.hpp"
#include <algorithm>
#include <cmath>
#include <string>
#include <string_view>

namespace standalone::scoreboard {
struct Rect {int x{},y{},w{},h{};};
inline Rect PanelRect(int width,int height,float stockTitleTop){
    if(width<=0||height<=0||!std::isfinite(stockTitleTop))return {};
    const auto scale=(std::min)(static_cast<float>(width)/3840.f,static_cast<float>(height)/2160.f);
    const auto offsetY=(static_cast<float>(height)-2160.f*scale)*.5f;
    // The stock menu is 2160 design units high. The marked box begins at
    // 69% of the reference width. Leave air above the real details heading.
    const float bottom=(std::min)(480.f,stockTitleTop-22.f),top=74.f;
    if(bottom-top<267.f)return {};
    const int right=width-int(115*scale),w=int(1010*scale);
    return {right-w,int(offsetY+top*scale),w,int((bottom-top)*scale)};
}
inline std::string PlayerName(Id look,Seat seat){
    const std::string_view label=nr::LookName(look);
    std::string name;
    if(label!="unknown"){
        const auto first=label.substr(0,label.find('-'));
        if(!first.empty()&&first.size()<=16&&std::all_of(first.begin(),first.end(),[](char c){return c>='a'&&c<='z';})){
            name.assign(first);name[0]=char(name[0]-'a'+'A');
        }
    }
    return (seat==Seat::Host?"P1":"P2")+std::string(name.empty()?"":" ")+name;
}
inline std::string Accuracy(const Personal& p){
    if(!p.fired)return "\xE2\x80\x94";
    // One stock shot can hit several targets. Retain the original counts.
    const auto tenth=(Id(p.hit)*1000+p.fired/2)/p.fired;
    return std::to_string(tenth/10)+"."+std::to_string(tenth%10)+"%";
}
}
