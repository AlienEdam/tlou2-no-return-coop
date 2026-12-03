#pragma once
#include <cstdint>

namespace standalone::r97_look {
// Only the signed session worker opens an admission. The game may learn
// encounter 1 at the first natural spawn, before the worker's next pass.
struct Admission {
    std::uint64_t version{},hostBoot{},guestBoot{};
    std::uint32_t run{},encounter{};
    bool active{},host{};
    bool operator==(const Admission&)const=default;
    bool SameRun(const Admission& other)const{
        return active&&other.active&&hostBoot==other.hostBoot&&guestBoot==other.guestBoot&&run==other.run&&host==other.host;
    }
};
class AppearanceScope {
    Admission current_{};
    std::uint64_t promotedVersion_{};
    bool scriptEntered_{};
public:
    bool Publish(Admission next){
        if(!next.version||next.version<current_.version)return false;
        next.active=next.active&&next.hostBoot&&next.guestBoot&&next.hostBoot!=next.guestBoot&&next.run;
        if(next.version==current_.version){
            if(!next.SameRun(current_))return false;
            if(next.encounter&&current_.encounter&&next.encounter!=current_.encounter)return false;
            if(!next.encounter)next.encounter=current_.encounter;
        }
        if(next==current_)return false;
        const bool promotion=scriptEntered_&&next.SameRun(current_)&&next.encounter==current_.encounter&&next.version==current_.version+1;
        promotedVersion_=promotion?current_.version:0;
        scriptEntered_=false;current_=next;return true;
    }
    bool Enter(const Admission& expected){
        if(!expected.version||!current_.SameRun(expected)||!expected.encounter||
           (expected.version!=current_.version&&expected.version!=promotedVersion_)||
           (current_.encounter&&current_.encounter!=expected.encounter))return false;
        if(!current_.encounter){current_.encounter=expected.encounter;scriptEntered_=true;}
        return true;
    }
    const Admission& Current()const{return current_;}
};
}
