#include "look.hpp"
#include "wave_trace.hpp"
#include <winsock2.h>
#include <windows.h>
#include "script_context.hpp"
#include <memory>
#include <type_traits>
#include "lib/method6/enemy/appearance_gate.hpp"

namespace standalone::r97_look {
namespace an=nr_appearance::native;
namespace gate=nr_appearance::gate;
namespace {
SRWLOCK admissionLock=SRWLOCK_INIT;
AppearanceScope admission;
void PublishNativeLink(){
    const auto& l=admission.Current();an::Link(l.hostBoot,l.guestBoot,l.run,l.encounter,l.active&&l.encounter,l.host);
}
an::ScriptSpawn Prepare(const Key& key,Id signedHost=0){
    an::ScriptSpawn result{};
    if(key.run!=key.admission.run||key.encounter!=key.admission.encounter||!key.generation||!key.spawner)return result;
    AcquireSRWLockExclusive(&admissionLock);
    const auto previous=admission.Current().encounter;
    const bool admitted=admission.Enter(key.admission);
    if(admitted&&previous!=admission.Current().encounter)PublishNativeLink();
    ReleaseSRWLockExclusive(&admissionLock);
    if(!admitted){if(signedHost&&!key.admission.host)++an::variants[an::Invalidated];return result;}
    const auto& a=key.admission;
    nr_appearance::Context current{a.hostBoot,a.guestBoot,a.run,a.encounter,{}};
    // The game's scene selector runs outside both locks. A worker may revoke
    // this run while it executes. Recheck the same ticket before publication.
    const bool valid=an::ready&&an::ReadScene(current.scene);
    AcquireSRWLockExclusive(&admissionLock);
    if(admission.Enter(a)){
        AcquireSRWLockExclusive(&an::mutex);
        if(valid){
            an::matches.SetContext(current,a.host);
            result.key={current,key.spawner,key.ordinal};result.generation=key.generation;
            result.epoch=an::matches.Epoch();result.host=a.host;result.valid=bool(result.key);
            if(!a.host&&signedHost)an::ReserveBody(result,signedHost,GetTickCount64());
        }else{an::matches.SetContext({},a.host);++an::noBook;if(signedHost&&!a.host)++an::variants[an::Invalidated];}
        ReleaseSRWLockExclusive(&an::mutex);
    }
    ReleaseSRWLockExclusive(&admissionLock);return result;
}
}
static_assert(sizeof(an::ScriptSpawn)<=sizeof(Spawn)&&alignof(an::ScriptSpawn)<=alignof(Spawn)&&std::is_trivially_destructible_v<an::ScriptSpawn>);
static_assert(std::is_same_v<Payload,nr_appearance::Payload>);
an::ScriptSpawn* Entry(Spawn& s){return std::launder(reinterpret_cast<an::ScriptSpawn*>(s.state.data()));}
bool Install(std::uintptr_t game){return an::Install(game);}
bool SetGate(Vm original,Waiting wait){
    if(!original||!wait)return false;
    for(const auto& pin:nr_appearance::pins::GatePins)if(!an::Pin(pin))return false;
    gate::hasTls=reinterpret_cast<gate::HasTls>(an::game+0x1235360);gate::getTls=reinterpret_cast<gate::GetTls>(an::game+0x1235bb0);
    gate::original=original;gate::waiting=wait;gate::ready=true;return true;
}
bool Dispatch(void* object,const Id* args,unsigned argc,Id* result,void* context,Id caller){
    if(argc!=5||caller!=0x14b741d)return gate::original(object,args,argc,result,context);
    std::array<Id,5> wave{};
    if(!an::Read(reinterpret_cast<std::uintptr_t>(args),wave)||wave[2]||wave[3]||wave[4]!=1)
        return gate::original(object,args,argc,result,context);
    wave_trace::Dispatch dispatch(wave[0]);
    bool yielded{},failed{};
    const bool ok=gate::Call(object,args,argc,result,context,caller,&yielded,&failed,&dispatch.attempt.row.vm);
    const auto error=GetLastError();
    wave_trace::journal.Finish(dispatch.attempt,yielded,failed,GetTickCount64());
    SetLastError(error);return ok;
}
void Link(const Admission& link){
    AcquireSRWLockExclusive(&admissionLock);
    if(admission.Publish(link))PublishNativeLink();
    ReleaseSRWLockExclusive(&admissionLock);
}
void Observe(){an::Observe();}
bool Wait(const Key& key,bool hostSpawnExpected){
    const auto s=Prepare(key);
    if(!s.valid||s.host)return false;
    AcquireSRWLockExclusive(&an::mutex);
    const bool wait=s.epoch==an::matches.Epoch()&&an::matches.WaitBeforeSpawn(s.key,GetTickCount64(),hostSpawnExpected);
    ReleaseSRWLockExclusive(&an::mutex);return wait;
}
static_assert(BirthWaitMs==nr_appearance::SpawnWaitMs && RecipeWaitMs==nr_appearance::ConfirmedSpawnWaitMs);
void EarlyConstructor(bool timedOut){++an::variants[timedOut?an::BirthTimeout:an::Early];}
void VerifyPairs(void* context,ReadPair read){an::VerifyPairs(context,read);}
void Begin(Spawn& s,const Key& key,wave_spawns::Placement* wave,Id signedHost){
    std::construct_at(reinterpret_cast<an::ScriptSpawn*>(s.state.data()),Prepare(key,signedHost))->wave=wave;
}
Id* Call(Spawn* s,Script original,Id* out,Id argc,const Id* args,void* context){
    return an::ScriptCall(original,out,argc,args,context,s?Entry(*s):nullptr);
}
bool Guarded(Spawn& s,Script original,Id* out,Id argc,const Id* args,void* context){
    __try{return Call(&s,original,out,argc,args,context)==out;}
    __except(NR_FREEZE_FILTER(166, r15_context::NativeException(GetExceptionCode()))){return false;}
}
void Commit(Spawn& s,bool recorded,Id id,bool succeeded){Entry(s)->wave=nullptr;an::Commit(*Entry(s),recorded,id,succeeded);}
bool Marker(std::span<const std::uint8_t> bytes){return nr_appearance::IsDatagram(bytes);}
bool Next(Id now,Payload& bytes){
    nr_appearance::Message message;AcquireSRWLockExclusive(&an::mutex);
    const bool ready=an::matches.Next(now,message);ReleaseSRWLockExclusive(&an::mutex);
    if(ready)bytes=nr_appearance::Encode(message);return ready;
}
void Sent(bool success){if(success)++an::sent;else ++an::sendFailed;}
bool Receive(std::span<const std::uint8_t> bytes,Id now){
    nr_appearance::Message message;
    if(!nr_appearance::Decode(bytes,message)){++an::badWire;return false;}
    AcquireSRWLockExclusive(&an::mutex);
    const auto before=an::matches.counts.duplicate;
    const bool valid=an::matches.Current()==message.key.context&&an::matches.Receive(message,now);
    if(valid)++an::received;else if(an::matches.counts.duplicate!=before)++an::duplicateWire;else ++an::stateRejected;
    ReleaseSRWLockExclusive(&an::mutex);return valid;
}
std::string Status(){return "{\"native\":"+an::Json()+",\"spawnGate\":"+gate::Json()+"}";}
}
#ifdef NR_WAVE_CONSTRUCTOR_FIXTURE
#include "../tests/infected_constructor_native.inl"
#include "../tests/wave_gate_native.inl"
namespace r40_wave_tests {
std::uintptr_t InvokeConstructor(nr_appearance::native::Spawn target,void* spawner,const void* frame){
    namespace an=nr_appearance::native;
    const auto saved=an::originalSpawn;an::originalSpawn=target;
    struct Restore {an::Spawn original;~Restore(){an::originalSpawn=original;}} restore{saved};
    return an::SpawnCall(spawner,nullptr,frame,false,0,0,0,nullptr,0x6297c9);
}
}
#endif
