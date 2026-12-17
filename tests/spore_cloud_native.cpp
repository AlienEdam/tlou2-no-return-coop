// Standalone offline adapter fixture. Uses a fake clock, manager, resource and factory.
#include <windows.h>
#include <intrin.h>
#include <thread>
#include <iostream>
#include <sstream>
#include <vector>
#include <cassert>
#include "spore_cloud.hpp"
using Id=std::uint64_t;
namespace fixture {
inline Id tick=10000,manager=0x12000,owner{},table{};
inline bool readable=true,idle=true,capable=true,lockOnLoad=false;
}
namespace nr_enemy {
namespace pose {struct NativePose{std::array<float,4> position{0,0,0,1},rotation{0,0,0,1};};}
template<class T> bool Read(Id addr,T& v){if(!addr)return false;
    if(addr==fixture::table){std::memcpy(&v,&fixture::manager,(std::min)(sizeof(v),sizeof(Id)));return true;}
    if(addr==fixture::manager+0x180){
        if(!fixture::readable)return false;
        std::memcpy(&v,&fixture::owner,(std::min)(sizeof(v),sizeof(Id)));return true;
    }
    std::memcpy(&v,(void*)addr,sizeof(v));return true;}
}
namespace native_join {inline bool practiceProfile{};}
namespace native_join::native {
template<class T> bool Write(Id addr,T value){std::memcpy((void*)addr,&value,sizeof(value));return true;}
struct Handle{Id slot;unsigned generation,other;};
Id Player(int){return 0x12340;}
Id Resolve(Handle h){return h.generation==7?h.slot:0;}
}
namespace standalone::enemies {
namespace retail {constexpr Id cloudResource=8,cloudStartA=11,cloudStartB=12;}
inline Id GetTickCount64(){return fixture::tick;}
namespace r15_context {bool OwnsIdleFrame(){return fixture::idle;}}
std::atomic<Id> scopeVersion{1};
static bool loaded=true;
Id __fastcall Load(Id,unsigned){if(fixture::lockOnLoad)fixture::owner=7;return loaded;}
Id base{};
struct Session{nr_enemy::Link l;nr_enemy::Link Raw()=delete;} channel;
#include "spore_cloud_native.inl"
unsigned calls{},lifetime{};
void __fastcall Observe(void*,void*,const void*){}
void __fastcall Stock(const void* pose,Id type,const void* owner){
    ++calls;
    std::array<unsigned char,0x600> obj{};
    const float decay=2.5f,tail=2.f;
    std::memcpy(obj.data()+0x580,&type,8);std::memcpy(obj.data()+0x588,&decay,4);
    std::memcpy(obj.data()+0x524,&tail,4);std::memcpy(obj.data()+0x540,pose,12);
    cloud_native::Start(obj.data(),nullptr,owner);
    float a{},b{};std::memcpy(&a,obj.data()+0x588,4);std::memcpy(&b,obj.data()+0x524,4);
    lifetime=static_cast<unsigned>(std::lround((a+b)*1000.f));
}
}
#undef assert
#define assert(test) do{if(!(test)){std::cerr<<"failed "<<__LINE__<<" "<<#test<<" ";standalone::spores::journal.Json(std::cerr);return 1;}}while(false)
int main(){
    using namespace standalone;namespace cn=enemies::cloud_native;
    using fixture::tick;
    enemies::base=reinterpret_cast<Id>(&enemies::Load)-enemies::retail::cloudResource;
    fixture::table=enemies::base+0x4250bb0+0x13*8;
    auto& l=enemies::channel.l;cn::start=&enemies::Observe;cn::world=&enemies::Stock;
    l={1,2,3,4,tick,true,true,true};
    cn::Pose p{};p.position={1,2,3,1};cn::Handle owner{};
    const auto type=spores::Types[0];
    spores::authority.Set(l);
    cn::World(&p,type,&owner);
    assert(enemies::calls==1);
    std::vector<unsigned char> b;
    auto sign=[](auto){return std::array<unsigned char,32>{};};
    auto send=[&](auto v){b.assign(v.begin(),v.end());return true;};
    const auto valid=[](auto,auto){return true;};
    tick+=450;spores::channel.Send(l,tick,true,sign,send);
    assert(spores::Marker(b));
    l.host=false;spores::authority.Set(l);
    spores::Event e{};std::memcpy(&e,b.data(),sizeof(e));
    assert(e.duration==4500&&e.remaining==4050&&e.xyz[2]==3);
    auto receive=[&](){
        std::memcpy(b.data(),&e,sizeof(e));
        return spores::channel.Receive(b,l,tick,fixture::capable,valid);
    };
    auto next=[&](){++e.serial;e.room=l.encounter;return receive();};
    auto service=[&](Id ms){tick+=ms;cn::Service(l,tick);};
    Id preset=type;
    std::array<Id,6> desc{0,0xf9e2d36ef032b1f0ULL,0,0,reinterpret_cast<Id>(&p),reinterpret_cast<Id>(&preset)};
    tick+=70;assert(!l.Fresh(tick));
    for(auto known:spores::Types){
        preset=known;
        assert(!cn::Direct(desc.data()));cn::World(&p,preset,&owner);
        assert(enemies::calls==1);
    }
    desc[4]=0;assert(!cn::Direct(desc.data()));desc[4]=reinterpret_cast<Id>(&p);
    assert(receive());fixture::owner=7;service(90);assert(enemies::calls==1);
    fixture::owner=0;fixture::readable=false;service(60);assert(enemies::calls==1);
    fixture::readable=true;fixture::idle=false;service(60);assert(enemies::calls==1);
    fixture::idle=true;service(60);assert(enemies::calls==2&&enemies::lifetime==4050);
    assert(receive());service(90);assert(enemies::calls==2);
    cn::World(&p,type,&owner);assert(!cn::Direct(desc.data())&&enemies::calls==2);
    e.remaining=1;assert(next());service(5000);assert(enemies::calls==3&&enemies::lifetime==1);
    e.remaining=0;assert(!next());e.remaining=1000;assert(receive());service(90);assert(enemies::calls==3);
    e.type=spores::Types[1];assert(next());service(90);assert(enemies::calls==4&&enemies::lifetime==1000);
    std::puts("PASS r572 paired guest refuses both stock routes across stalls, preserves distinct serials and applies positive remaining time");
    l.at=tick;
    fixture::capable=false;spores::authority.Set({});
    assert(cn::Direct(desc.data()));cn::World(&p,type,&owner);
    assert(enemies::calls==5&&enemies::lifetime==4500&&!next());
    fixture::capable=true;l.connected=false;
    assert(cn::Direct(desc.data()));cn::World(&p,type,&owner);assert(enemies::calls==6);
    l.connected=true;l.enabled=false;
    assert(cn::Direct(desc.data()));cn::World(&p,type,&owner);assert(enemies::calls==7);
    l.enabled=true;spores::authority.Set(l);native_join::practiceProfile=true;
    assert(cn::Direct(desc.data()));cn::World(&p,type,&owner);assert(enemies::calls==8);
    native_join::practiceProfile=false;preset=17;
    assert(cn::Direct(desc.data()));cn::World(&p,preset,&owner);assert(enemies::calls==9);
    preset=type;desc[1]=42;assert(cn::Direct(desc.data()));
    std::puts("PASS r572 old host, disconnected, disabled, practice and unrelated stock stay unchanged");
    assert(next());fixture::owner=1;service(90);++l.encounter;fixture::owner=0;service(60);
    --l.encounter;assert(receive());service(90);assert(enemies::calls==9);
    assert(next());fixture::owner=1;service(90);fixture::owner=0;fixture::capable=false;spores::authority.Set({});service(60);
    fixture::capable=true;spores::authority.Set(l);assert(receive());service(90);assert(enemies::calls==9);
    enemies::loaded=false;assert(next());service(90);enemies::loaded=true;
    assert(receive());service(90);assert(enemies::calls==9);
    fixture::lockOnLoad=true;assert(next());service(90);fixture::lockOnLoad=false;fixture::owner=0;
    assert(receive());service(90);assert(enemies::calls==9);
    assert(next());service(90);assert(enemies::calls==10);
    std::puts("PASS r572 deferred unlocked start, changed room, lost capability, missing preset and final lock check");
    desc[1]=0xf9e2d36ef032b1f0ULL;
    cn::Handle mine{native_join::native::Player(0),7,0};
    for(auto known:spores::Types){
        preset=known;const auto before=enemies::calls;
        assert(cn::Direct(desc.data(),mine.slot)&&!cn::Direct(desc.data(),0x12348));
        cn::World(&p,known,&mine);assert(enemies::calls==before+1);
        ++spores::authority.room.stamp;
        assert(!cn::Direct(desc.data()));cn::World(&p,known,&owner);
        ++spores::authority.room.stamp;
        assert(enemies::calls==before+1);
    }
    // Start without support. A guest attack straddles a capability change.
    spores::Choose(1,2,5,false,false);l.run=5;l.encounter=1;
    const auto count=enemies::calls;
    cn::World(&p,type,&owner);fixture::capable=true;
    assert(cn::Direct(desc.data())&&enemies::calls==count+1);
    auto host=l;host.host=true;
    spores::Choose(1,2,5,true,false);
    cn::World(&p,type,&owner);b.clear();
    spores::channel.Send(host,tick,true,sign,send);assert(b.empty());
    // The next board starts with support. Lose the reply and a Hello.
    ++host.run;++l.run;host.hostBoot=l.hostBoot=3;spores::Choose(3,2,6,true,true);
    cn::World(&p,type,&owner);spores::channel.Send(host,tick,true,sign,send);
    assert(spores::Marker(b));spores::Choose(3,2,6,false,true);
    l.connected=false;spores::channel.Reset(++tick);
    cn::World(&p,type,&owner);assert(!cn::Direct(desc.data())&&enemies::calls==count+3);
    l.connected=true;assert(spores::channel.Receive(b,l,tick,spores::authority.Active(l),valid));
    service(1);assert(enemies::calls==count+4);
    assert(spores::channel.Receive(b,l,tick,true,valid));service(1);assert(enemies::calls==count+4);
    std::puts("PASS r576 both guest-owned presets, busy publication, split attack, lost reply and same-room reconnect");
    spores::journal.Json(std::cout);std::cout<<std::endl;
}
