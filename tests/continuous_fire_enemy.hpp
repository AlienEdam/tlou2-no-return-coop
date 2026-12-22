// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "../src/limb_record.hpp"
#include <stdexcept>

namespace continuous_fire_tests {
inline void Run(){
    namespace lr=standalone::limb_record;
    namespace cf=standalone::continuous_fire;
    namespace tail=lr::fire_tail;
    using Id=std::uint64_t;
    const auto check=[](bool ok,const char* reason){if(!ok)throw std::runtime_error(reason);};
    alignas(16) std::array<unsigned char,0x700> actor{};
    alignas(16) std::array<unsigned char,0x58> health{},asset{};
    std::array<Id,2> entry{};
    const auto address=[](auto& a){return reinterpret_cast<Id>(a.data());};
    const auto put=[](Id dest,auto x){std::memcpy(reinterpret_cast<void*>(dest),&x,sizeof x);};
    const Id a=address(actor),h=address(health),clip=address(asset),control=31;
    constexpr Id base=0x20000000,id=18;
    put(a+0x80,address(entry));entry[1]=a;put(a+0x94,3u);put(a+0xc0,id);
    put(a+0x610,h);put(h,base+0x2fc1050);put(h+0x40,35);put(h+0x44,.5f);put(a+0x1b8,control);
    const auto who=lr::ident::BodyOf(a);
    check(tail::Health(a,who,base)==std::bit_cast<unsigned>(35.5f),"health observation");
    put(a+0x94,4u);
    check(tail::Health(a,who,base)==std::bit_cast<unsigned>(-1.f),"recycled victim");
    put(a+0x94,3u);
    std::array<unsigned,6> words{(6u<<16)|7u,0,0,0,2,3};
    put(address(words)+8,clip);put(clip+0x18,Id{0x7711});put(clip+0x50,17u);
    std::array<Id,2> list{address(words),Id{6}<<32};
    const auto before=actor;
    cf::enabled=true;cf::Watch(1000);
    check(cf::Watching(6999)&&!cf::Watching(7000),"finite tail");
    const auto total=cf::animation.total.load();
    tail::Built(1010,2,a,control,address(list),0,true,true);
    cf::Row row{};
    check(cf::animation.total==total+1&&cf::animation.slots[(total+1)%cf::animation.slots.size()].Get(total+1,row)&&
        row.values[1]==id&&row.values[2]==3&&row.values[4]==1&&row.values[5]==1&&row.values[7]==0x7711,"peer clip evidence");
    tail::Built(1011,2,a,control,address(list),0,true,true);
    tail::Built(7000,2,a,control,address(list),0,true,true);
    cf::enabled=false;
    tail::Built(2010,2,a,control,address(list),0,true,false);
    check(cf::animation.total==total+1&&actor==before,"bounded samples and disabled observer");
    cf::enabled=true;
#ifdef NR_LIMB_READ_TEST
    const std::array<lr::ServiceBatch::Actor,1> actors{{{{900,1},a,id,200,3,true}}};
    limb_read_tests::Tape nested{},after{};
    {
        lr::ScopedCapture outer;outer.Cover();
        check(lr::Deciding(),"missing enclosing decision");
        limb_read_tests::current=&nested;
        tail::Follow(tail::Room{41,94,12,2,false},1,actors,2500);
        tail::Built(2500,2,a,control,address(list),0,true,true);
        limb_read_tests::current=nullptr;
    }
    limb_read_tests::current=&after;
    tail::Follow(tail::Room{41,94,12,2,false},1,actors,2500);
    const auto roster=after.count;
    tail::Built(2500,2,a,control,address(list),0,true,true);
    limb_read_tests::current=nullptr;
    check(!nested.count&&roster&&after.count>roster&&actor==before,"victim reads only outside decisions");
    std::printf("PASS continuous fire victim decision reads 0, later roster %u and clip %u\n",roster,after.count-roster);
#endif
    std::cout<<"PASS continuous fire victim identity, fractional health, built clip, expiry and off switch\n";
}
} // namespace continuous_fire_tests
