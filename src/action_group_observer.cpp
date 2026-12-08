#include "action_group_observer.hpp"
#include "partner_navigation.hpp"
#include "retail_pins.hpp"
#include "third_party/minhook/include/MinHook.h"
#include <limits>

namespace standalone::action_group {
namespace pins = retail::stability;
namespace mem = native_join::native;
extern "C" Word NrGroupEnable(Word,unsigned,Word,Word);
extern "C" Word NrGroupDisable(Word,unsigned,Word,Word);
extern "C" void NrGroupAssertion();
extern "C" { void* NrGroupReportTarget{}; }
static Native originalEnable{}, originalDisable{};
static process_activity::Compact originalCompact{};
static void CompactProcesses(Word manager) {
    process_activity::ObserveCompaction(originalCompact,manager);
}
static Word imageBase{};
static std::atomic<bool> installed{};
static std::atomic<unsigned> active{};
static constexpr Word NoSlot = std::numeric_limits<Word>::max();

struct Reading {
    Word slot{NoSlot};
    int count{};
    Sample sample{Sample::Unreadable};
};
static Reading Observe(Word stack,unsigned group,Word selected=NoSlot) noexcept {
    int depth{};
    if (!mem::Read(stack+0x4800,depth) || depth<0 || depth>32 || (selected!=NoSlot && selected>=32)) return {};
    const unsigned begin=selected==NoSlot ? 0 : static_cast<unsigned>(selected);
    const unsigned end=selected==NoSlot ? static_cast<unsigned>(depth) : begin+1;
    for (unsigned i=begin; i<end; ++i) {
        struct Entry { unsigned group; int count; Word key; } entry{};
        if (!mem::Read(stack+0x240*i,entry)) return {};
        if (entry.group==group && !entry.key) return {i,entry.count,Sample::Present};
        if (selected!=NoSlot) return {i,entry.count,Sample::Changed};
    }
    return {NoSlot,0,Sample::Absent};
}
struct Actor { Word component{}, body{}, generation{}; Seat seat{}; };
static Actor Identify(Word component) {
    Actor actor{};
    actor.component=component;
    if (!component || !mem::Read(component+8,actor.body) || !actor.body) return actor;
    const auto self=navigation::Self(actor.body);
    if (!self.slot || !self.generation) return actor;
    actor.generation=self.generation;
    mem::Handle primary{};
    if (!mem::Read(mem::game+0x41227b0,primary)) return actor;
    primary.reserved=0;
    if (primary==self || mem::Resolve(primary)==actor.body) actor.seat=Seat::Physical;
    else if (navigation::IsPartner(actor.body)) actor.seat=Seat::Partner;
    return actor;
}
static void Record(Journal& log,Word call,Event event,Word caller,const Actor& actor,
                   Word stack,unsigned group,Reading reading,unsigned concurrent) noexcept {
    const auto* shared=freeze::shared.load(std::memory_order_acquire);
    log.rows.Put({GetTickCount64(),GetCurrentThreadId(),shared ? shared->frame.load() : 0,
        call,static_cast<Word>(event),caller,actor.body,static_cast<Word>(actor.seat),stack,group,
        reading.slot,static_cast<Word>(reading.count),static_cast<Word>(reading.sample),concurrent,
        actor.component,actor.generation});
}
Word Dispatch(bool enable,Native stock,Word expectedManager,Word manager,unsigned group,
              Word third,Word fourth,Word component) {
    if (manager!=expectedManager || group!=2) return stock(manager,group,third,fourth);
    const auto saved=GetLastError();
    const auto actor=Identify(component);
    auto* log=Current();
    const bool partner=actor.seat==Seat::Partner;
    const Word caller=enable ? pins::ActorPushReturn : pins::ActorPopReturn;
    const Word stack=manager+0x88;
    const Word call=log->calls.fetch_add(1,std::memory_order_relaxed)+1;
    const unsigned concurrent=active.fetch_add(1,std::memory_order_relaxed)+1;
    if (concurrent>1) ++log->overlapping;
    Record(*log,call,enable?Event::EnableBefore:Event::DisableBefore,caller,actor,stack,group,
           Observe(stack,group),concurrent);
    SetLastError(saved);
    __try {
        // Both retail callers ignore RAX. The replica has its own animation and no local input device.
        const Word result=partner ? 0 : stock(manager,group,third,fourth);
        const auto lastError=GetLastError();
        Event event=enable ? Event::EnableAfter : Event::DisableAfter;
        if (partner) {
            ++(enable?log->partnerEnables:log->partnerDisables);
            event=enable ? Event::PartnerEnableSkipped : Event::PartnerDisableSkipped;
        } else if (actor.seat==Seat::Physical) {
            ++(enable?log->physicalEnables:log->physicalDisables);
        }
        Record(*log,call,event,caller,actor,stack,group,Observe(stack,group),active.load());
        SetLastError(lastError);
        return result;
    } __finally { active.fetch_sub(1,std::memory_order_relaxed); }
}
extern "C" Word NrObserveGroupEnable(Word manager,unsigned group,Word third,Word fourth,Word component) {
    return Dispatch(true,originalEnable,imageBase+pins::GroupManager,manager,group,third,fourth,component);
}
extern "C" Word NrObserveGroupDisable(Word manager,unsigned group,Word third,Word fourth,Word component) {
    return Dispatch(false,originalDisable,imageBase+pins::GroupManager,manager,group,third,fourth,component);
}
extern "C" void NrObserveGroupAssertion(Word stack,unsigned group,unsigned slot) noexcept {
    const auto saved=GetLastError();
    if (auto* log=Current(); group==2 && stack==imageBase+pins::GroupManager+0x88) {
        ++log->assertions;
        Record(*log,0,Event::RetailAssertion,pins::ReportCall,{},stack,group,Observe(stack,group,slot),active.load());
    }
    SetLastError(saved);
}
bool Prepare(std::uintptr_t image) {
    for (auto pin:pins::ActionPins) if (!pin_match::Matches(image,pin)) return false;
    for (auto pin:pins::CompactionPins) if (!pin_match::Matches(image,pin)) return false;
    imageBase=image;
    originalEnable=reinterpret_cast<Native>(image+pins::Push);
    originalDisable=reinterpret_cast<Native>(image+pins::Disable);
    originalCompact=reinterpret_cast<process_activity::Compact>(image+pins::Compact);
    NrGroupReportTarget=reinterpret_cast<void*>(image+pins::ReportTarget);
    const bool ok=MH_CreateCallHook(reinterpret_cast<void*>(image+pins::ActorPushReturn-5),
                      reinterpret_cast<void*>(originalEnable),reinterpret_cast<void*>(&NrGroupEnable))==MH_OK &&
        MH_CreateCallHook(reinterpret_cast<void*>(image+pins::ActorPopReturn-5),
                      reinterpret_cast<void*>(originalDisable),reinterpret_cast<void*>(&NrGroupDisable))==MH_OK &&
        MH_CreateCallHook(reinterpret_cast<void*>(image+pins::ReportCall),NrGroupReportTarget,
                          reinterpret_cast<void*>(&NrGroupAssertion))==MH_OK &&
        MH_CreateCallHook(reinterpret_cast<void*>(image+pins::CompactCall),reinterpret_cast<void*>(originalCompact),
                          reinterpret_cast<void*>(&CompactProcesses))==MH_OK;
    installed=ok;
    return ok;
}
void Status(std::ostream& out) {
    const auto* log=Current();
    out<<"{\"hooksPrepared\":"<<(installed.load()?"true":"false")
       <<",\"journalMapped\":"<<(journal.load()?"true":"false")
       <<",\"groupTwoCalls\":"<<log->calls.load()
       <<",\"overlappingActorCalls\":"<<log->overlapping.load()
       <<",\"partnerEnableSkipped\":"<<log->partnerEnables.load()
       <<",\"partnerDisableSkipped\":"<<log->partnerDisables.load()
       <<",\"physicalEnableForwarded\":"<<log->physicalEnables.load()
       <<",\"physicalDisableForwarded\":"<<log->physicalDisables.load()
       <<",\"retailNonpositiveBranches\":"<<log->assertions.load()<<'}';
}
}
