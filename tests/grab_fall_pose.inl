// SPDX-License-Identifier: GPL-3.0-only
namespace grab_replay=standalone::grab_replay;
unsigned prone{},controls{},qualifiedFalls{},proneFalls{};
bool resident{};
namespace retail {constexpr int Commands=0,Prone=1;}
void Control(void*,int,std::initializer_list<U> mask){if(mask.size()==2)++controls;}
bool Control(void*,int){++prone;return true;}
std::optional<int> Stance(void*){return prone?retail::Prone:2;}
namespace performers {
// GUARDS
struct Show {Mode mode=Mode::Off;} show;
float Resident(U,U){return resident?1.f:0.f;}
bool AdoptFall(std::optional<float>){return false;}
}
struct Api {
    float Seconds(U,U){return 1.f;}
    std::optional<float> CurrentPhase(U,U){return {};}
    bool PlayLayer(U,U,void*,float,float,auto live){return live();}
} api;
struct Playback {
    U fallEpisode{},fallClip{};
    performers::FallLife fallLife{};
    struct Tune {U fallMs=700;} tune;
} p;
void ProneEvent(Playback&,const Seats&,const char*){}
void Present(void* vm,const Seats& s,const rv::View& view,U now){
    presented=now;offer=view.patientOffer||view.canOffer;sampledHold=s.interactHeld;
    if(lostContext)return;
// FALL
// COMMANDS
}
