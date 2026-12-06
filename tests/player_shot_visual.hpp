#pragma once
#include "../src/player_shot_visual.hpp"
#include <stdexcept>
#include <vector>

namespace player_shot_visual_tests {
namespace v=standalone::player_shot_visual;
namespace s=standalone::player_shots;
using v::Ptr;
using v::Id;
inline void Need(bool value,const char* message){if(!value)throw std::runtime_error(message);}
template<class T> Ptr At(T& value){return reinterpret_cast<Ptr>(&value);}
template<class T> T Get(Ptr p,unsigned off){T x{};std::memcpy(&x,reinterpret_cast<void*>(p+off),sizeof(x));return x;}
template<class T> void Set(Ptr p,unsigned off,const T& x){v::Put(reinterpret_cast<void*>(p),off,x);}

struct Body {
    std::array<std::uint8_t,0x4c0> bytes{};
    std::array<Ptr,2> entry{};
    Ptr p(){return At(bytes);}
    Body(Id sid,unsigned gen){entry[1]=p();Set(p(),0x80,At(entry));Set(p(),0x94,gen);Set(p(),0xc0,sid);}
    void Bind(Ptr p,unsigned off){Set(p,off,At(entry));Set(p,off+8,Get<unsigned>(this->p(),0x94));}
};
struct Scene {
    Body local{100,7},peer{101,8},gun{102,9};
    std::array<std::uint8_t,0x28> held{};
    std::array<std::uint8_t,0x220> system{},process{};
    std::array<std::uint8_t,0x130> ammo{};
    std::array<std::uint8_t,0x30> desc{};
    std::array<std::uint8_t,0xc0> args{};
    Ptr pool{},asset{};
    std::array<Id,3> settings{};
    std::array<unsigned,3> gens{31,32,33};
    std::array<Ptr,3> entries{};
    static constexpr Ptr image=0x140000000;
    static constexpr Id material=0x2ed43226bbbb92caULL;
    unsigned submissions{},ends{},gets{},mask{5};
    std::uint8_t target{};
    bool descriptor{},retired{},stale{};
    s::Vec desiredEnd{3,0,12};
    Scene(){
        Set(At(desc),0,image+v::Descriptor);Set(At(desc),8,Id{0x5dd0047476931cf4ULL});Set(At(desc),0x28,At(args));gun.Bind(At(args),0);
        Set(gun.p(),0x4b0,At(held));local.Bind(At(held),0x10);peer.Bind(At(args),0x10);
        Set(At(args),0x30,s::Vec{20,0,0});Set(At(args),0x50,200.f);Set(At(args),0x80,s::Vec{3,0,2});
        Set(At(args),0xa1,static_cast<std::uint8_t>(0xfa));Set(At(args),0xa8,material);
        asset=At(ammo);settings[0]=0x6fc8c4b50c8dad8dULL;Set(At(ammo),0x108,At(settings[1]));
        Set(At(system),0x218,At(pool));Set(At(process),0x94,37u);Emitters();
    }
    void Emitters(){
        for(unsigned i=0;i<3;++i){
            entries[i]=At(gens[i]);const auto offset=0x1b0+16*i;
            Set(At(process),offset,mask&(1u<<i)?At(entries[i]):Ptr{});
            Set(At(process),offset+8,gens[i]+(stale?1:0));
        }
    }
};
inline Scene* scene{};
inline Ptr __fastcall Lookup(Id sid){return sid==Scene::material?At(scene->asset):0;}
inline Ptr __fastcall System(unsigned index,unsigned sub){return index==19&&!sub?At(scene->system):0;}
inline void* __fastcall Describe(void* d,Id type){scene->descriptor=type==0x5dd0047476931cf4ULL;return d;}
inline void __fastcall Flags(void*,unsigned flags){scene->descriptor&=flags==0;}
inline void* __fastcall Init(void* locator){return locator;}
inline void* __fastcall Point(void* loc,void* point){std::memcpy(loc,point,16);return loc;}
inline Ptr Address(const nr_r3_pin::Pin& p){
    if(p.rva==v::pins::ResolveSettings.rva)return At(Lookup);
    if(p.rva==v::pins::System.rva)return At(System);
    if(p.rva==v::pins::DescribeProcess.rva)return At(Describe);
    if(p.rva==v::pins::DescribeFlags.rva)return At(Flags);
    if(p.rva==v::pins::LocatorInit.rva)return At(Init);
    if(p.rva==v::pins::LocatorSet.rva)return At(Point);
    return 0;
}
inline void* __fastcall Spawn(void* d,void* error){
    const auto desc=reinterpret_cast<Ptr>(d),args=Get<Ptr>(desc,0x28);
    ++scene->submissions;
    const auto who=scene->target==1?scene->peer.p():scene->target==2?scene->local.p():0;
    scene->descriptor&=!error&&Get<Ptr>(desc,0)==Scene::image+v::Descriptor&&Get<Ptr>(desc,0x10)==At(scene->pool)&&
        v::BoundObject(args)==scene->peer.p()&&v::BoundObject(args+0x10)==who&&
        Get<std::array<float,4>>(args,0x80)==std::array<float,4>{3,0,2,1}&&
        Get<std::array<float,4>>(args,0x30)==std::array<float,4>{0,0,1,0}&&
        Get<float>(args,0x50)==10.f&&Get<std::uint8_t>(args,0xa1)==0x0a&&Get<Id>(args,0xa8)==Scene::material;
    scene->Emitters();return scene->process.data();
}
inline void __fastcall End(void* obj,void* loc,unsigned char hit){
    ++scene->ends;const auto& e=scene->desiredEnd;
    scene->retired=obj==scene->process.data()&&!hit&&Get<std::array<float,4>>(reinterpret_cast<Ptr>(loc),0)==std::array<float,4>{e[0],e[1],e[2],1};
}
inline v::Pose* __fastcall ReadPose(void* locator,v::Pose* out){++scene->gets;*out=*static_cast<v::Pose*>(locator);return out;}

inline s::Context Scope(bool host,Id now){
    s::Context c;c.link={701,702,17,21,now,true,host,true};c.rules=13;c.peerIncarnation=1;c.localLook=91;c.remoteLook=92;
    c.scene=native_join::Scene::Encounter;c.place={31,33,37};return c;
}
inline s::Context Start(Scene& f,bool host,Id now){
    s::channel.SetContext({},now);
    s::channel.SetContext(Scope(host,now),now);s::channel.SetBodies({v::id::BodyOf(f.local.p()),v::id::BodyOf(f.peer.p())},now);
    return s::channel.Current(now);
}
inline std::vector<s::Event> Sent(Id now){
    std::vector<s::Event> sent;
    s::channel.Send(now,[](s::Span){return std::array<std::uint8_t,32>{};},[&](s::Span data){
        s::Packet p;Need(s::Decode(data.first(s::Payload),p),"scoped tracer decodes");sent.push_back(p.event);return true;
    });
    return sent;
}

inline void Run(){
    for(const bool host:{true,false}){
        Scene f;scene=&f;const auto now=GetTickCount64();const auto ctx=Start(f,host,now);
        const auto capture=[&]{return v::InspectSpawn(Scene::image,At(f.desc),0x119e7cf,ctx,f.local.p(),f.peer.p());};
        Set(At(f.desc),8,Id{0xed417f0ec4a41b7eULL});
        Need(!v::IsTracer(Scene::image,At(f.desc),0xd27f70),"a Molotov using the same descriptor class cannot enter the gun tracer path");
        Set(At(f.desc),8,Id{0x5dd0047476931cf4ULL});
        auto c=capture();
        Need(c&&c.local&&c.shooter==v::id::BodyOf(f.local.p())&&c.event.target==2&&c.event.style==0x0a,
             "either owner can capture its actual held gun, direction and target");
        unsigned anchors{};
        const auto muzzle=[&](const s::Context& sample,Ptr owner,const s::Vec& point,Id at){
            ++anchors;
            Need(sample.Same(ctx)&&sample.binding==c.context.binding&&owner==f.local.p()&&point==s::Vec{3,0,2}&&at==now,
                 "sound anchor uses this shot's actual muzzle, owner, binding and clock");
        };
        const auto measured=v::measuredTrails.load(),ranged=v::rangeTrails.load();
        const auto active=v::pendingCount.load();v::SpawnedWith(c,f.process.data(),now,muzzle);
        Need(anchors==1,"one local native visual observation anchors one local sound");
        Need(v::pendingCount==active+1,"visible local tracer awaits its own endpoint");
        v::Pose end;end.position={3,0,12,1};
        v::EndWith(f.process.data(),&end,0,&ReadPose,&End);
        Need(f.gets==1&&f.ends==1&&f.retired&&v::pendingCount==active,"terminal callback forwards stock and retires the exact generation once");
        auto sent=Sent(now);
        Need(v::measuredTrails==measured+1&&v::rangeTrails==ranged,"an enqueued measured endpoint counts once");
        Need(sent.size()==1&&sent[0].kind==s::Kind::Trail&&sent[0].direction==s::Vec{0,0,1}&&
            sent[0].start==s::Vec{3,0,2}&&sent[0].distance==10&&sent[0].particles==5,
            "measured endpoint overrides a different original muzzle axis in either role");
        auto e=sent.front();const auto draw=[&]{return v::DrawWith(e,Scene::image,f.local.p(),f.peer.p(),&Spawn,&End,&Address);};
        for(const std::uint8_t target:{std::uint8_t{0},std::uint8_t{1},std::uint8_t{2}}){
            e.target=f.target=target;f.retired=false;
            Need(draw()&&f.descriptor&&f.retired,"native cosmetic descriptor preserves world ray, local shooter and target seats");
        }
        const auto partial=v::incompleteDraws.load(),missing=v::missingLayers.load();f.mask=4;
        Need(draw()&&v::incompleteDraws==partial+1&&v::missingLayers==missing+1,"a live partial draw records the missing owner particle layer");
        const auto before=f.submissions;f.mask=0;e.particles=0;
        Need(!draw()&&f.submissions==before,"no authored owner tracer creates no remote trail");
        e.particles=5;f.retired=false;
        Need(!draw()&&f.retired,"a process with no live particles ends without counting as visible");
        Need(v::incompleteDraws==partial+2&&v::missingLayers==missing+3,"only dispatched effects count lost owner layers");
        f.mask=5;f.stale=true;Need(!draw(),"recycled particle generations do not count");
        f.stale=false;e.cue=77;const auto ready=f.submissions;Need(!draw()&&f.submissions==ready,"unavailable ammo cannot invent a visual");
        e.cue=Scene::material;f.settings[0]=1;
        Need(!draw()&&f.submissions==ready,"different settings type cannot spawn a tracer");
        f.settings[0]=0x6fc8c4b50c8dad8dULL;f.peer.entry[1]=0;
        Need(!draw()&&f.submissions==ready,"retired partner generation cannot receive presentation");
        f.peer.entry[1]=f.peer.p();

        const auto fresh=Start(f,host,now);
        c.context=fresh;f.Emitters();v::SpawnedWith(c,f.process.data(),now,muzzle);
        v::Flush(now-1);Need(v::pendingCount==active+1,"a frame tick sampled before the producer cannot erase its new tracer");
        v::Flush(now+54);
        Need(Sent(now+54).empty(),"missing terminal waits for its bounded fallback");
        v::Flush(now+55);const auto fallback=Sent(now+55);
        Need(v::measuredTrails==measured+1&&v::rangeTrails==ranged+1,"only the published fallback increments its source counter");
        Need(fallback.size()==1&&fallback[0].direction==s::Vec{20,0,0}&&fallback[0].distance==200,
             "scenery shot without terminal keeps measured velocity and range once");
        v::EndWith(f.process.data(),&end,0,&ReadPose,&End);
        Need(f.gets==1&&Sent(now+56).empty(),"late end cannot publish a duplicate shot");
        f.mask=0;f.Emitters();v::SpawnedWith(c,f.process.data(),now,muzzle);
        Need(anchors==3,"the local muzzle still anchors audio when the owner effect has no tracer");
        c.local=false;c.shooter=v::id::BodyOf(f.peer.p());
        v::CreditVisible(c,true,now);
        auto other=c;other.event.direction={0,0,1};
        Need(!v::Covered(other,now)&&v::Covered(c,now)&&!v::Covered(c,now),"one native duplicate consumes one matching scoped wire draw");
        v::SpawnedWith(c,f.process.data(),now,muzzle);
        Need(anchors==3&&!v::UseCredit(c,true,now),"an invisible remote stock observation cannot anchor local audio or claim visual credit");
        s::channel.SetContext({},now);
    }
    scene=nullptr;
}
}
