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
    Rescue(4,93,17);Player(93,17,3,"fall ended");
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
    std::puts("PASS r558 both prone gates preserve the single lookup across absent, live, expired and restored states");
}
