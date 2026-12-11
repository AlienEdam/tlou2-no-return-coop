#pragma once
#include "../src/ground_probe_origin.hpp"
#include <stdexcept>
#include <iostream>

namespace ground_probe_tests {
inline void Run(){
    namespace g=standalone::ground_probe;
    g::GuestWaveWatch watch;
    const auto early=[]{return 1u;};
    const auto second=[]{return 2u;};
    if(watch.Update(7,true,early)||watch.Update(7,true,second)!=7||
       watch.Update(7,true,early)!=7||watch.Update(8,true,early)||
       watch.Update(8,false,second)||watch.Update(0,true,second))
        throw std::runtime_error("Guest wave freeze capture scope");
    g::Journal journal;
    auto* prior=g::journal.exchange(&journal);
    const g::Point normal{1,2,3},bad{72423880.f,72682389504.f,184333664.f};
    const std::array<float,4> rotation{1,2,3,4};
    if(g::Outside(normal)||!g::Outside(bad)||!g::Outside({1.e10f,0,0}))
        throw std::runtime_error("Ground probe origin limit");
    g::Remember(42,16,normal.data(),rotation.data());
    g::Record(42,16,7,8,normal,normal,bad,.01f);
    g::Record(42,32,7,8,normal,normal,bad,.01f);
    g::Remember(42,16,bad.data(),nullptr);
    for(unsigned i=0;i<8;++i)g::Record(42,16,7,8,normal,normal,bad,.01f);
    g::journal=prior;
    if(journal.count!=10||journal.slots[7].ready!=8||journal.slots[0].row.path!=1||
       journal.slots[0].row.rotation!=g::Bits(rotation)||journal.slots[1].row.path!=0||
       journal.slots[2].row.path!=2||journal.slots[2].row.position!=g::Bits(bad))
        throw std::runtime_error("Ground probe origin join and bounded publication");
    std::cout<<"PASS r389 invalid ground probe retains same-call origin operands independently of the velocity latch\n";
}
}
