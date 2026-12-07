#pragma once
#include "bystander_pair.hpp"
#include "lib/enemy/wire.hpp"
#include "lib/enemy/pose_wire.hpp"
#include <mutex>
#include <optional>
#include <string_view>

namespace standalone::grapple_rescue {
using bystander::Id;
using bystander::Pose;
using bystander::RescueDraws;
using bystander::Target;
constexpr Id Symbol(std::string_view text){
    Id value=14695981039346656037ULL;
    for(unsigned char c:text)value=(value^c)*1099511628211ULL;
    return value;
}
enum class Variant : unsigned char { Open, Wall };
enum class Family : unsigned char { Knife, Blade, Fists };
struct Move {
    Id entry,sync,victim,intro;
    std::array<Id,3> clips;
};
inline constexpr std::array Moves{
    Move{Symbol("buddy-f-knife-struggle-save-open-inf"),Symbol("buddy-f-knife-struggle-save-open-inf-sync"),
        Symbol("buddy-f-knife-struggle-save-open-inf-player"),Symbol("dina-saves-ellie-open-struggle-inf-intro--dina"),
        {Symbol("dina-saves-ellie-open-struggle-inf--dina"),Symbol("dina-saves-ellie-open-struggle-inf--ellie"),
         Symbol("dina-saves-ellie-open-struggle-inf--inf-f")}},
    Move{Symbol("buddy-f-knife-struggle-save-wall-inf-wall"),Symbol("buddy-f-knife-struggle-save-wall-inf-wall-sync"),
        Symbol("buddy-f-knife-struggle-save-wall-inf-wall-player"),Symbol("dina-ellie-inf-wall-struggle-save-intro--dina"),
        {Symbol("dina-ellie-inf-wall-struggle-save--dina"),Symbol("dina-ellie-inf-wall-struggle-save--ellie"),
         Symbol("dina-ellie-inf-wall-struggle-save--inf-f")}},
    Move{Symbol("buddy-m-1hblade-struggle-save-open-inf"),Symbol("buddy-m-1hblade-struggle-save-open-inf-sync"),
        Symbol("buddy-m-1hblade-struggle-save-open-inf-bud"),Symbol("buddy-m-1hblade-saves-ellie-inf-open-struggle-intro--buddy-m"),
        {Symbol("buddy-m-1hblade-saves-ellie-inf-open-struggle--buddy-m"),Symbol("buddy-m-1hblade-saves-ellie-inf-open-struggle--ellie"),
         Symbol("buddy-m-1hblade-saves-ellie-inf-open-struggle--inf-f")}},
    Move{Symbol("buddy-m-1hblade-struggle-save-wall-inf"),Symbol("buddy-m-1hblade-struggle-save-wall-inf-sync"),
        Symbol("buddy-m-1hblade-struggle-save-wall-inf-bud"),Symbol("buddy-m-1hblade-saves-ellie-inf-wall-struggle-intro--buddy-m"),
        {Symbol("buddy-m-1hblade-saves-ellie-inf-wall-struggle--buddy-m"),Symbol("buddy-m-1hblade-saves-ellie-inf-wall-struggle--ellie"),
         Symbol("buddy-m-1hblade-saves-ellie-inf-wall-struggle--inf-f")}},
    Move{Symbol("buddy-m-fists-struggle-save-open-inf"),Symbol("buddy-m-fists-struggle-save-open-inf-sync"),
        Symbol("buddy-m-fists-struggle-save-open-inf-player"),Symbol("buddy-m-fist-saves-abby-inf-open-struggle-intro--buddy-m"),
        {Symbol("buddy-m-fist-saves-abby-inf-open-struggle--buddy-m"),Symbol("buddy-m-fist-saves-abby-inf-open-struggle--abby"),
         Symbol("buddy-m-fist-saves-abby-inf-open-struggle--inf-f")}},
    Move{Symbol("buddy-m-fists-struggle-save-wall-inf"),Symbol("buddy-m-fists-struggle-save-wall-inf-sync"),
        Symbol("buddy-m-fists-struggle-save-wall-inf-player"),Symbol("buddy-m-fist-saves-abby-inf-wall-struggle-intro--buddy-m"),
        {Symbol("buddy-m-fist-saves-abby-inf-wall-struggle--buddy-m"),Symbol("buddy-m-fist-saves-abby-inf-wall-struggle--abby"),
         Symbol("buddy-m-fist-saves-abby-inf-wall-struggle--inf-f")}}
};
constexpr unsigned MoveIndex(Variant variant,Family family){
    return 2*static_cast<unsigned>(family)+static_cast<unsigned>(variant);
}
struct Grab {
    Target target{};
    Id token{}; // Issued by the grabbed seat for these participants and this native hold.
    Variant variant{};
    bool victimHost{};
    bool operator==(const Grab&) const=default;
    explicit operator bool() const{return target&&token&&variant<=Variant::Wall;}
    const Move& Stock(Family family=Family::Knife) const{return Moves[MoveIndex(variant,family)];}
};
enum class Trial { Next, Refused, Started };
template<class Try> std::optional<Family> SelectStock(bool extended,Try attempt){
    for(auto family:{Family::Knife,Family::Blade,Family::Fists}){
        if(!extended&&family!=Family::Knife)break;
        const auto result=attempt(family);
        if(result==Trial::Started)return family;
        if(result==Trial::Refused)break;
    }
    return {};
}
template<class Available> Id MissingClip(const Move& move,Available available){
    if(!available(0,move.intro))return move.intro;
    for(unsigned i=0;i<move.clips.size();++i)if(!available(i,move.clips[i]))return move.clips[i];
    return 0;
}
struct Attempt {
    Grab grab{};
    Id press{}; // Monotonic on the helper within this authenticated encounter.
    bool operator==(const Attempt&) const=default;
};
enum class Step : unsigned char {Offer=1,Request,Cancel,Ordinary,Started,Phase,Released};
inline unsigned Lane(Step s){
    if(s==Step::Offer)return 0;
    if(s==Step::Request||s==Step::Cancel)return 1;
    return s==Step::Phase||s==Step::Released?3:2;
}
inline constexpr Id PressLife=350,OfferLife=180;
enum class Reach { Unmeasured, Behind, Distant, Approach, Contact };
inline Reach MeasureReach(const Pose& helper,const Pose& enemy){
    if(!bystander::ValidPose(helper)||!bystander::ValidPose(enemy))return Reach::Unmeasured;
    const auto& a=helper.position;const auto& b=enemy.position;
    const float dx=b[0]-a[0],dy=b[1]-a[1],dz=b[2]-a[2];
    const float distance=std::hypot(dx,dz);
    const auto forward=player_math::Rotate(helper.rotation,{0,0,1,0});
    if(distance<=.001f||dx*forward[0]+dz*forward[2]<=0.f)return Reach::Behind;
    if(std::hypot(distance,dy)<1.6f)return Reach::Contact; // All six retail entry predicates.
    // Twelve Weeks' walking lock-on distance and height bound the input reservation.
    if(distance<=2.6f&&std::abs(dy)<=1.2f)return Reach::Approach;
    return Reach::Distant;
}
struct HelperChoice {
    Attempt current{};
    Step state{Step::Released};
    Id since{};
    bool down{},deferred{};
    void Button(bool pressed){if(!pressed)down=false;}
    bool Reserve(const Grab& grab,Id serial,Id now){
        if(down||deferred||state==Step::Started||!grab||!serial)return false;
        down=true;deferred=true;current={grab,serial};since=now;state=Step::Request;return true;
    }
    Step Message(Id now) const{return now>=since&&now-since<=PressLife?Step::Request:Step::Cancel;}
    bool Reply(const Attempt& id,Step result){
        if(id!=current||!id.press)return false;
        if(result==Step::Ordinary&&state==Step::Request&&deferred){state=result;return true;}
        if((result==Step::Started||result==Step::Phase)&&state==Step::Request&&deferred){
            deferred=false;state=Step::Started;return true;
        }
        if(result==Step::Released&&(state==Step::Started||state==Step::Request)){
            deferred=false;state=result;return true; // END can arrive before START.
        }
        return false;
    }
    bool TakeOrdinary(){
        if(state!=Step::Ordinary||!deferred)return false;
        deferred=false;return true;
    }
};
struct OwnerChoice {
    Attempt last{};
    Step result{Step::Ordinary};
    template<class Start> Step Decide(const Attempt& id,const Grab& live,bool fresh,bool cancel,Start start,
                                      bool waitingForContact=false){
        if(!id.press||id.press<=last.press)return id==last?result:Step::Ordinary;
        if(result==Step::Started)return Step::Ordinary;
        if(!cancel&&fresh&&live&&id.grab==live&&waitingForContact)return Step::Request;
        last=id;result=Step::Ordinary;
        if(!cancel&&fresh&&live&&id.grab==live&&start())result=Step::Started;
        return result;
    }
    bool Release(){if(result!=Step::Started)return false;result=Step::Released;return true;}
};
struct Message {
    Attempt id{};
    Step step{};
    RescueDraws draws{};
    Id sequence{},received{};
    unsigned age{};
    bool placement{};
    Family family{Family::Knife};
    bool CarriesPlacement() const{return placement||step==Step::Phase;}
    unsigned RoleMask() const{
        unsigned mask{};for(unsigned i=0;i<draws.size();++i)if(draws[i].clip)mask|=1u<<i;
        return mask;
    }
    bool Fresh(Id now,Id limit) const{
        return received&&now>=received&&age<=limit&&now-received<=limit-age;
    }
};
inline bool Valid(const Message& m,bool senderHost){
    const auto& g=m.id.grab;
    if(!g||!m.sequence||m.step<Step::Offer||m.step>Step::Released||m.family>Family::Fists||
       (m.family!=Family::Knife&&m.step<Step::Started)||
       (m.step==Step::Offer)!=(m.id.press==0)||g.victimHost!=(Lane(m.step)==1?!senderHost:senderHost))return false;
    if(!m.CarriesPlacement())return true;
    if(m.step!=Step::Phase&&m.step!=Step::Started&&m.step!=Step::Released)return false;
    bool observed=false;
    for(unsigned i=0;i<m.draws.size();++i){
        const auto& d=m.draws[i];
        if(!bystander::ValidPose(d.world))return false;
        if(!d.clip){if(d.phase!=-1.f)return false;continue;}
        if((d.clip!=g.Stock(m.family).clips[i]&&(i!=bystander::Helper||d.clip!=g.Stock(m.family).intro))||
           !(d.phase>=0.f&&d.phase<=1.f))return false;
        observed=true;
    }
    return observed||m.step!=Step::Phase;
}
}
