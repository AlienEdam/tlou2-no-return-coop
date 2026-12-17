#include "../src/prone_query.hpp"
#include <cstdio>
using namespace standalone::prone_query;
extern "C" void TestExitTail();
extern "C" void TestAdjacentTail();
struct Controller {Word* table;Word state;unsigned calls{};};
static Word Lookup(Controller* source){++source->calls;return source->state;}
int main(){
    Word table[80]{};table[0x248/8]=reinterpret_cast<Word>(&Lookup);
    Controller controller{table,0};
    NrProneContinue=reinterpret_cast<Word>(&TestExitTail);
    NrAdjacentContinue=reinterpret_cast<Word>(&TestAdjacentTail);
    const auto self=reinterpret_cast<Word>(&controller);
    const Life seat{7,93,85,17};
    Rescue(4,seat);Player(seat,3,"fall ended");
    const auto both=[&](bool exitValue,bool adjacent){
        const auto before=controller.calls;
        return NrProneExit(self)==exitValue&&NrProneAdjacent(self)==adjacent&&controller.calls==before+2;
    };
    if(!both(false,false))return 1;
    unsigned char state[]{1,0},restored[]{0,1};
    controller.state=reinterpret_cast<Word>(state);
    if(!both(true,false))return 2;
    controller.state=0;
    if(!both(false,false))return 3;
    controller.state=reinterpret_cast<Word>(restored);
    if(!both(false,true))return 4;
    const auto log=Json();
    for(const auto* text:{"initially absent","exit present","exit lost","fall ended","\"lastRescue\":4","\"generation\":17"})
        if(log.find(text)==log.npos)return 5;
    struct Pair {Controller one;unsigned char pad[512-sizeof(Controller)];Controller two;};
    Pair pair{{table,controller.state},{},{table,0}};
    const auto first=reinterpret_cast<Word>(&pair.one),second=reinterpret_cast<Word>(&pair.two);
    if((first>>5)%16!=(second>>5)%16)return 6;
    const auto prior=next;
    for(unsigned i=0;i<80;++i)if(!NrProneAdjacent(first)||NrProneExit(second))return 7;
    if(next!=prior+2||rows[prior%32].controller==rows[(prior+1)%32].controller)return 8;
    Seat({7,93,85,18});
    if(physical.press||physical.episode||NrProneExit(second))return 12;
    Player({7,93,85,18},4,"down");
    if(NrProneExit(second)||physical.press||physical.life.generation!=18)return 9;
    Rescue(6,{7,93,85,18});
    if(NrProneExit(second)||rows[(next-1)%32].press!=6)return 13;
    Player({7,93,85,18},5,"down");Player({7,93,85,18},6,"down");
    if(physical.press)return 14;
    Rescue(7,{7,93,85,18});Player({8,93,85,18},4,"down");
    if(physical.press||!NrProneAdjacent(first))return 10;
    const auto events=Json();
    if(events.find("\"ownerVerified\":false,\"nearbyPhysicalContext\":")==events.npos||
       events.find("\"scope\":8,\"physicalPlayer\":93,\"generation\":18,\"episode\":4,\"lastRescue\":0")==events.npos)return 11;
    std::puts("PASS collision-safe prone observations separate nearby context by player life and scope");
    std::puts("PASS r558 both prone gates preserve the single lookup across absent, live, expired and restored states");
}
