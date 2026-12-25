#pragma once
#include "../src/audio_wire.hpp"
#include "../src/audio_identity.hpp"
#include "../src/combat_voice_queue.hpp"
#include "../src/melee_audio.hpp"
#include "../src/host_audio.hpp"
#include "../src/lib/enemy/wire.hpp"
#include <limits>

inline void R15AudioUnits(){
    namespace ha=standalone::r15_host_audio;
    namespace combat=standalone::guest_combat;
    constexpr std::uintptr_t base=0x140000000;
    Check(ha::MeleeType(base+combat::HitEvent2,base,1,12)&&!ha::MeleeType(base+combat::HitEvent,base,1,12)&&
          !ha::MeleeType(base+combat::HitEvent2,base,3,12)&&!ha::MeleeType(base+combat::HitEvent2,base,1,18000),
          "host audio requires r97's melee-specific retail event, attack type and bounded amount");
    Check(ha::Finishing(combat::FinisherReturn,0,0,1,0)&&!ha::Finishing(combat::FinisherReturn,0,0,0,0)&&
          !ha::Finishing(combat::FinisherReturn-1,0,0,1,0),"only the pinned native finisher call can identify a direct debit");
    ha::Watch outer{411},inner{411};
    ha::Begin(outer,nullptr);ha::contactWatch.Set(&outer);ha::Note(411);
    ha::Begin(inner,&outer);ha::contactWatch.Set(&inner);ha::Note(411);ha::contactWatch.Set(&outer);
    Check(ha::End(inner)&&!ha::End(outer),"only the innermost attributable HP write can publish a repeated native melee debit");
    ha::Watch other{512};ha::contactWatch.Set(nullptr);ha::Begin(other,nullptr);ha::Note(512);
    Check(!ha::End(other),"a different source writing the victim during a melee call prevents attribution");
    namespace w=standalone::r15_audio::wire;
    namespace ground=standalone::r15_audio::ground;
    namespace identity=standalone::r15_audio::identity;
    using nr_contact_audio::Cue;
    const nr_enemy::Link host{101,202,3,9,1000,true,true,true};
    auto guest=host;guest.host=false;
    const auto grit=Cue("sfx-ellie-stealth-heel-dirt-hard"),step=Cue("footstep-run");
    const auto male=Cue("sfx-mlb-heel-dirt-hard"),mud=Cue("footstep-mud");
    Check(ground::Count==8860&&ground::Cue(step)&&ground::Cue(grit)&&ground::Cue(male)&&ground::Cue(mud)&&
          ground::Cue(Cue("sfx-abby-plant-dirt-hard"))&&!ground::Cue(nr_contact_audio::Blade),
          "retail Ellie, Abby and male ground banks retain authored terrain cues separately from melee impacts");
    w::Packet p{{w::Kind::Spatial,3,grit,Cue("left-foot")},guest,10,18};
    auto encoded=w::Encode(p);w::Packet decoded;
    Check(w::Decode(encoded,decoded)&&decoded.event.cue==grit&&decoded.event.joint==p.event.joint&&
          decoded.event.mode==3&&w::Accept(decoded,host,1020),"P2's exact authored surface sound and stance joint reach the host");
    Check(!w::Accept(decoded,guest,1020)&&!w::Accept(decoded,host,1501),"self echo and a stale peer are refused");
    auto next=host;++next.encounter;Check(!w::Accept(decoded,next,1020),"the same boot pair in a new encounter cannot reuse the sound");
    p.event={w::Kind::Spatial,2,male};p.link=host;
    Check(w::Decode(w::Encode(p),decoded)&&w::Accept(decoded,guest,1020),"host footsteps follow the guest's partner body");
    p.event.joint=9;Check(!w::Valid(p),"stock body-attached sounds cannot supply an unrelated joint");
    p.event={w::Kind::Spatial,2,0x7fffffffffffffffULL};Check(!w::Valid(p),"a nonexistent sound bank is refused");
    p.event={w::Kind::Effort,1,0x98ab893f97c01f0eULL};
    Check(w::Valid(p)&&w::Decode(w::Encode(p),decoded)&&decoded.event.mode==1,"r97's real ordinary-swing voice keeps its request mode");
    p.event.cue=Cue("vox-eff-gen-fight-take-med");
    Check(w::Valid(p)&&w::Decode(w::Encode(p),decoded)&&decoded.event.cue==p.event.cue,"a hit player's hurt voice reaches the other PC");
    p.event.cue=Cue("vox-eff-inf-hit-melee");Check(!w::Valid(p),"an infected voice cannot pass as a player's");
    {
        w::PainGate gate;unsigned sent{};
        for(unsigned at:{1000u,1000u,1008u,1020u})sent+=gate.Pass(1,at);
        Check(sent==1&&gate.Pass(2,1020)&&gate.Pass(1,1064)&&gate.Pass(1,1288)&&gate.Pass(1,1620),"repeated frames of one hurt voice are sent once and each later hit again");
        {
            // Hits 320 ms apart. The first plays from its packet, stock starts the second itself.
            namespace cv=standalone::r15_audio::combat_voice;
            cv::History history;const cv::Key key{{7,8,9},10,11};const cv::Occurrence one{{1,2,3},1},two{{1,2,3},2};
            constexpr auto window=cv::History::HurtWindow;cv::Id ticket{};
            Check(history.Begin(key,1096,ticket,one,1064,true,window)==cv::Result::Entered&&
                  history.Begin(key,1320,ticket,{},0,true,window)==cv::Result::Covered&&
                  history.Begin(key,1416,ticket,two,1384,true,window)==cv::Result::Entered,"each of two close hits keeps one hurt voice");
        }
        w::PainGate mixed;
        Check(mixed.Pass(1,1000)&&mixed.Pass(2,1016)&&!mixed.Pass(1,1032)&&!mixed.Pass(2,1048),
              "another hurt voice in between does not send the first one again");
    }
    p.event={w::Kind::Impact,0,nr_contact_audio::Blade,0,77,2,{1.f,2.f,3.f}};
    Check(w::Valid(p)&&w::Decode(w::Encode(p),decoded)&&decoded.event.point==p.event.point&&decoded.event.ordinal==2,
          "confirmed melee follows the matched occurrence and its measured contact position");
    p.link=guest;Check(!w::Valid(p),"the guest cannot mint authoritative impacts");p.link=host;
    namespace paired=standalone::r20_melee_audio;
    const std::array moves{Cue("fist-kick-face-kill-sync"),Cue("fist-inf-face-grab-finisher-sync"),
        Cue("fist-inf-leg-kick-punch-sync"),Cue("fist-stun-throw-finisher-sync"),
        Cue("fist-grab-back-head-knee-kill-sync"),Cue("fist-inf-left-hammer-fist-sync")};
    for(const auto move:moves){
        const auto cues=paired::PairedCues(move);
        w::Packet effort{{w::Kind::Effort,0,cues.effort},guest,25,10};
        auto impact=p;impact.event.cue=cues.impact;
        Check(w::Valid(effort)&&w::Decode(w::Encode(effort),decoded)&&decoded.event.cue==cues.effort&&w::Valid(impact),
              "every observed paired fist move has an allowed owned effort and authoritative contact");
        impact.event.cue=cues.infectedImpact;
        Check(w::Valid(impact)&&w::Decode(w::Encode(impact),decoded)&&decoded.event.cue==cues.infectedImpact,
              "the receiver recognizes the original infected bank for each measured move");
    }
    Check(paired::PairedCues(moves[0]).infectedImpact==Cue("sfx-unarmed-hit-kick-head-skin-inf")&&
          paired::PairedCues(moves[4]).infectedImpact==Cue("sfx-unarmed-hit-knee-face-skin-inf")&&
          paired::PairedCues(moves[2]).impact==nr_contact_audio::Fist&&
          !paired::PairedCues(Cue("switchblade-wall-attack-1-hit")).impact&&!paired::PairedCues(0).effort,
          "kick and knee use their recorded families, while an unrelated paired move cannot synthesize an unarmed cue");
    const identity::Body owner{0x10000,81,7},victim{0x11000,82,8},replacement{0x11000,83,9};
    paired::PairedEffort episode;
    Check(!episode.Observe(0,moves[0],owner,victim,1000,false)&&!episode.Observe(16,moves[0],owner,owner,1000,false)&&
          !episode.Observe(16,Cue("a-different-pair"),owner,victim,1000,false)&&
          episode.Observe(17,moves[0],owner,victim,1000,false)&&!episode.Fallback(1144)&&
          episode.Fallback(1145)==paired::PairedCues(moves[0]).effort,
          "a certified local pair grants its stock request 145 ms before an exertion fallback");
    episode.sent=true;
    Check(episode.Observe(17,moves[0],owner,victim,1170,false)&&!episode.Fallback(1230)&&
          !episode.Observe(17,moves[0],owner,replacement,1180,false)&&!episode.Observe(17,moves[0],owner,victim,1190,false),
          "one published source effort covers repeated observations and an old participant cannot reopen it");
    Check(episode.Observe(18,moves[0],owner,replacement,1200,true)&&!episode.Fallback(1345)&&
          episode.Observe(19,moves[4],owner,victim,1400,false)&&!episode.Observe(18,moves[0],owner,victim,1450,false)&&
          episode.Fallback(1545)==paired::PairedCues(moves[4]).effort,
          "an immediately preceding native owner voice covers its pair and the next genuine episode can sound");
    episode.End(18);Check(episode.Active(1550),"a delayed end for an older pair preserves the current effort");
    episode.End(19);
    Check(!episode.Observe(19,moves[4],owner,victim,1575,false)&&
          episode.Observe(20,moves[4],owner,victim,1600,false)&&!episode.Observe(20,moves[4],owner,victim,1950,false),
          "a locally ended or expired move cannot synthesize another effort");
    using paired::SoundState;
    Check(paired::Readiness(99,false)==SoundState::Ready&&paired::Readiness(99,true)==SoundState::Ready&&
          paired::Readiness(1,true)==SoundState::Pending&&paired::Readiness(1,false)==SoundState::Failed&&
          paired::Readiness(-1,true)==SoundState::Failed,
          "immediate native readiness is sufficient, pending audio needs a live token, and invalidated sounds cannot cover a hit");
    p.event.point[1]=std::numeric_limits<float>::quiet_NaN();Check(!w::Valid(p),"corrupt impact coordinates cannot enter native playback");
    Check(w::Measured(20,0)&&w::Measured(100,91)&&!w::Measured(20,20)&&!w::Measured(5,10)&&
          !w::Measured(std::numeric_limits<float>::infinity(),10)&&!w::Measured(5,-1),"only a measured finite health debit enables an impact");
    w::Window seq;Check(seq.Take(10)&&seq.Take(12)&&seq.Take(11)&&!seq.Take(10)&&!seq.Take(11)&&seq.Take(76)&&
          !seq.Take(12),"signed retransmits emit one contact while independent out-of-order contacts survive");
    encounter_join::Digest key{};key.fill(17);const nr_enemy::Signer signer(key);
    std::array<std::uint8_t,w::Bytes> signedPacket{};const auto mac=signer.Mac(encoded);
    std::copy(encoded.begin(),encoded.end(),signedPacket.begin());std::copy(mac.begin(),mac.end(),signedPacket.begin()+w::Payload);
    const auto verify=[&](auto data,auto signature){const auto wanted=signer.Mac(data);return std::equal(wanted.begin(),wanted.end(),signature.begin(),signature.end());};
    Check(w::Open(signedPacket,verify,decoded)&&w::Accept(decoded,host,1020),"a peer-signed game sound enters the decoder");
    signedPacket[44]^=1;Check(!w::Open(signedPacket,verify,decoded),"changing the owner cue after signing fails verification");
    auto bad=encoded;bad[7]=1;Check(!w::Decode(bad,decoded)&&!w::Decode(std::span(encoded).first(20),decoded),
          "reserved fields and truncated spatial packets are rejected before dispatch");
    alignas(16) std::array<unsigned char,256> actor{},moved{};
    alignas(16) std::array<std::uintptr_t,2> entry{},slot{};
    const auto a=reinterpret_cast<std::uintptr_t>(actor.data()),b=reinterpret_cast<std::uintptr_t>(moved.data());
    const auto h=reinterpret_cast<std::uintptr_t>(entry.data());const std::uint64_t id=777;const unsigned generation=9;
    std::memcpy(actor.data()+0x80,&h,sizeof(h));std::memcpy(actor.data()+0x94,&generation,4);std::memcpy(actor.data()+0xc0,&id,8);
    entry[1]=a;slot={h,generation};
    const auto who=identity::BodyOf(a);const auto field=reinterpret_cast<std::uintptr_t>(slot.data());
    Check(who&&identity::Handle(field)==who&&identity::Resolve(who)==a,"audio requires the native handle backlink and live generation");
    moved=actor;entry[1]=b;
    Check(identity::Resolve(who)==b&&!identity::BodyOf(a),"a moved body is resolved through its original handle");
    ++slot[1];Check(!identity::Handle(field),"a recycled sound owner is rejected");
    moved[0xc]=1;Check(!identity::Resolve(who),"destroyed victims and partner emitters cannot be played");
}
