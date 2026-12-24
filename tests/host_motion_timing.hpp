#pragma once
#include "../src/host_motion_timing.hpp"
#include "../src/host_motion_feet.hpp"
#include <fstream>
#include <iomanip>
#include <stdexcept>

namespace host_timing_tests {
namespace hm=standalone::host_motion;
namespace ht=standalone::host_timing;
inline void Check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
inline hm::Source Source(hm::Time sequence,hm::Time now,unsigned stamp,float x){
    hm::Source s{};s.sequence=sequence;s.captured=stamp;s.received=now;s.pose.position[0]=x;return s;
}
inline void Run(){
    hm::History history;ht::Playback playback;
    const auto packet=[&](unsigned seq,hm::Time now,unsigned stamp,float x){
        auto s=Source(seq,now,stamp,x);if(!history.Push(s))return false;
        playback.clock.Packet(s);return true;
    };
    const unsigned origin=0xffff0000u;
    Check(packet(1,1000000,origin,0),"seed authenticated track");
    Check(playback.clock.delay==42000,"start 42 ms behind");
    playback.clock.Clip(1,1,origin);
    Check(packet(2,1030000,origin+30000,.3f)&&packet(4,1091000,origin+90000,.9f),"lost packet and wrapped capture");
    Check(!packet(3,1092000,origin+60000,20),"reordered and duplicate cannot rewind the track");
    playback.clock.Clip(1,1,origin+45000);
    auto first=playback.Select(history,1,1091000,1091000);
    Check(first.Ready()&&first.capture==origin+45000&&std::abs(first.pose.position[0]-.45f)<.00001f,"body clamps to the already received animation edge");
    playback.clock.Clip(1,1,origin+90000);
    const auto second=playback.Select(history,2,1107000,1107000);
    Check(second.capture-origin>=45000&&second.capture-origin<=63000,"causal forward clock has bounded slew");
    auto submitted=second;
    Check(playback.Confirm(history,submitted,2,origin+30000)&&submitted.capture==origin+30000&&std::abs(submitted.pose.position[0]-.3f)<.0001f,"single evaluated animation endpoint retimes the body");
    Check(!playback.Confirm(history,submitted,2,origin-1000),"out-of-history held animation cannot invent a root");
    const auto after=playback.Select(history,3,1180000,1180000);
    Check(after.pose.position[0]<=.90001f,"pause holds at the received endpoint");
    Check(!playback.Select(history,4,1250000,1250000).Ready(),"paused host expires");
    history.Reset();playback.Reset();
    Check(!playback.clock.latest&&!playback.clock.HaveClips()&&!playback.handback.drawFrame,"reconnect clears both timelines and the prior rig");
    Check(packet(1,2000000,7,77),"recycled enemy accepts its new first sequence");
    const auto recycled=playback.Select(history,1,2000000,2000000);
    Check(recycled.Ready()&&recycled.pose.position[0]==77,"recycled enemy starts at its own position");
    for(unsigned n=1;n<=8;++n){
        Check(packet(1+n,2000000+30000*n,7,77),"host can keep sending a paused stamp");
        Check(playback.Select(history,1+n,2000000+30000*n,2000000+30000*n).capture==7,"paused host never advances");
    }
    Check(packet(10,2270000,30007,78)&&playback.clock.delay==42000,"resume reseeds from this receipt");
    ht::Playback independent;
    Check(!independent.clock.latest&&!independent.handback.active,"separate clock per enemy");
}
inline void BlendControls(){
    ht::Handback h;hm::Pose drawn{},target{};drawn.rotation={0,0,0,1};target.position={.27f,0,0};
    target.rotation={0,.19866933f,0,.98006658f};hm::Pose result{};
    h.Draw(10,1000000,drawn);h.pending=true;
    Check(h.Apply(11,1016000,target,result)&&result==drawn&&h.started==1,"first handback is exactly the last displayed transform");
    auto prev=result;h.Draw(11,1016000,result);
    for(unsigned i=1;i<=5;++i){
        Check(h.Apply(11+i,1016000+16000*i,target,result),"bounded blend follows target");
        Check(ht::Distance(prev,result)<=.0961&&ht::Angle(prev,result)<=.1281,"linear and angular speed bounded");prev=result;h.Draw(11+i,1016000+16000*i,result);
    }
    Check(!h.active&&h.finished==1&&result==target,"short blend finishes");
    ht::Handback passing;passing.Draw(10,1000000,drawn);passing.pending=true;hm::Pose moving{};
    moving.position[0]=-.12f;Check(passing.Apply(11,1016000,moving,result),"moving host handback starts");passing.Draw(11,1016000,result);
    for(unsigned n=1;n<=5;++n){
        prev=result;moving.position[0]=-.12f+.035f*n;
        Check(passing.Apply(11+n,1016000+16000*n,moving,result),"moving host blends through the drawn position");
        Check(result.position[0]>=prev.position[0]-.01001f,"approaching root avoids a centimetre backwards twitch");
        passing.Draw(11+n,1016000+16000*n,result);
    }
    Check(!passing.active&&result==moving,"moving handback meets the chosen capture");
    h.Draw(18,1110000,drawn);h.pending=true;h.Apply(19,1126000,target,result);h.Stop();
    Check(!h.active&&h.cut==1,"attack during blend revokes the pose immediately");
    h.Draw(20,1142000,drawn);h.pending=true;target.position[0]=2;
    Check(!h.Apply(21,1158000,target,result)&&h.large==1&&!h.active,"large gap explicitly requests ordinary correction");
    h.pending=true;Check(!h.Apply(26,1180000,target,result)&&h.missing==1,"stale or missing final draw cannot seed a blend");
}
inline void MeasureControls(){
    ht::MotionMeter meter;ht::Measurements measured;
    for(unsigned i=0;i<13;++i){
        measured={};const auto x=i==6?5:i;
        meter.Add({i+1,1000000+16000ull*i,{float(x)*.032f,0,0}},measured);
    }
    Check(measured.stallFrame==7&&measured.stall&&meter.moving==1&&meter.stalls==1,"stall uses a centered moving window");
    std::array<std::uint64_t,48> rig{},art{};
    using nr_contact_audio::Cue;
    const std::array<std::array<std::uint64_t,2>,2> names={{{Cue("l_ball"),0},{Cue("r_ball"),0}}};
    std::array<nr_enemy::pose::NativePose,2> world{};std::uint64_t mask=3;
    const auto put=[](auto& storage,unsigned offset,const auto& value){std::memcpy(reinterpret_cast<char*>(storage.data())+offset,&value,sizeof(value));};
    put(rig,0x28,reinterpret_cast<std::uintptr_t>(art.data()));put(art,0x68,reinterpret_cast<std::uintptr_t>(names.data()));
    put(art,0x44,2u);put(art,0x48,2u);put(rig,0xe8,reinterpret_cast<std::uintptr_t>(world.data()));put(rig,0xa0,reinterpret_cast<std::uintptr_t>(&mask));
    world[0].position={1,.04f,2,1};world[1].position={1,.25f,2,1};
    ht::FootReader feet;const auto address=reinterpret_cast<std::uintptr_t>(rig.data());
    measured={};feet.Read(address,5,0,measured);
    Check(measured.feet[0]&&measured.feet[1]&&!measured.footTravel[0],"two native active world rows, no invented first step");
    world[0].position[0]+=.09f;measured={};feet.Read(address,6,0,measured);
    Check(measured.footTravel[0]&&std::abs(*measured.footTravel[0]-.09f)<.00001f&&!measured.footTravel[1],"planted foot slides nine cm while lifted foot is excluded");
    mask=1;measured={};feet.Read(address,7,0,measured);
    Check(!measured.feet[1]&&!measured.footTravel[0],"unresolved foot mask leaves unknown plant state");
    ht::Playback active;hm::Pose start{},end{};end.position[0]=.2f;active.handback.Draw(1,100000,start);active.handback.pending=true;
    hm::Pose result{};Check(active.handback.Apply(2,116000,end,result),"blend opens before relocation");
    active.Reset();Check(!active.handback.active&&!active.handback.drawFrame&&active.handback.cut==1,"relocation or retirement cuts the blend and clears its drawn origin");
}
// Sizes from the last recorded session: returns after reactions and fights that
// used to appear on the host's position in one frame.
inline void GlideControls(){
    const auto place=[](float x,float z){hm::Pose p{};p.position={x,0,z};p.rotation={0,0,0,1};return p;};
    for(const float gap:{.52f,.74f,.89f,1.04f,1.78f,3.06f,3.9f})for(const unsigned stepUs:{8000u,16000u,33000u})for(const float run:{0.f,3.f,6.f}){
        ht::Handback h;const auto from=place(gap,0);hm::Pose shown{};hm::Time now=1000000,frame=10;
        h.Draw(frame,now,from);h.pending=true;
        const auto host=[&](hm::Time t){return place(0,run*float(t-1000000)*1.e-6f);};
        auto before=from;float remaining=gap+run*.034f;bool first=true;hm::Time began{};
        for(unsigned n=0;n<400;++n){
            now+=stepUs;++frame;const auto target=host(now);
            Check(h.Apply(frame,now,target,shown,true),"a long return keeps a position every frame");
            if(first){began=now;Check(shown==from&&h.large==1&&h.started==1,"a long return starts from the last displayed pose");first=false;}
            const float left=ht::Distance(shown,target);
            Check(left<=gap+run*.17f+.0005f&&(run||left<=remaining+.0005f),"a running host stretches the return only briefly");
            if(n)Check(ht::Distance(before,shown)<=1.5f*(float(ht::Handback::GlideSpeed)+run)*float(stepUs)*1.e-6f+.002f,"no visible frame can jump");
            remaining=left;before=shown;h.Draw(frame,now,shown);
            if(!h.active)break;
        }
        Check(!h.active&&h.finished==1&&!h.cut&&shown==host(now),"the return always ends exactly on the host");
        Check(now-began<=ht::Handback::GlideTime(gap+.3f,0)+stepUs,"a running host cannot extend the return");
        const auto later=host(now+stepUs);Check(h.Apply(frame+1,now+stepUs,later,shown,true)&&shown==later,"ordinary motion follows the host again");
    }
    const auto start=[&](float gap,bool allowed){ht::Handback h;hm::Pose out{};h.Draw(10,1000000,place(gap,0));h.pending=true;const bool ok=h.Apply(11,1016000,place(0,0),out,allowed);return std::pair{h,ok};};
    Check(!start(4.01f,true).second&&start(4.01f,true).first.large==1,"a separation beyond four metres is still corrected at once");
    Check(!start(1.f,false).second,"callers that did not ask keep the immediate correction");
    Check(start(.3f,true).first.glide==0&&start(.3f,true).second,"short returns keep the existing ease");
    hm::Pose out{};
    {auto h=start(3.f,true).first;h.Draw(11,1016000,place(3.f,0));h.Stop();h.pending=false;
     Check(!h.glide&&!h.active&&h.cut==1&&h.Apply(12,1032000,place(0,0),out,true)&&out==place(0,0),"a new reaction or fight ends the return");}
    {auto h=start(3.f,true).first;h.Draw(11,1016000,place(3.f,0));
     Check(h.Apply(14,1064000,place(0,0),out,true)&&out!=place(0,0),"a few undrawn frames continue the same return");
     Check(!h.Apply(15,1016000+hm::FreshUs+1,place(0,0),out,true)&&!h.active,"an unseen enemy does not finish an old return");}
    {hm::History history;ht::Playback p;hm::Source s{};s.sequence=1;s.received=1000000;s.captured=5000;s.pose=place(0,0);
     Check(history.Push(s),"host sample");p.clock.Packet(s);p.OwnerTookOver(true);p.Draw(10,1000000,place(1.5f,0),"reaction");
     const auto c=p.SelectLocomotion(history,11,1016000,1016000);
     Check(c.Ready()&&c.pose==place(1.5f,0)&&p.handback.glide,"an infected return after a reaction starts where it was shown");}
    // The host comes back toward the displayed enemy and stops short of it, or turns
    // on the spot past the opposite facing. No frame may overshoot or flip.
    unsigned paths{};
    for(const float gap:{.6f,1.04f,3.06f,3.9f})for(const unsigned stepUs:{8000u,16000u,33000u})for(const float run:{2.f,6.f})for(const float stop:{.5f,.9f,1.5f}){
        ht::Handback h;hm::Pose shown{};hm::Time now=1000000,frame=10;h.Draw(frame,now,place(gap,0));h.pending=true;float reach{};
        for(unsigned n=0;n<400;++n){
            now+=stepUs;++frame;const float x=(std::min)(gap*stop,run*float(now-1000000)*1.e-6f);reach=(std::max)(reach,x);
            const float before=h.drawn.position[0];
            Check(h.Apply(frame,now,place(x,0),shown,true),"an approaching host keeps the return");
            if(h.glide)Check(shown.position[0]<=(std::max)(before,x)+.0001f&&shown.position[0]>=(std::min)(before,x)-.0001f,"each step goes toward the host");
            Check(shown.position[0]>=-.0001f&&
                  shown.position[0]<=(std::max)(gap,reach)+.0001f,"never beyond the last displayed place and the host");
            h.Draw(frame,now,shown);if(!h.active)break;
        }
        Check(!h.active&&h.finished==1,"an approached return ends");++paths;
    }
    const auto facing=[&](double a){auto p=place(0,0);p.rotation={0,float(std::sin(a/2)),0,float(std::cos(a/2))};return p;};
    for(const float gap:{.6f,2.f,3.9f})for(const unsigned stepUs:{8000u,16000u,33000u})for(const double begin:{0.,1.6,3.1})for(const double turn:{-6.,-3.7,3.7,6.}){
        ht::Handback h;hm::Pose shown{};hm::Time now=1000000,frame=10;h.Draw(frame,now,place(gap,0));h.pending=true;
        for(unsigned n=0;n<400;++n){
            now+=stepUs;++frame;const auto target=facing(begin+turn*(std::min)(1.,double(now-1000000)*1.e-6));const auto before=h.drawn;
            Check(h.Apply(frame,now,target,shown,true),"a turning host keeps the return");
            Check(ht::Angle(before,shown)<=(stepUs>16000?1.05:.55),"no facing flips in one frame");
            h.Draw(frame,now,shown);if(!h.active)break;
        }
        Check(!h.active&&h.finished==1,"a turning return ends");++paths;
    }
    // Out of view, poses are still selected but not displayed. Compare the first two
    // visible frames with the largest step of the same return without the gap.
    float widest{};
    for(const float gap:{.6f,1.04f,3.06f,3.6f})for(const unsigned stepUs:{8000u,16000u,33000u})for(const float run:{-6.f,0.f,6.f})
    for(unsigned from=2;from<40;++from)for(unsigned hidden=0;hidden*stepUs+stepUs<hm::FreshUs;++hidden)for(const bool selecting:{true,false}){
        if(!hidden&&!selecting)continue;
        ht::Handback h;hm::Pose shown{};hm::Time now=1000000,frame=10;h.Draw(frame,now,place(gap,0));h.pending=true;
        for(unsigned n=0;n<400;++n){
            now+=stepUs;++frame;const bool seen=n<from||n>=from+hidden;
            if(!seen&&!selecting)continue;
            if(n==1&&!h.glide)break; // the short ease has always stopped on a missed frame
            const auto before=h.drawn;const bool was=h.active;
            Check(h.Apply(frame,now,place(-run*float(now-1000000)*1.e-6f,0),shown,true),"a short time out of view keeps the return");
            if(!seen){if(was&&!h.active)break;continue;}
            if(n!=from+hidden||!hidden)widest=(std::max)(widest,ht::Distance(before,shown)/(float(stepUs)*1.e-6f));
            h.Draw(frame,now,shown);if(!h.active)break;
        }
        ++paths;
    }
    Check(widest<=15.05f,"no jump after an enemy comes back into view");
    std::printf("PASS r815 returns stay between the enemy and the host in %u approaching and turning paths\n",paths);
    std::puts("PASS r815 long returns: 63 recorded sizes, frame rates and host speeds");
}
inline void Controls(){
    Run();BlendControls();GlideControls();MeasureControls();
    std::puts("PASS r363 causal shared infected clock and bounded drawn-pose handback");
}
// One actor per reset. Media observations and draws are fed in receiver-time
// order by the archive adapter. The measured host track never enters this file.
inline void Replay(const char* source,const char* destination,bool human=false){
    std::ifstream in(source);std::ofstream out(destination);
    Check(in.good()&&out.good(),"open infected timing replay");out<<std::setprecision(10);
    hm::History history;ht::Playback playback;char op{};hm::Time previous{};
    while(in>>op){
        if(op=='R'){history.Reset();playback={};previous=0;continue;}
        hm::Time now{};in>>now;Check(now>=previous,"stream in arrival order");previous=now;
        if(op=='S'&&human){history.Reset();playback.clock={};playback.OwnerTookOver(true);continue;}
        if(op=='P'){
            hm::Source s{};s.received=now;in>>s.sequence>>s.captured>>s.age;
            for(auto& v:s.pose.position)in>>v;
            for(auto& v:s.pose.rotation)in>>v;
            if(history.Push(s))playback.clock.Packet(s);
        }else if(op=='A'){
            unsigned stamp{};in>>stamp;playback.clock.Clip(1,1,stamp);
        }else if(op=='D'){
            hm::Time frame{};unsigned ordinary{};hm::Pose drawn{};
            in>>frame>>ordinary;for(auto& v:drawn.position)in>>v;for(auto& v:drawn.rotation)in>>v;
            hm::Choice c{};
            const auto* last=history.Latest();
            if(ordinary&&(!human||!playback.protectedOwner||(last&&playback.handback.CanResume(frame,now,last->pose))))
                c=playback.Select(history,frame,now,now,human);
            else playback.OwnerTookOver(true);
            const auto actual=c.Ready()?c.pose:drawn;
            playback.handback.Draw(frame,now,actual);
            const auto& h=playback.handback;
            out<<c.Ready()<<' '<<c.capture<<' '<<playback.clock.DelayAt(now,c.capture);
            for(float v:actual.position)out<<' '<<v;
            for(float v:actual.rotation)out<<' '<<v;
            out<<' '<<h.started<<' '<<h.finished<<' '<<h.cut<<' '<<h.large<<'\n';
        }else throw std::runtime_error("unknown timing replay event");
        Check(in.good(),"complete timing event");
    }
    Check(in.eof()&&out.good(),"complete infected timing replay");
}
}
