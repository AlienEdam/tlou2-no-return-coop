#pragma once
#include <array>
#include <cstdint>

namespace standalone::r97_roots {
struct Key {
    std::uint64_t scope{},spawner{};
    std::uint16_t occurrence{};
    std::uint64_t episode{};
    bool operator==(const Key&) const=default;
};
struct Pose {
    std::array<float,4> position{0,0,0,1};
    std::array<float,4> rotation{0,0,0,1};
    bool operator==(const Pose&)const=default;
};
struct Clock {std::int64_t first{},last{},offset{};std::uint64_t timeline{};};
struct ClockRead {enum Step {Preview,Roster,Advance};std::uint64_t permit{};Step step{Advance};std::uint64_t carriedStream{},releasedStream{};};
std::int64_t Presented(std::uint64_t timeline,std::uint64_t nowUs,ClockRead job={});
std::array<std::uint64_t,2> PlaybackCounts();
struct Draw {std::uintptr_t actor{};std::uint64_t binding{},stream{};std::int64_t time{};float recovery{1};bool gap{};std::uint64_t timeline{};bool heldPose{};std::uint32_t sequence{};};
struct Display {Pose pose{};Clock clock{};std::int64_t sourceUs{};};
void EnableFrameClock(bool ordinary);
void* FrameEvent();
void Wake();
bool Push(Key key,std::uint32_t sequence,std::uint32_t capturedUs,const Pose& root,std::uint64_t nowMs,std::uint64_t nowUs);
bool PushClock(Key key,std::uint32_t sequence,std::uint32_t capturedUs,std::uint64_t nowMs,std::uint64_t nowUs);
void Retire(Key key);
bool Sample(Key key,std::uint64_t nowUs,Display& out);
bool AtDraw(Key key,const Draw& draw,std::uint64_t nowMs,Display& out,std::uint64_t infectedNowUs=0);
std::uint64_t HeldInfectedAdvances();
bool Timing(Key key,Clock& clock);
bool Unwrap(Key key,std::uint32_t capturedUs,std::int64_t& hostTime);
}
