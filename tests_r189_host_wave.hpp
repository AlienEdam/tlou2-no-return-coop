#pragma once
namespace r189_tests {
inline void Run(){
    using namespace standalone::wave_spawns;
    Ledger ledger;
    const Scope room{57,58,1,1};
    ledger.Link(room,false);
    const LocalBody stock{6002,0x1000,0,0};
    const Birth birth{r40_wave_tests::Runner,100,6002,1,3,{5,1,2},true};
    Check(ledger.RememberEarly(room,birth.spawner,stock,12,&birth.point),"remember unresolved constructor");
    Check(ledger.Receive({room,birth,1,false,true,false,r57_binding_tests::RunnerType},20),"receive host occurrence");
    for(int frame=0;frame<3;++frame)
        Check(ledger.ReserveExact(room,birth)==stock,"same stock reservation blocks another constructor on every retry");
    std::puts("PASS r189 exact stock reservation blocks a second constructor");
}
}
