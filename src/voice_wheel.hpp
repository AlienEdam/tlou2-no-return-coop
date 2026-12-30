#pragma once
#include "voice_lines.hpp"
#include <cmath>

// Hold the key, move the mouse to a line, release to speak. No game calls here.
namespace standalone::voice_wheel {
using Id=std::uint64_t;
constexpr Id HoldMs=230,GapMs=900,StaleMs=300;
constexpr float Reach=100,Dead=18;
struct Input {
    bool key{},cancel{},usable{},visible{};
    unsigned character{voice_lines::Characters};
    long dx{},dy{};
    Id now{};
};
struct Output {
    bool open{};
    unsigned hover{}; // 0 is the middle, 1 to 8 a line.
    float x{},y{};
    unsigned speak{}; // Slot plus one, once.
};
inline unsigned Sector(float x,float y){
    if(std::hypot(x,y)<Dead)return 0;
    const float turn=std::atan2(x,-y)/6.2831853f;
    return static_cast<unsigned>((static_cast<int>(std::floor(turn*8+.5f))+8)%8)+1;
}
class Control {
    enum class Stage {Idle,Held,Open,Spent};
    Stage stage_{};
    unsigned character_{},hover_{};
    float x_{},y_{};
    Id since_{},seen_{},spoke_{};
    bool shown_{};
public:
    bool Open()const{return stage_==Stage::Open;}
    Output Step(const Input& in){
        const bool stale=seen_&&(in.now<seen_||in.now-seen_>StaleMs);
        seen_=in.now;
        const bool busy=stage_==Stage::Held||stage_==Stage::Open;
        // A pause, a menu, another window or a changed character ends the choice. The key must
        // be released before it can open the wheel again.
        if(stale||in.cancel||!in.usable||in.character>=voice_lines::Characters||(busy&&in.character!=character_)){
            stage_=in.key?Stage::Spent:Stage::Idle;return {};
        }
        if(!in.key){
            const bool speak=stage_==Stage::Open&&shown_&&hover_&&(!spoke_||in.now-spoke_>=GapMs);
            stage_=Stage::Idle;
            if(!speak)return {};
            spoke_=in.now;Output out;out.speak=hover_;return out;
        }
        if(stage_==Stage::Spent)return {};
        if(stage_==Stage::Idle){stage_=Stage::Held;since_=in.now;character_=in.character;return {};}
        if(stage_==Stage::Held){
            if(in.now-since_<HoldMs)return {};
            stage_=Stage::Open;x_=y_=0;hover_=0;shown_=false;
        }else{
            x_+=static_cast<float>(in.dx);y_+=static_cast<float>(in.dy);
            if(const float length=std::hypot(x_,y_);length>Reach){x_*=Reach/length;y_*=Reach/length;}
            hover_=Sector(x_,y_);shown_=shown_||in.visible;
        }
        return {true,hover_,x_,y_,0};
    }
};
// Where a label sits around the ring. The stock text nodes are left aligned.
struct Point {float x{},y{};};
inline Point LabelAt(unsigned slot,std::string_view text){
    const float angle=6.2831853f*static_cast<float>(slot)/8;
    return {std::round(425*std::sin(angle)-9*static_cast<float>(text.size())),std::round(-425*std::cos(angle))};
}
}
