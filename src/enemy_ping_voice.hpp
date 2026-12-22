#pragma once
#include "lib/method6/action-follow/look_catalog.hpp"
#include "lib/method6/enemy/runner_combat.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

namespace standalone::ping_voice {
using Id=std::uint64_t;
using nr_runner::Sid;
enum class Submission : unsigned char {
    Context, Link, Seat, Look, Partner, SeatChanged, Audio, AudioBodies, AudioOwner,
    Getter, Component, Method, Queue, ActorLook, ProcessType, Character, Take, Fault, Submitted, QueueUnavailable, Count
};
inline constexpr std::array<std::string_view,static_cast<unsigned>(Submission::Count)> SubmissionNames{
    "context","link","seat","look","partner","seatChanged","audio","audioBodies","audioOwner",
    "getter","component","method","queue","actorLook","processType","character","take","fault","submitted","queueUnavailable"
};
enum class Direction { Front, Behind, Left, Right, Above, Below, Unknown };
inline constexpr auto Spotted=Sid("vox-event-player-spotted-grp-cpr");
inline constexpr auto Warn=Sid("vox-event-friendly-warn-player-pr");
// The existing VOX submitter copies this 0x58-byte request into its queue.
// A zero stream asks for the event's usual variation; a stream selects one take.
struct Request {
    Id event{},stream{};
    std::array<std::uint8_t,0x40> context{};
    std::int32_t priority{-1};
    std::uint8_t flags{},mode{},reserved[2]{};
};
static_assert(sizeof(Request)==0x58&&offsetof(Request,stream)==8&&
              offsetof(Request,priority)==0x50&&offsetof(Request,mode)==0x55);
// The stock queue holds 96 commands. A mark may wait until there is space,
// while the exact look and the same encounter are still available.
inline constexpr std::uintptr_t MarkQueueCountRva=0x3d21730;
inline bool MarkQueueAvailable(std::int32_t count){return count>=0&&count<96;}

// The stock return reports whether the optional request output was filled.
// An exact stream with the default -1 field queues normally and returns false.
// Record entry before calling retail so an exception after enqueue cannot replay it.
template<class Call> bool SubmitRequest(const Request& request,volatile bool& submittedMark,Call&& call){
    submittedMark=request.stream!=0;
    const bool stockResult=call();
    return submittedMark||stockResult;
}
struct DirectedLine {
    Id event{};
    std::array<Id,2> takes{};
};
struct Voice {
    std::string_view character;
    Id event;
    std::array<Id,2> takes;
    std::array<DirectedLine,6> directions{}; // Front, behind, left, right, above, below.
};
// The No Return character tables own these exact streams. The generic pair also
// serves peers that only know the original warnings. Manny's singular side
// warnings are in his quiet bank.
inline constexpr auto Forward=Sid("vox-event-friendly-warn-player-forward-pr");
inline constexpr auto Behind=Sid("vox-event-friendly-warn-player-behind-pr");
inline constexpr auto Left=Sid("vox-event-friendly-warn-player-left-pr");
inline constexpr auto Right=Sid("vox-event-friendly-warn-player-right-pr");
inline constexpr auto Above=Sid("vox-event-friendly-warn-player-above-pr");
inline constexpr auto Below=Sid("vox-event-friendly-warn-player-below-pr");
inline constexpr auto LeftQuiet=Sid("vox-event-friendly-warn-player-left-wh");
inline constexpr auto RightQuiet=Sid("vox-event-friendly-warn-player-right-wh");
inline constexpr std::array Voices={
    Voice{"ellie",Spotted,{Sid("ell-gen-plyr-spotted-grp-cpr-001"),Sid("ell-gen-plyr-spotted-grp-cpr-005")}},
    Voice{"abby",Spotted,{Sid("abb-gen-plyr-spotted-grp-pr-004"),Sid("abb-gen-plyr-spotted-grp-pr-006")}},
    Voice{"bill",Spotted,{Sid("bll-gen-plyr-spotted-grp-cpr-001"),Sid("bll-gen-plyr-spotted-grp-cpr-002")}},
    Voice{"marlene",Spotted,{Sid("marl-gen-plyr-spotted-grp-cpr-001"),Sid("marl-gen-plyr-spotted-grp-cpr-002")}},
    Voice{"dina",Warn,{Sid("din-gen-warn-plyr-cpr-001"),Sid("din-gen-warn-plyr-cpr-003")}, {{
        {Forward, {Sid("din-gen-enmy-loc-frnt-cpr-001"),Sid("din-gen-enmy-loc-frnt-cpr-002")}},
        {Behind, {Sid("din-gen-enmy-loc-bhnd-cpr-001"),Sid("din-gen-enmy-loc-bhnd-cpr-003")}},
        {Left, {Sid("din-gen-enmy-loc-left-cpr-001"),Sid("din-gen-enmy-loc-left-cpr-002")}},
        {Right, {Sid("din-gen-enmy-loc-right-cpr-001"),Sid("din-gen-enmy-loc-right-cpr-002")}},
        {Above, {Sid("din-gen-enmy-loc-up-cpr-001"),Sid("din-gen-enmy-loc-up-cpr-002")}},
        {Below, {Sid("din-gen-enmy-loc-dwn-cpr-001"),Sid("din-gen-enmy-loc-dwn-cpr-002")}}
    }}},
    Voice{"jesse",Warn,{Sid("jes-gen-warn-plyr-cpr-001"),Sid("jes-gen-warn-plyr-cpr-003")}, {{
        {Forward, {Sid("jes-gen-enmy-loc-frnt-cpr-001"),Sid("jes-gen-enmy-loc-frnt-cpr-002")}},
        {Behind, {Sid("jes-gen-enmy-loc-bhnd-cpr-001"),Sid("jes-gen-enmy-loc-bhnd-cpr-002")}},
        {Left, {Sid("jes-gen-enmy-loc-left-cpr-001"),Sid("jes-gen-enmy-loc-left-cpr-002")}},
        {Right, {Sid("jes-gen-enmy-loc-right-cpr-001"),Sid("jes-gen-enmy-loc-right-cpr-002")}},
        {Above, {Sid("jes-gen-enmy-loc-up-cpr-001"),Sid("jes-gen-enmy-loc-up-cpr-002")}},
        {Below, {Sid("jes-gen-enmy-loc-dwn-cpr-001"),Sid("jes-gen-enmy-loc-dwn-cpr-002")}}
    }}},
    Voice{"tommy",Warn,{Sid("tom-gen-warn-plyr-cpr-002"),Sid("tom-gen-warn-plyr-cpr-003")}, {{
        {Forward, {Sid("tom-gen-enmy-loc-frnt-cpr-001"),Sid("tom-gen-enmy-loc-frnt-cpr-002")}},
        {Behind, {Sid("tom-gen-enmy-loc-bhnd-cpr-001"),Sid("tom-gen-enmy-loc-bhnd-cpr-003")}},
        {Left, {Sid("tom-gen-enmy-loc-left-cpr-001"),Sid("tom-gen-enmy-loc-left-cpr-002")}},
        {Right, {Sid("tom-gen-enmy-loc-right-cpr-001"),Sid("tom-gen-enmy-loc-right-cpr-002")}},
        {Above, {Sid("tom-gen-enmy-loc-up-cpr-001"),Sid("tom-gen-enmy-loc-up-cpr-002")}},
        {Below, {Sid("tom-gen-enmy-loc-dwn-cpr-001"),Sid("tom-gen-enmy-loc-dwn-cpr-002")}}
    }}},
    Voice{"joel",Warn,{Sid("joe-gen-warn-plyr-cpr-001"),Sid("joe-gen-warn-plyr-cpr-003")}, {{
        {Forward, {Sid("joe-gen-enmy-loc-frnt-cpr-001"),Sid("joe-gen-enmy-loc-frnt-cpr-002")}},
        {Behind, {Sid("joe-gen-enmy-loc-bhnd-cpr-001"),Sid("joe-gen-enmy-loc-bhnd-cpr-003")}},
        {Left, {Sid("joe-gen-enmy-loc-left-cpr-001"),Sid("joe-gen-enmy-loc-left-cpr-002")}},
        {Right, {Sid("joe-gen-enmy-loc-right-cpr-001"),Sid("joe-gen-enmy-loc-right-cpr-002")}},
        {Above, {Sid("joe-gen-enmy-loc-up-cpr-001"),Sid("joe-gen-enmy-loc-up-cpr-002")}},
        {Below, {Sid("joe-gen-enmy-loc-dwn-cpr-001"),Sid("joe-gen-enmy-loc-dwn-cpr-002")}}
    }}},
    Voice{"lev",Warn,{Sid("lev-gen-warn-plyr-cpr-001"),Sid("lev-gen-warn-plyr-cpr-006")}, {{
        {Forward, {Sid("lev-gen-enmy-loc-frnt-cpr-001"),Sid("lev-gen-enmy-loc-frnt-cpr-002")}},
        {Behind, {Sid("lev-gen-enmy-loc-bhnd-cpr-001"),Sid("lev-gen-enmy-loc-bhnd-cpr-003")}},
        {Left, {Sid("lev-gen-enmy-loc-left-cpr-001"),Sid("lev-gen-enmy-loc-left-cpr-002")}},
        {Right, {Sid("lev-gen-enmy-loc-right-cpr-001"),Sid("lev-gen-enmy-loc-right-cpr-002")}},
        {Above, {Sid("lev-gen-enmy-loc-up-cpr-001"),Sid("lev-gen-enmy-loc-up-cpr-002")}},
        {Below, {Sid("lev-gen-enmy-loc-dwn-cpr-001"),Sid("lev-gen-enmy-loc-dwn-cpr-002")}}
    }}},
    Voice{"yara",Warn,{Sid("yar-gen-warn-plyr-cpr-001"),Sid("yar-gen-warn-plyr-cpr-004")}, {{
        {Forward, {Sid("yar-gen-enmy-loc-frnt-cpr-001"),Sid("yar-gen-enmy-loc-frnt-cpr-002")}},
        {Behind, {Sid("yar-gen-enmy-loc-bhnd-cpr-001"),Sid("yar-gen-enmy-loc-bhnd-cpr-003")}},
        {Left, {Sid("yar-gen-enmy-loc-left-cpr-001"),Sid("yar-gen-enmy-loc-left-cpr-002")}},
        {Right, {Sid("yar-gen-enmy-loc-right-cpr-001"),Sid("yar-gen-enmy-loc-right-cpr-002")}},
        {Above, {Sid("yar-gen-enmy-loc-up-cpr-001"),Sid("yar-gen-enmy-loc-up-cpr-002")}},
        {Below, {Sid("yar-gen-enmy-loc-dwn-cpr-001"),Sid("yar-gen-enmy-loc-dwn-cpr-002")}}
    }}},
    Voice{"manny",Warn,{Sid("man-gen-warn-plyr-cpr-002"),Sid("man-gen-warn-plyr-cpr-003")}, {{
        {Forward, {Sid("man-gen-enmy-loc-frnt-cpr-001"),Sid("man-gen-enmy-loc-frnt-cpr-002")}},
        {Behind, {Sid("man-gen-enmy-loc-bhnd-cpr-001"),Sid("man-gen-enmy-loc-bhnd-cpr-003")}},
        {LeftQuiet, {Sid("man-gen-enmy-loc-left-wh-001"),Sid("man-gen-enmy-loc-left-wh-002")}},
        {RightQuiet, {Sid("man-gen-enmy-loc-right-wh-001"),Sid("man-gen-enmy-loc-right-wh-002")}},
        {Above, {Sid("man-gen-enmy-loc-up-cpr-001"),Sid("man-gen-enmy-loc-up-cpr-002")}},
        {Below, {Sid("man-gen-enmy-loc-dwn-cpr-001"),Sid("man-gen-enmy-loc-dwn-cpr-002")}}
    }}},
    Voice{"mel",Warn,{Sid("mel-gen-warn-plyr-cpr-001"),Sid("mel-gen-warn-plyr-cpr-003")}, {{
        {Forward, {Sid("mel-gen-enmy-loc-frnt-cpr-001"),Sid("mel-gen-enmy-loc-frnt-cpr-002")}},
        {Behind, {Sid("mel-gen-enmy-loc-bhnd-cpr-001"),Sid("mel-gen-enmy-loc-bhnd-cpr-003")}},
        {Left, {Sid("mel-gen-enmy-loc-left-cpr-001"),Sid("mel-gen-enmy-loc-left-cpr-002")}},
        {Right, {Sid("mel-gen-enmy-loc-right-cpr-001"),Sid("mel-gen-enmy-loc-right-cpr-002")}},
        {Above, {Sid("mel-gen-enmy-loc-up-cpr-001"),Sid("mel-gen-enmy-loc-up-cpr-002")}},
        {Below, {Sid("mel-gen-enmy-loc-dwn-cpr-001"),Sid("mel-gen-enmy-loc-dwn-cpr-002")}}
    }}}
};
inline const Voice* ForLook(Id look){
    const auto* outfit=nr::FindLook(look);
    if(!outfit)return nullptr;
    const std::string_view name=outfit->name;
    const auto character=name.substr(0,name.find('-'));
    for(const auto& voice:Voices)if(character==voice.character)return &voice;
    return nullptr;
}
inline Id Select(Id look,Id sequence,Direction direction=Direction::Unknown){
    const auto* voice=ForLook(look);
    if(!voice)return 0;
    const auto index=static_cast<std::size_t>(direction);
    const auto& takes=index<voice->directions.size()&&voice->directions[index].event?
                      voice->directions[index].takes:voice->takes;
    return takes[sequence%takes.size()];
}
struct ImportedLine {
    Direction direction;
    Id event,stream;
    unsigned phrase;
    Id subtitle;
    const char* text;
};
constexpr Id SubtitleKey(std::string_view name){
    Id value=0xcbf29ce484222325ULL;
    for(char c:name){
        if(c=='-')c='_';
        else if(c>='a'&&c<='z')c=static_cast<char>(c-'a'+'A');
        value=(value^static_cast<unsigned char>(c))*0x100000001b3ULL;
    }
    return value;
}
// Equal phrase numbers within a direction denote alternate recordings with identical words.
inline constexpr std::array Imported={
#define ELLIE_MARK(direction,event,phrase,name,text) ImportedLine{Direction::direction,event,Sid(name),phrase,SubtitleKey(name),text},
#include "ellie_mark_lines.inc"
#undef ELLIE_MARK
};
template<class HasGrant>
inline const char* MarkCaption(Id key,bool subtitleDatabase,HasGrant&& grant){
    if(subtitleDatabase)for(const auto& line:Imported)
        if(line.subtitle==key)return grant(line)?line.text:nullptr;
    return nullptr;
}
struct Rotation {
    std::array<unsigned,4> steps{};
    std::array<std::array<bool,3>,4> alternate{};
    Id Next(Direction direction){
        const auto index=static_cast<size_t>(direction);
        if(index>=steps.size())return 0;
        auto& step=steps[index];
        unsigned phrase=step%2;
        if(direction==Direction::Front){
            // Alternate the two short readings, inserting the long line every sixth mark.
            phrase=step%6==5?2:(step%6+step/6)%2;
        }
        step=(step+1)%(direction==Direction::Front?12:2);
        Id first{};
        for(const auto& line:Imported){
            if(line.direction!=direction||line.phrase!=phrase)continue;
            if(!first){first=line.stream;continue;}
            auto& second=alternate[index][phrase];
            const auto take=second?line.stream:first;
            second=!second;
            return take;
        }
        return first;
    }
};
inline const ImportedLine* ImportedTake(Id take){
    for(const auto& line:Imported)if(line.stream==take)return &line;
    return nullptr;
}
inline const Voice* ForPlayer(unsigned character,Id look){
    if(character==0)return &Voices.front(); // The physical No Return character index for Ellie.
    const auto* voice=ForLook(look);
    return voice==&Voices.front()?nullptr:voice;
}
inline Id Choose(const Voice* voice,Id sequence,Direction direction,bool imported,Rotation& rotation){
    if(!voice)return 0;
    if(voice==&Voices.front()&&imported){
        if(const auto take=rotation.Next(direction))return take;
    }
    const auto index=static_cast<size_t>(direction);
    const auto& pair=index<voice->directions.size()&&voice->directions[index].event?
                     voice->directions[index].takes:voice->takes;
    return pair[sequence%pair.size()];
}
inline Id EventFor(const Voice& voice,Id take){
    if(!take)return 0;
    if(&voice==&Voices.front())if(const auto* line=ImportedTake(take))return line->event;
    if(voice.takes[0]==take||voice.takes[1]==take)return voice.event;
    for(const auto& line:voice.directions)
        if(line.takes[0]==take||line.takes[1]==take)return line.event;
    return 0;
}
inline Id EventFor(Id look,Id take){
    const auto* voice=ForLook(look);
    return voice?EventFor(*voice,take):0;
}
// Resolve the body belonging to the marker on this machine before entering VOX.
template<class Session,class Resolve,class Submit>
inline Submission SubmitOnBoundSeat(const Session& session,bool remote,std::uintptr_t actor,Id now,
        Resolve&& resolve,Submit&& submit){
    if(!session.Ready(now))return Submission::AudioBodies;
    const auto owner=remote?session.peer:session.mine;
    if(!actor||resolve(owner)!=actor)return Submission::AudioOwner;
    return submit(owner);
}
// Apply the stock exact-stream checks in read order. An empty result permits
// the caller to enter the submitter after it has verified the component owner.
template<class ReadField>
inline std::optional<Submission> ExactStreamRefusal(std::uintptr_t image,std::uintptr_t actor,
        std::uintptr_t component,Id markerLook,Id take,Id event,ReadField&& read,bool physicalEllie=false){
    std::int32_t queued{};
    if(!read(image+MarkQueueCountRva,queued)||!MarkQueueAvailable(queued))return Submission::Queue;
    Id actual{},processType{},voiceCharacter{};
    if(!read(actor+0x180,actual)||actual!=markerLook)return Submission::ActorLook;
    if(!read(actor+0x48,processType)||!processType||processType==Sid("NetCharacter"))return Submission::ProcessType;
    if(!read(component+0x660,voiceCharacter)||(!physicalEllie&&!voiceCharacter))return Submission::Character;
    if((physicalEllie?EventFor(Voices.front(),take):EventFor(actual,take))!=event)return Submission::Take;
    return std::nullopt;
}
inline bool Allowed(Id take){
    for(const auto& voice:Voices)if(EventFor(voice,take))return true;
    return false;
}
}
