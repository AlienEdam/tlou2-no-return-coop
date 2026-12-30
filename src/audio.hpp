#pragma once
#include "lib/enemy/types.hpp"
#include <array>
#include <functional>
#include <span>
#include <string>

namespace standalone::ping_voice {enum class Submission : unsigned char;}
namespace standalone::exposure_cue {struct Room;}
namespace standalone::voice_lines {struct Line;}
namespace standalone::player_fire_twelve_weeks {struct Scope;}
namespace standalone::player_shots {struct Event;struct Context;struct HideoutGroundScope;struct SoundAttempt;enum class Presentation;}
namespace standalone::r15_audio {
using Id=std::uint64_t;
using Span=std::span<const std::uint8_t>;
using Mac=std::array<std::uint8_t,32>;
using Verify=std::function<bool(Span,Span)>;
using Sign=std::function<Mac(Span)>;
using Tx=std::function<bool(Span)>;
using Enemy=std::uintptr_t(*)(void* context,Id spawner,std::uint16_t ordinal);
bool Install(std::uintptr_t game);
bool SpotAudioReady(const exposure_cue::Room& room,Id now);
void Link(const nr_enemy::Link& link,Id now);
void Bodies(std::uintptr_t local,std::uintptr_t peer,Id now);
bool EllieBankReady();
ping_voice::Submission MarkVoice(std::uintptr_t actor,Id look,Id take,bool remote,bool physicalEllie);
ping_voice::Submission SpeakLine(std::uintptr_t actor,const voice_lines::Line& line,Id now);
void VoiceStarted(std::uintptr_t component,Id event,Id now);
void Swing(std::uintptr_t local,Id move,Id now);
void PairedSwing(std::uintptr_t local,std::uintptr_t victim,Id move,Id episode,Id now);
void EndPairedSwing(Id episode);
std::uintptr_t SetContactVictim(std::uintptr_t victim);
Id SetStockFlinchSerial(Id serial);
void MeleeDebit(std::uintptr_t attacker,std::uintptr_t victim,Id spawner,std::uint16_t ordinal,
                float before,float after,bool blade,Id now,Id move=0,bool fists=false,Id stockSerial=0,Id wound=0);
bool Marker(Span wire);
bool Receive(Span wire,Id now,const Verify& verify);
void Send(Id now,const Sign& sign,const Tx& transmit);
void Present(void* context,Id now,Enemy resolve);
bool HideoutPending();
void PresentHideout(void* context,Id now,const player_shots::HideoutGroundScope& hub);
void PlayerMuzzle(const player_shots::Context&,std::uintptr_t localActor,const std::array<float,3>& start,Id now);
void PumpPlayerShotSources(Id now);
void PresentFireSound(const player_fire_twelve_weeks::Scope&);
player_shots::Presentation PresentPlayerShot(const player_shots::Event&,std::uintptr_t remoteActor,player_shots::SoundAttempt&);
player_shots::Presentation PresentPlayerVisual(const player_shots::Event&,std::uintptr_t remoteActor);
std::string Status();
}
