#pragma once
#include <string_view>

namespace standalone::melee_move_reach {
// The cooked move and attacker track both name the distance variant. Read a whole
// metre token from the authored move name once, when building the catalogue.
constexpr float NamedMetres(std::string_view name){
    while(!name.empty()){
        const auto split=name.find('-');
        const auto part=name.substr(0,split);
        if(part.size()>1&&part.back()=='m'){
            float metres{},scale=1.f;bool fractional=false,valid=true;
            for(const char c:part.substr(0,part.size()-1)){
                if(c=='.'&&!fractional){fractional=true;continue;}
                if(c<'0'||c>'9'){valid=false;break;}
                const float digit=static_cast<float>(c-'0');
                if(fractional){scale*=0.1f;metres+=digit*scale;}
                else metres=metres*10.f+digit;
            }
            if(valid&&metres>0.f)return metres;
        }
        if(split==std::string_view::npos)break;
        name.remove_prefix(split+1);
    }
    return 0.f;
}
}
