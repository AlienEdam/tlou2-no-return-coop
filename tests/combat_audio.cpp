// SPDX-License-Identifier: GPL-3.0-only
// Compile this offline translation unit instead of audio.cpp with the
// native read probe forced in. The fake actors and callbacks stay here.
#include "../src/audio.cpp"
#include "../src/combat_history_writer.hpp"
#include <fstream>
#include <iostream>
namespace standalone::r15_audio {
namespace test {
struct Fake {
    alignas(16) std::array<Id,256> words{};
    std::array<Id,2> slot{};
    Ptr at=Ptr(words.data());
    Body who{};
    template<class T> void Put(unsigned offset,T value){std::memcpy(reinterpret_cast<void*>(at+offset),&value,sizeof(value));}
    Fake(Id id){
        slot[1]=at;Put(0x80,Ptr(slot.data()));Put(0x94,41u);Put(0xc0,id);who=BodyOf(at);
    }
};
Fake mine{1},remote{2},target{3},process{4},description{5};
unsigned calls{},submitted{};
bool fail{};
constexpr Id unknown=0x1234567;
constexpr Id hammer=nr_contact_audio::Cue("sfx-hit-hammer-hard");
void* __fastcall SpawnTest(void*,void*){++calls;SetLastError(92);return fail?nullptr:reinterpret_cast<void*>(process.at);}
unsigned __fastcall AttachedTest(Id cue,void*,Id,unsigned,const void*,void*,Id){
    ++submitted;
    if(cue==unknown){SpawnFromCaller(reinterpret_cast<void*>(description.at),nullptr,17);return 0;}
    if(cue!=hammer)return 0;
    SpawnFromCaller(reinterpret_cast<void*>(description.at),nullptr,11);
    return 41;
}
Ptr EnemyTest(void*,Id spawner,std::uint16_t){return spawner==222?target.at:0;}
int Run(bool on,const char* file){
    obs::enabled=on;
    std::ofstream data(file,std::ios::binary);
    const auto now=GetTickCount64();
    base=0x140000000;active=true;spawn=&SpawnTest;attached=&AttachedTest;
    session.link={111,333,1,1,now,true,true,true};session.mine=mine.who;session.peer=remote.who;
    session.version=1;session.boundAt=now-10;session.bodyAt=now;
    process.Put(0x668,Id(99));description.Put(0,base+0x2b0c8c8);description.Put(0x178,hammer);
    description.Put(0x2c8,target.who.entry);description.Put(0x2d0,target.who.generation);
    description.Put(0x2d8,mine.who.entry);description.Put(0x2e0,mine.who.generation);
    limb_read_tests::Tape tape{};limb_read_tests::current=&tape;
    auto* actual=SpawnFromCaller(reinterpret_cast<void*>(description.at),nullptr,7);
    const auto err=GetLastError();
    if(Ptr(actual)!=process.at||err!=92||heardCursor!=1)return 2;
    MeleeDebit(mine.at,target.at,222,1,40,16,false,now,554,false,0,14);
    Flush(now+79);
    if(lastSerial)return 3;
    std::vector<std::uint8_t> payload;
    Send(now+80,[](Span){return Mac{};},[&](Span bytes){payload.assign(bytes.begin(),bytes.end());return true;});
    if(lastSerial!=1||payload.size()!=wire::Bytes)return 4;
    data.write(reinterpret_cast<const char*>(payload.data()),payload.size());
    ClearBodyEvents();std::swap(session.mine,session.peer);session.link.host=false;
    for(unsigned pass=0;pass<2;++pass)if(!Receive(payload,now+81,[](Span,Span){return true;}))return 5;
    Present(reinterpret_cast<void*>(target.at),now+107,&EnemyTest);
    if(submitted!=1||calls!=2||incoming[0].version||counts.impactsHeard.load()!=1)return 6;
    SetLastError(0);AttachedHook(hammer,reinterpret_cast<void*>(mine.at),115,3,nullptr,nullptr,0);
    limb_read_tests::current=nullptr;
    if(!tape.count||tape.count>tape.events.size())return 7;
    data.write(reinterpret_cast<const char*>(tape.events.data()),tape.count*sizeof(unsigned));
    const std::array<Id,6> decisions{calls,submitted,err,counts.impactsHeard.load(),lastSerial,incoming[0].version};
    data.write(reinterpret_cast<const char*>(decisions.data()),sizeof(decisions));
    // Keep the r731 comparison file unchanged. Exercise an additional failed,
    // uncatalogued nested spawn under its own counted read tape.
    limb_read_tests::Tape extra{};limb_read_tests::current=&extra;
    description.Put(0x178,unknown);fail=true;
    const auto saved=SetContactVictim(target.at);
    const auto generation=AttachedHook(unknown,reinterpret_cast<void*>(target.at),777,3,nullptr,reinterpret_cast<void*>(mine.at),0);
    SetContactVictim(saved);limb_read_tests::current=nullptr;
    if(generation||calls!=4||!extra.count||extra.count>extra.events.size())return 8;
    std::ofstream(std::string(file)+".extra",std::ios::binary).write(reinterpret_cast<const char*>(extra.events.data()),extra.count*sizeof(unsigned));
    history_log::Flush(std::filesystem::absolute(file).parent_path(),true);
    if(history_log::errors||bool(history_log::bytes.load())!=on)return 9;
    std::cout<<"PASS r739 failed unknown attached spawn, reads "<<extra.count<<"\n";
    std::ofstream(std::string(file)+".json")<<obs::Json();
    std::cout<<"PASS audio hooks owner spawn debit flush send receive duplicate binding submit ready, reads "<<tape.count<<"\n";
    return 0;
}
}
}
int main(int argc,char** argv){return argc==3?standalone::r15_audio::test::Run(argv[1][0]=='1',argv[2]):1;}