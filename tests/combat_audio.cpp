// SPDX-License-Identifier: GPL-3.0-only
// Compile this offline translation unit instead of audio.cpp with the
// native read probe forced in. The fake actors and callbacks stay here.
#include <windows.h>
static ULONGLONG presentationNow{};
static ULONGLONG AudioTestClock(){return presentationNow?presentationNow:GetTickCount64();}
#define GetTickCount64 AudioTestClock
#include "../src/audio.cpp"
#undef GetTickCount64
#include "../src/combat_history_writer.hpp"
#include <fstream>
#include <iostream>
namespace standalone::r15_audio {
namespace test {
struct Fake {
    alignas(16) std::array<Id,1536> words{};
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
// The fake queue supports an explicit rejection, normal optional output,
// and insertion with a lost result. No stock callback implies audibility.
Fake component{6},actorTable{7},voiceTable{8};
unsigned voiceCalls{},worldCalls{};
Id expectedCue{};
int depth{};
enum class Input { Accept,Reject,Full,Gone,Duplicate,LostResult,Start,StartedFalse,RejectFirst };
Input action{};
unsigned insertions{};
bool trackPair{};
std::array<unsigned,3> requests{},plays{};
void* __fastcall GetterTest(void*){return reinterpret_cast<void*>(component.at);}
bool __fastcall VoiceTest(void* c,const void* ptr){
    const auto& r=*static_cast<const ping_voice::Request*>(ptr);
    if(Ptr(c)!=component.at||r.event!=expectedCue||r.stream||r.priority!=(optionalVoiceOutput&&replaying?0:-1)||r.mode!=2)std::abort();
    ++voiceCalls;
    if(depth>=96)std::abort();
    unsigned index{};
    if(trackPair){
        Id serial{};
        for(const auto& q:incoming)if(q.voiceTicket==submittingVoice&&q.version)serial=q.signedSerial;
        if(!submittingVoice||serial<1973||serial>1975)std::abort();
        index=unsigned(serial-1973);
        ++requests[index];
    }
    if(action==Input::Reject||(action==Input::RejectFirst&&!index))return false;
    if(trackPair)++plays[index];
    if(action==Input::StartedFalse){
        ++insertions;VoiceStarted(component.at,r.event,presentationNow);
        return false; // Already consumed before the next depth sample.
    }
    ++depth;++insertions;
    return r.priority==0&&action!=Input::LostResult;
}
unsigned __fastcall WorldTest(Id cue,void* bound,Id joint,unsigned mode,const void* point,void* owner,Id){
    const auto* frame=static_cast<const nr_enemy::pose::NativePose*>(point);
    if(bound||joint||mode||!frame||frame->position[0]!=3||frame->position[1]!=4||frame->position[2]!=5||
       Ptr(owner)!=remote.at||cue!=expectedCue||!replaying||!probe)std::abort();
    ++worldCalls;probe->Observed(process.at);return process.who.generation;
}
// Recreate stock's bound gun descriptor on a fake, selected peer weapon.
// This drives the same listener suppression and scope check as a real spawn.
Fake item{9},inventory{10},equipmentTable{11},selection{12};
void __fastcall SpawnDischarge(void* arg){
    void* result=arg;
    SetLastError(71);
    if(!PlayerSpawn(reinterpret_cast<void*>(description.at),nullptr,Ptr(arg),result)||result||GetLastError()!=71)std::abort();
}
bool Discharge(player_fire_twelve_weeks::Scope& s,Id cue){
    namespace fire=player_fire_twelve_weeks;
    const auto now=GetTickCount64();
    shot::Context ctx;ctx.link={41,94,0,0,now,true,true,true};ctx.rules=172;
    ctx.scene=native_join::Scene::Encounter;ctx.place={0x39ac2,0x125bb,12};ctx.localLook=8;ctx.remoteLook=9;
    shot::channel.SetContext(ctx,now);shot::channel.SetBodies({mine.who,remote.who},now);
    auto& g=s.holder;g.context=shot::channel.Current(now);g.pair=shot::channel.Bodies(now);
    g.actor=remote.at;g.who=remote.who;g.weapon=123;g.gun=item.at;
    s.event.origin=1;s.event.start={3,4,5};s.worldSource=cue;s.wire=true;
    unsigned bit=0;fire::mem::game=Ptr(&bit)-0x4194b68;
    remote.Put(0x2f60,selection.at);selection.Put(0x68,remote.at);
    selection.Put(0x70,item.who.entry);selection.Put(0x78,item.who.generation);
    item.Put(0x40,equipmentTable.at);equipmentTable.Put(0x28,Id(1));
    item.Put(0x4b0,inventory.at);item.Put(0x840,g.weapon);
    inventory.Put(0x10,remote.who.entry);inventory.Put(0x18,remote.who.generation);
    description.Put(0x178,cue);
    description.Put(0x2c8,item.who.entry);description.Put(0x2d0,item.who.generation);
    if(!fire::SameHolder(g)||!fire::SamePlace(g,now))return false;
    ++g.context.binding;
    fire::scopes.Within(&s,SpawnDischarge,reinterpret_cast<void*>(0x118457b));
    if(s.deferredCue)return false;
    --g.context.binding;
    fire::scopes.Within(&s,SpawnDischarge,reinterpret_cast<void*>(0x118487e));
    fire::mem::game=0;
    return s.deferredCue==cue&&!fire::scopes.Any();
}
// Every six-step word over seven inputs, including repetitions. The model
// knows only whether a packet still needs one insertion, not receiver state.
int VoiceSchedules(const Event& e,Id now){
    auto peer=session.link;peer.host=!peer.host;
    const auto payload=wire::Encode({e,peer,1973,0});
    std::array<std::uint8_t,wire::Bytes> packet{};
    std::copy(payload.begin(),payload.end(),packet.begin());
    auto deliver=[&](Id at){return Receive(packet,at,[](Span,Span){return true;});};
    for(unsigned code=0;code<117649;++code){
        ClearBodyEvents();window={};voiceCalls=insertions=0;
        if(!deliver(now)||!incoming[0].version)return 30;
        bool needs=true;
        unsigned attempts{},accepted{},word=code;
        for(unsigned step=1;step<=6;++step){
            const auto at=now+47*step;
            action=static_cast<Input>(word%7);word/=7;
            if(action==Input::Duplicate){if(!deliver(at))return 31;continue;}
            if(action==Input::Start){VoiceStarted(component.at,e.cue,at);needs=false;continue;}
            depth=action==Input::Full?96:12;
            remote.Put(0xc,std::uint8_t(action==Input::Gone));
            if(needs&&action!=Input::Full&&action!=Input::Gone){
                ++attempts;
                if(action!=Input::Reject){++accepted;needs=false;}
            }
            Present(&target,at,&EnemyTest);
            remote.Put(0xc,std::uint8_t(0));
            if(voiceCalls!=attempts||insertions!=accepted||incoming[1].version){
                std::cerr<<"voice word "<<code<<" step "<<step<<"\n";return 32;
            }
        }
        action=Input::Accept;depth=12;
        Present(&target,now+329,&EnemyTest);
        if(voiceCalls!=attempts+needs||insertions!=accepted+needs||incoming[0].version)return 33;
        if(!deliver(now+350)||incoming[0].version)return 34;
    }
    return 0;
}
#include "combat_audio_schedules.inl"
#include "voice_wheel_audio.inl"
int Presentation(){
    const auto now=GetTickCount64();
    base=0x140000000;active=true;voice=&VoiceTest;
    session.link={111,333,1,1,now,true,true,true};session.mine=mine.who;session.peer=remote.who;
    session.version=1;session.boundAt=now-10;session.bodyAt=now;
    remote.Put(0,actorTable.at);actorTable.Put(0x648,Ptr(&GetterTest));
    component.Put(0,voiceTable.at);voiceTable.Put(0xf8,base+nr_feedback::routes::VoiceSubmit.rva);
    component.Put(0x50,remote.who.entry);component.Put(0x58,remote.who.generation);
    expectedCue=nr_contact_audio::Cue("vox-eff-gen-fight-give-med");
    const Event e{Kind::Effort,2,expectedCue};
    base=Ptr(&depth)-ping_voice::MarkQueueCountRva;
    voiceTable.Put(0xf8,base+nr_feedback::routes::VoiceSubmit.rva);
    optionalVoiceOutput=true;
    for(bool host:{true,false}){
        session.link.host=host;
        if(auto error=VoiceSchedules(e,now))return error;
        if(auto error=PairSchedules(e,now))return error;
        if(auto error=VoiceCopies(e,now))return error;
        if(auto error=ReusedSlot(e,now))return error;
        for(unsigned mismatch=0;mismatch<7;++mismatch){
            ClearBodyEvents();voiceCalls=insertions=0;depth=12;
            if(mismatch==1)component.Put(0x58,remote.who.generation+1);
            if(mismatch==2)component.Put(0x50,mine.who.entry);
            SetLastError(92);
            VoiceStarted(component.at,mismatch==3?voice_rows::GiveLarge:e.cue,now+16);
            if(GetLastError()!=92)return 10;
            if(mismatch==4)ClearBodyEvents();
            if(mismatch>=5)voiceHistory.Clear();
            component.Put(0x58,remote.who.generation);component.Put(0x50,remote.who.entry);
            if(mismatch==5){
                Fake other{99};other.Put(0x50,remote.who.entry);other.Put(0x58,remote.who.generation);
                VoiceStarted(other.at,e.cue,now+16);
            }
            if(mismatch==6)VoiceStarted(component.at,e.cue,now+16);
            const auto received=mismatch==6?now+177:now;
            const auto when=received+47;
            if(!In(e,received,received,1)||!In(e,received,received,2))return 11;
            const auto old=incoming[0].token;
            Present(&target,when,&EnemyTest);
            if(voiceCalls!=(mismatch?2u:1u)||incoming[0].version||incoming[1].version)return 12;
            if(!In(e,when,when,3)||ArmVoice(0,old,remote.who,component.at,e.cue)!=VoiceResult::Waiting)return 13;
            VoiceStarted(component.at,e.cue,when+16);
            Present(&target,when+47,&EnemyTest);
            if(voiceCalls!=(mismatch?3u:2u)||incoming[0].version)return 14;
        }
        ClearBodyEvents();voiceCalls=insertions=0;depth=12;
        if(!In(e,now,now,4))return 15;
        Present(&target,now+47,&EnemyTest);
        presentationNow=now+63;
        ping_voice::Request original{expectedCue,0};original.mode=2;
        if(VoiceHook(reinterpret_cast<void*>(component.at),&original)||voiceCalls!=1)return 16;
        component.Put(0x50,mine.who.entry);
        if(VoiceHook(reinterpret_cast<void*>(component.at),&original)||voiceCalls!=2||original.priority!=-1)return 17;
        component.Put(0x50,remote.who.entry);
        presentationNow=0;optionalVoiceOutput=false;ClearBodyEvents();
        if(!In(e,now,now,5))return 18;
        Present(&target,now+47,&EnemyTest);Present(&target,now+94,&EnemyTest);
        if(voiceCalls!=3||incoming[0].version||counts.voicesHeard)return 19;
        optionalVoiceOutput=true;
    }
    std::puts("PASS r749 235298 voice schedules match the reference through acceptance, rejection, full queue, actor loss, duplicates, lost results and starts");
    std::puts("PASS r749 12 three-event schedules keep the waiting serial across slot reuse and actor loss");
    std::puts("PASS r749 393660 two-event voice schedules match independent per-serial calls and starts in both arrival orders");
    std::puts("PASS r749 one start per exact speaker, component, session and cue, distinct hits and local stock preserved");
    attached=&WorldTest;
    if(!player_fire_twelve_weeks::scopes.Prepare())return 26;
    std::puts("PASS r749 7892 voice copy schedules include loss, duplicates and stock starts on both seats");
    if(auto error=reports::Run(now))return error;
    for(const auto cue:{0x0eb01351acc125e3ULL,0x5558c6b83b1f0042ULL}){
        for(bool networkFirst:{true,false})for(int status:{-1,1,99}){
            expectedCue=cue;worldCalls=0;heardGuns={};
            player_fire_twelve_weeks::Scope s;auto& g=s.holder;
            if(!Discharge(s,cue)||worldCalls)return 27;
            const SoundToken token{process.who.entry,process.who.generation};
            process.Put(0x668,std::int64_t(status));
            const auto state=r20_melee_audio::Readiness(status,status>=0);
            s.event.objectId=101;
            if(networkFirst)NoteShot(g.context,g.who,cue,GetTickCount64(),true,token,state,cue,s.event.objectId);
            PresentFireSound(s);
            if(worldCalls!=unsigned(!networkFirst||status<0)||s.sound!=unsigned(status==99)||
               bool(s.pendingSound)!=(status==1)||replaying)return 20;
            SoundToken found{};Id used{};
            // WorldTest returned a handle even when no usable state was read.
            // Keep that uncertain submission terminal without claiming readiness.
            const auto expected=status<0?SoundState::Pending:networkFirst?SoundState::Failed:state;
            if(MatchShot(g.context,g.who,cue,GetTickCount64(),false,found,used,s.event.objectId)!=expected||
               MatchShot(g.context,g.who,cue,GetTickCount64(),false,found,used,s.event.objectId)!=SoundState::Failed)return 21;
        }
    }
    std::array<unsigned,4> order{0,1,2,3};
    do{
        player_fire_twelve_weeks::Scope a,b;
        expectedCue=0x0eb01351acc125e3ULL;worldCalls=0;heardGuns={};
        process.Put(0x668,std::int64_t(99));
        if(!Discharge(a,expectedCue)||!Discharge(b,expectedCue))return 35;
        a.event.objectId=101;b.event.objectId=102;
        bool seen[4]{};
        for(const auto i:order){
            auto& sc=i<2?a:b;
            if(i%2){
                auto sound=sc.event;sound.kind=shot::Kind::Sound;sound.cue=expectedCue;sound.nativeDischarge=true;
                shot::SoundAttempt attempt{};
                if(PresentPlayerShot(sound,remote.at,attempt)!=shot::Presentation::Played||
                   attempt.stockCredit!=seen[i-1])return 36;
            }else PresentFireSound(sc);
            seen[i]=true;
            if(worldCalls!=unsigned(seen[0]||seen[1])+unsigned(seen[2]||seen[3]))return 37;
        }
    }while(std::next_permutation(order.begin(),order.end()));
    std::puts("PASS r749 two rapid identical shots keep separate processes in all 24 Fire and Sound orders");
    player_fire_twelve_weeks::scopes.Close();
    std::puts("PASS r749 world emitter uses the signed position and one ready or pending credit in both arrival orders");
    return 0;
}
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
int main(int argc,char** argv){
    if(argc==2&&std::string_view(argv[1])=="presentation")return standalone::r15_audio::test::Presentation();
    if(argc==2&&std::string_view(argv[1])=="wheel")return standalone::r15_audio::test::WheelLines();
    return argc==3?standalone::r15_audio::test::Run(argv[1][0]=='1',argv[2]):1;}
