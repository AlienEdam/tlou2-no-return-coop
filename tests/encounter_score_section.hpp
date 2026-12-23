#pragma once
#include "../src/encounter_score_trace.hpp"
#include <stdexcept>

namespace score_section_tests {
using namespace standalone::scoreboard;
using namespace standalone::scoreboard::section;
inline void Run(){
    const auto require=[](bool ok){if(!ok)throw std::runtime_error("fixed Statistics section");};
    Board b{};
    b.player[0]={1,10,8,4,2};b.player[1]={2,3,4,1,3};b.kills={10,7};b.grabs={1,0};
    require(Values(b,Seat::Host)[2]==std::array<std::string,2>{"-","-"});
    b.accuracy={6666,0};
    const AccuracyCells text{{{6666,{'6','6','.','6','6','%'}},{0,{'0','.','0','0','%'}}}};
    const auto original=b;
    const auto h=Values(b,Seat::Host,text),g=Values(b,Seat::Guest,text);
    require(h[0][0]=="10"&&h[0][1]=="7"&&h[1][0]=="4"&&h[1][1]=="1");
    require(h[2][0]=="66.66%"&&h[2][1]=="0.00%"&&h[3][0]=="3"&&h[3][1]=="2");
    for(unsigned i=0;i<Rows;++i)require(h[i][0]==g[i][1]&&h[i][1]==g[i][0]);
    require(b==original&&Values({},Seat::Guest)[2][0]=="-");
    Display d{{1,2,3,4},2,b,true,true,true,19};
    require(SameResult(d,d,19)&&!SameResult(d,d,0));
    auto other=d;other.retired=true;require(!SameResult(d,other,19));
    other=d;other.room.start++;require(!SameResult(d,other,19));
    other=d;other.boardIndex++;require(!SameResult(d,other,19));
    for(float scale:{.75f,1.f,1.5f})for(float height:{1250.f,1450.f}){
        const float end=height*scale;
        for(float inset:{0.f,Height}){
            const float top=inset*scale;
            Layout l{{0,0,1200,end},{0,top,1220,end},{0,top,1220,end},
                     {0,top+30*scale,1220,end-30*scale},{1220,top+64*scale,1230,end-64*scale},
                     {22,top-201*scale,1220,top+800*scale},scale};
            require(l.Fits(inset)&&Near(l.BottomInset(),height-inset-800));
            l.mask.top+=15;require(!l.Fits(inset));
        }
    }
    Trace history;
    for(unsigned i=1;i<=20;++i)history.Record({i,i,3,Seat::Guest,true,true,false,nullptr,946,886,b});
    const auto json=history.Json();
    require(json.find("\"tick\":4,")==std::string::npos&&json.find("\"tick\":5,")!=std::string::npos&&
            json.find("\"Kills\":{\"you\":\"7\",\"partner\":\"10\"}")!=std::string::npos);
    using native_join::menu::Sid;
    const auto unavailable=[](Id,NameText&){return "translation unavailable";};
    constexpr const char* expected[]={"ELLIE","ABBY","DINA","JOEL","LEV","TOMMY","YARA","JESSE","MANNY","MEL","MARLENE","BILL"};
    static_assert(std::size(expected)==std::size(native_join::outfits::Defaults));
    for(unsigned i=0;i<std::size(expected);++i){
        for(unsigned j=0;j<std::size(expected);++j){
            b.player[0].look=Sid(native_join::outfits::Defaults[i]);
            b.player[1].look=Sid(native_join::outfits::Defaults[j]);
            for(const auto seat:{Seat::Host,Seat::Guest}){
                const auto headers=ResolveHeaders(b,seat,unavailable);
                const auto self=seat==Seat::Host?i:j,peer=seat==Seat::Host?j:i;
                require(headers[0].text.data()==std::string(expected[self])+(i==j?" (YOU)":""));
                require(std::string_view(headers[1].text.data())==expected[peer]);
                require(CharacterFor(b.player[0].look)->key==Sid((std::string("PLAYER_SELECT_NAME_")+expected[i]).c_str()));
            }
        }
    }
    for(const auto& entry:nr::LookCatalog){
        const auto* c=CharacterFor(entry.id);
        require(c&&c->family==native_join::outfits::Family(entry.name));
    }
    for(const auto& alt:native_join::outfits::Alternates)
        require(CharacterFor(alt.requested)&&CharacterFor(alt.requested)==CharacterFor(alt.base));
    b.player[0].look=Sid("ellie-default");b.player[1].look=Sid("ellie-astro");
    auto names=ResolveHeaders(b,Seat::Guest,unavailable);
    require(std::string_view(names[0].text.data())=="ELLIE (YOU)"&&std::string_view(names[1].text.data())=="ELLIE");
    b.player[0].look=0;b.player[1].look=~Id{};
    names=ResolveHeaders(b,Seat::Host,unavailable);
    require(std::string_view(names[0].text.data())=="YOU"&&std::string_view(names[1].text.data())=="PARTNER");
    require(std::string_view(names[0].fallback)=="missing selected look"&&std::string_view(names[1].fallback)=="unknown selected look");
    b.player[1].look=Sid("joel-player-t1-hero");
    names=ResolveHeaders(b,Seat::Guest,unavailable);
    require(std::string_view(names[0].text.data())=="JOEL"&&std::string_view(names[1].text.data())=="PARTNER");
    std::puts("PASS stock Statistics character mapping, local-first columns, duplicates and fallbacks");
    std::puts("PASS fixed CO-OP Statistics columns, paired finals and stock viewport");
}
}
