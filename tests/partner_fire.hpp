#pragma once
#include "../src/partner_fire.hpp"
#include "../src/perception_native.hpp"

namespace partner_fire_tests {
inline void Run(){
    namespace f=standalone::partner_fire;
    namespace p=standalone::r17_perception;
    using C=f::Cause;
    f::Hits hits;hits.Note(7,88465,3,1000);
    Check(hits.At(7,88465,3)==1000&&!hits.At(8,88465,3)&&!hits.At(7,88465,4)&&!hits.At(0,88465,3),"a hit belongs to one life in one encounter");
    for(unsigned i=0;i<16;++i)hits.Note(7,100+i,1,1100);
    Check(!hits.At(7,88465,3)&&hits.At(7,115,1)==1100,"old hits make room");
    f::Notice n;
    Check(n.Now(1000,900,true)==C::Hit&&n.Now(1000,900,false)==C::None,"a hit counts only for a human that knows P2");
    Check(n.Now(3900,900,true)==C::Hit&&n.Now(3901,900,true)==C::None&&n.Now(800,900,true)==C::None,"a hit lasts three seconds");
    n.Heard(true,500,1000,990);
    Check(n.Now(1000,0,true)==C::None,"the first read is only a reference");
    n.Heard(true,600,1200,1190);
    Check(n.Now(1200,0,true)==C::Heard&&n.Now(4200,0,true)==C::Heard&&n.Now(4201,0,true)==C::None,"a heard shot lasts three seconds");
    f::Notice quiet;quiet.Heard(true,500,1000,0);quiet.Heard(true,500,1200,1190);
    Check(quiet.Now(1200,0,true)==C::None,"a shot this human did not hear, such as a silenced one, changes nothing");
    quiet.Heard(true,600,1400,1000);
    Check(quiet.Now(1400,0,true)==C::None,"footsteps heard without a shot change nothing");
    quiet.Heard(false,900,1600,1600);quiet.Heard(true,900,3000,2990);
    Check(quiet.Now(3000,0,true)==C::None,"an unreadable or stale record is not a new sound");
    // Play 2: a neighbour of the killed human stood at 35 m from P1 and 21 m from P2.
    const auto choose=[](bool one,bool two,float a,float b,float range){return nr_runner::ChooseOpponent(one,two,a,b,false,range);};
    Check(choose(true,false,35,21,p::SenseRange)==1&&choose(true,true,35,21,p::SenseRange)==2,"that neighbour now turns to P2");
    Check(choose(true,true,12,21,p::SenseRange)==1,"a clearly closer known P1 stays the target");
    Check(p::PartnerRange(true,false)==24.f&&p::PartnerRange(false,true)==24.f&&
          choose(true,true,50,40,p::PartnerRange(true,true))==2&&choose(true,true,50,40,p::PartnerRange(true,false))==1&&
          choose(true,true,30,40,p::PartnerRange(true,true))==1,"past 24 m a human must see P2, and P2 must still be closer");
    std::puts("PASS r818 partner gunfire notice and human sight past 24 m");
}
}
