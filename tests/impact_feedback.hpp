#pragma once
#include "../src/impact_feedback.hpp"

namespace impact_tests {
using namespace standalone::impact;
struct Code {
    unsigned count{40};
    std::array<Op,40> code{};
    std::array<Id,4> symbols{nr_runner::Sid("is-player?"),nr_runner::Sid("start-rumble")};
    bool At(unsigned pc,Op& op)const{return pc<count&&!(op=code[pc]).upper;}
    bool Is(unsigned pc,unsigned k,unsigned d,unsigned a,unsigned b=0)const{
        Op op{};return At(pc,op)&&op.code==k&&op.dest==d&&op.arg==a&&op.b==b;
    }
    bool Symbol(unsigned pc,unsigned k,unsigned d,Id sid)const{
        Op op{};return At(pc,op)&&op.code==k&&op.dest==d&&!op.b&&op.arg<symbols.size()&&symbols[op.arg]==sid;
    }
};
inline void Run(){
    constexpr Id local=10,remote=20,enemy=30;
    for(unsigned role=1;role<=2;++role){
        Cast c{};c.action=7;c.generation=9;c.seats={100,200};c.lives={5,6};
        c.ids={enemy,enemy};c.ids[role-1]=remote;c.slots[role-1]=200;c.generations[role-1]=6;
        const auto pass=[&](Role which,Cast now,bool nested=false,bool personal=true){
            return Decide(which,c,now,local,remote,nested,personal)!=Reason::Partner;
        };
        const Role who=Role(role);
        Check(!pass(who,c)&&!pass(Role::Either,c),"partner-only personal kick and pad blocked");
        Check(pass(Role::Unknown,c)&&pass(Role(3-role),c)&&pass(who,c,true)&&pass(who,c,false,false),
            "unknown, different subject, nested physical hit and world effect forwarded");
        auto old=c;++old.lives[1];Check(pass(who,old),"stale seat forwarded");
        old=c;++old.generation;Check(pass(who,old),"new action generation forwarded");
        old=c;++old.generations[role-1];Check(pass(who,old),"replaced body forwarded");
        c.ids[2]=local;Check(pass(who,c),"local helper preserves mixed action");c.ids[2]=0;
        c.ids[2-role]=local;Check(pass(who,c)&&pass(Role::Either,c),"both players involved");
        c.ids[role-1]=local;c.ids[2-role]=enemy;Check(pass(who,c),"local attack and victim forwarded");
    }
    Check(PersonalCue(true,nr_runner::Sid("melee-standing-attack-rumble-settings"))&&
          PersonalCue(false,nr_runner::Sid("camera-shake-melee-hit-b"))&&
          !PersonalCue(false,nr_runner::Sid("world-blast"))&&!PersonalCue(true,nr_runner::Sid("soft-land-rumble-settings")),
          "independent world requests in a melee callback pass through");
    Code s{};
    for(unsigned i=0;i<6;++i)s.code[i]={67,std::uint8_t(i),std::uint8_t(49+i)};
    s.code[6]={21,6};s.code[7]={67,7,2};s.code[8]={67,49,7};s.code[9]={28,6,6,1};
    s.code[10]={47,18,6};s.code[11]={21,6,1};s.code[12]={74,7,2};s.code[13]={12,8};
    s.code[14]={67,49,7};s.code[15]={67,50,8};s.code[16]={28,6,6,2};
    const auto role=[&]{return Guard(s,6,16,s.symbols[1],2,true);};
    Check(role()==Role::Defender,"checked stock defender test");s.code[7].arg=1;
    Check(role()==Role::Attacker,"checked stock attacker test");s.code[10].dest=11;
    Check(role()==Role::Unknown,"non-guarding player test cannot own rumble");
    s.code[10].dest=18;s.code[14].arg=3;Check(role()==Role::Unknown,"changed forwarding falls through");
    std::cout<<"PASS r580 attacker, defender, either, mixed, local, nested, stale, unknown and world feedback\n";
    Ring<8> ringTest;Row r{};r.tick=498;ringTest.Put(r);r.tick=500;ringTest.Put(r);
    r.tick=1000;r.site=Site::Swing;ringTest.Put(r,true);r.tick=1100;r.site=Site::Shake;ringTest.Put(r,true,true);
    auto a=ringTest.Read();Check(a.begin==500&&a.end==2600&&a.rows.size()==3,"500 ms pre-roll and refreshed tail");
    r.tick=1200;r.site=Site::Release;ringTest.Put(r,true,false,true);
    r.site=Site::Render;for(Id t=1201;t<=2701;++t){r.tick=t;ringTest.Put(r);}
    a=ringTest.Read();Check(a.end==2700&&a.rows.size()==11&&a.rows[0].site==Site::Swing&&
        a.rows[1].site==Site::Shake&&a.rows[2].site==Site::Release&&a.rows.back().tick==2700,"protected samples under load");
    r.tick=2800;ringTest.Put(r,true);a=ringTest.Read();Check(a.rows.size()==10&&a.rows.front().tick==2693&&
        a.rows.back().tick==2800&&!a.lost&&!a.readerSkips&&a.rotations,"overlapping full banks retain pre-roll");
    for(size_t i=1;i<a.rows.size();++i)Check(a.rows[i].serial>a.rows[i-1].serial,"unique ordered rows");
    std::puts("PASS r588 second fight retains both banks without duplicate samples");
    std::cout<<"PASS r580 feedback pre-roll, 1500 ms tail, saturation, first contact release and rotation\n";
}
}
