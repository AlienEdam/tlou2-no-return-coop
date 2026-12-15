#include "knowledge_slot.hpp"

using namespace knowledge_slot_tests;

extern "C" {
unsigned NrFixtureStimulus(const Pool*);
void NrFixtureStock();
void NrFixtureFinish();
void NrFixtureCaller();
void* NrKnowledgeReservePath = reinterpret_cast<void*>(&NrFixtureStock);
void* NrKnowledgeDeclinePath = reinterpret_cast<void*>(&NrFixtureFinish);
}

namespace {
Address expectedCaller = reinterpret_cast<Address>(&NrFixtureCaller);
void Expect(Owned& data, unsigned expected) {
    const auto originalWords = data.words;
    const auto originalHeader = data.header;
    const auto originalSlots = data.slots;
    Check(NrFixtureStimulus(&data.header)==expected,"native stock/refusal continuation and registers");
    Check(originalWords==data.words && !std::memcmp(&originalHeader,&data.header,sizeof(Pool)) &&
        !std::memcmp(originalSlots.data(),data.slots.data(),sizeof(Slots)),"pool and records preserved");
}
}

extern "C" bool NrDeclineKnowledgeSlot(Address pool, Address caller) {
    return Decline(pool,caller,expectedCaller,Entity,[](Address at,auto& value){return Read(at,value);});
}

int main() {
    // Independently enumerate the first free record. Set every earlier occupied
    // record invalid to catch a gate that mistakes an active record for the candidate.
    for (unsigned capacity : {1u,2u,63u,64u,65u,127u,128u,130u}) {
        Owned data(capacity);
        for (unsigned next=0; next<capacity; ++next) {
            data.slots[next].machine=Constructed;
            Expect(data,1);
            data.slots[next].machine=0;
            Expect(data,0);
            data.SetUsed(next);
        }
        Expect(data,1);
    }
    Owned mixed(130);
    mixed.SetUsed(0); mixed.SetUsed(2); mixed.SetUsed(65);
    mixed.slots[64].machine=0;
    Expect(mixed,1);
    mixed.slots[1].machine=0;
    mixed.slots[1].table=Entity+1;
    Expect(mixed,1);
    mixed.slots[1].table=Entity;
    ++expectedCaller;
    Expect(mixed,1);
    --expectedCaller;
    Expect(mixed,0);
    mixed.header.wordCount=1;
    Expect(mixed,1);
    mixed.header.wordCount=3;
    knowledge_slot_tests::Run();
    std::puts("PASS NPC knowledge creation defers a typed slot with a missing awareness state machine");
}
