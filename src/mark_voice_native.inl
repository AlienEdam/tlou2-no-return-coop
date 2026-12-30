// Included by audio.cpp after the speaker body, pin and VOX helpers are available.
namespace mark_speaker {
using namespace retail::mark_voice;
struct Grant {
    std::atomic<Id> version{}, epoch{}, until{}, entry{}, generation{}, actorId{}, component{};
};
// Ellie's marks, their directions, then her wheel lines.
inline constexpr size_t WheelLines=[]{size_t n{};for(const auto& l:voice_lines::Lines)n+=l.character==0;return n;}();
inline std::array<std::array<Grant,2+ping_voice::Imported.size()+WheelLines>,2> grants{};
inline std::atomic<bool> armed{};
inline std::atomic<Id> epoch{1};
inline std::atomic<bool> installed{};
inline std::atomic<unsigned> overrides{},captionMatches{};
using TextLookup=const char*(__fastcall*)(Ptr,Id);
inline TextLookup stockText{};
inline bool English(unsigned channel);

inline size_t Slot(Id take){
    const auto& generic=ping_voice::Voices.front().takes;
    for(size_t i=0;i<generic.size();++i)if(generic[i]==take)return i;
    for(size_t i=0;i<ping_voice::Imported.size();++i)if(ping_voice::Imported[i].stream==take)return generic.size()+i;
    size_t at=generic.size()+ping_voice::Imported.size();
    for(const auto& line:voice_lines::Lines)if(!line.character){if(line.take==take)return at;++at;}
    return grants.front().size();
}
inline Id EllieEvent(Id take){
    if(const auto event=ping_voice::EventFor(ping_voice::Voices.front(),take))return event;
    for(const auto& line:voice_lines::Lines)if(!line.character&&line.take==take)return line.event;
    return 0;
}
bool Arm(bool remote,Id take,Body who,Ptr component,Id now){
    const size_t slot=Slot(take);
    if(slot==grants.front().size()||!who||!component)return false;
    auto& row=grants[remote?1:0][slot];
    auto prior=row.version.load();
    if((prior&1)||!row.version.compare_exchange_strong(prior,prior+1))return false;
    row.epoch=epoch.load();row.entry=who.entry;row.actorId=who.id;row.generation=who.generation;
    row.component=component;row.until=now+5000;row.version=prior+2;armed=true;
    return true;
}
bool Granted(Ptr component,Id event,Id take,Id now){
    const auto slot=Slot(take);
    if(slot==grants.front().size()||EllieEvent(take)!=event)return false;
    const auto scope=epoch.load();
    for(const auto& seat:grants){
        const auto& row=seat[slot];const auto first=row.version.load();
        if(!first||(first&1)||row.epoch!=scope||row.component!=component||now>=row.until)continue;
        const Body bound{static_cast<Ptr>(row.entry.load()),row.actorId.load(),static_cast<unsigned>(row.generation.load())};
        if(Handle(component+0x50)==bound&&bound&&row.version==first&&epoch==scope)return true;
    }
    return false;
}

extern "C" {
void NrMarkGuard(); void NrMarkTable();
void* NrMarkGuardStock{}; void* NrMarkGuardYes{};
void* NrMarkTableStock{}; void* NrMarkTableNext{};
bool NrMarkedEllieRequest(Ptr component,Ptr request){
    if(!installed.load(std::memory_order_relaxed)||!armed.load(std::memory_order_relaxed))return false;
    const auto saved=GetLastError();
    Id event{},take{};
    const bool use=Read(request+8,take)&&Slot(take)!=grants.front().size()&&Read(request,event)&&
                   Granted(component,event,take,GetTickCount64());
    if(use)overrides.fetch_add(1,std::memory_order_relaxed);
    SetLastError(saved);return use;
}
}
bool CaptionGranted(const ping_voice::ImportedLine& line){
    __try{
        const auto now=GetTickCount64();
        const auto slot=Slot(line.stream);
        for(const auto& seat:grants){
            const Ptr component=seat[slot].component.load();
            if(component&&Granted(component,line.event,line.stream,now))return English(1);
        }
    }__except(NR_FREEZE_FILTER(151, EXCEPTION_EXECUTE_HANDLER)){}
    return false;
}
const char* __fastcall Caption(Ptr database,Id key){
    if(active.load(std::memory_order_relaxed)&&(database==base+SubtitleDatabase||database==base+SystemicDatabase)){
        const auto saved=GetLastError();
        const auto text=ping_voice::MarkCaption(key,true,CaptionGranted);
        SetLastError(saved);
        if(text){captionMatches.fetch_add(1,std::memory_order_relaxed);return text;}
    }
    return stockText(database,key);
}
void Install(Ptr image){
    for(const auto& p:Pins)if(!pin_match::Matches(image,p))return;
    NrMarkGuardYes=reinterpret_cast<void*>(image+KnownCharacter);
    NrMarkTableNext=reinterpret_cast<void*>(image+AfterTableRead);
    auto* gate=reinterpret_cast<void*>(image+EmptyCharacter.rva);
    auto* table=reinterpret_cast<void*>(image+TableCharacter.rva);
    if(MH_CreateHook(gate,reinterpret_cast<void*>(&NrMarkGuard),&NrMarkGuardStock)!=MH_OK)return;
    if(MH_CreateHook(table,reinterpret_cast<void*>(&NrMarkTable),&NrMarkTableStock)!=MH_OK){
        MH_RemoveHook(gate);NrMarkGuardStock=nullptr;return;
    }
    installed.store(true,std::memory_order_release);
    Ptr fallback{};
    if(pin_match::Matches(image,TextLookupEntry)&&pin_match::Matches(image,TextLanguage)&&
       Read(image+SubtitleDatabase+0x50,fallback)&&fallback==image+SystemicDatabase)
        MH_CreateHook(reinterpret_cast<void*>(image+TextLookupEntry.rva),reinterpret_cast<void*>(&Caption),
                      reinterpret_cast<void**>(&stockText));
}
inline bool English(unsigned channel){
    const auto language=reinterpret_cast<Ptr(__fastcall*)(Ptr,unsigned)>(base+Language.rva)(base+Languages,channel);
    Ptr name{};std::array<char,8> bytes{};
    return language&&Read(language+0x30,name)&&Read(name,bytes)&&
           std::memcmp(bytes.data(),"english",8)==0;
}
bool Ready(){
    if(!installed.load(std::memory_order_acquire)||!stockText)return false;
    __try{
        // Mounted assets are stable through a room. Recheck the spoken language on each sample.
        static thread_local Id validEpoch{}, validUntil{};
        const auto scope=epoch.load(),now=GetTickCount64();
        if(!English(2)||!English(1)){validUntil=0;return false;}
        if(scope==validEpoch&&now<validUntil)return true;
        using EventLookup=Ptr(__fastcall*)(Id);
        using CharacterLookup=Ptr(__fastcall*)(Ptr,Id);
        using HasSpeech=bool(__fastcall*)(Id,Ptr);
        auto event=reinterpret_cast<EventLookup>(base+EventRecord.rva);
        auto group=reinterpret_cast<CharacterLookup>(base+CharacterTable.rva);
        auto speech=reinterpret_cast<HasSpeech>(base+SpeechFile.rva);
        for(const auto& line:ping_voice::Imported){
            auto info=event(line.event);Id type{};
            if(info<8||!Read(info-8,type)||type!=ping_voice::Sid("vox-info"))return false;
            const auto entry=group(info,ping_voice::Sid("ellie"));
            Id who{},count{},rows{};
            if(!entry||!Read(entry,who)||who!=ping_voice::Sid("ellie")||!Read(entry+24,count)||
               count>128||!Read(entry+32,rows)||!rows)return false;
            bool found=false;
            for(Id i=0;i<count;++i){Id take{};if(!Read(rows+48*i,take))return false;if(take==line.stream){found=true;break;}}
            if(!found||!speech(line.stream,info))return false;
        }
        validEpoch=scope;validUntil=now+5000;
        return true;
    }__except(NR_FREEZE_FILTER(151, EXCEPTION_EXECUTE_HANDLER)){return false;}
}
} // namespace mark_speaker
