// Preserve the joining character while selecting the host hideout (r97).
using FirstHubFn=void(__fastcall*)(void*);
std::atomic<FirstHubFn> originalFirstHub{};
using StoreHubFn=void(__fastcall*)(void*,std::uint64_t,std::uint64_t);
std::atomic<StoreHubFn> originalStoreHub{};
void __fastcall ChooseFirstHub(void* run){
    originalFirstHub.load(std::memory_order_acquire)(run);
    if(reinterpret_cast<std::uintptr_t>(run)!=gameBase+0x4162cd0)return;
    const auto hub=native_join::shared.admittedHostHub.load();
    if(hub==native_join::Hub::Unknown&&!native_join::setup::enabled)return;
    std::uint64_t node{},sub{};
    if(!Read(gameBase+0x4162d20,node)||!Read(gameBase+0x4162d28,sub))return;
    if(hub==native_join::Hub::Unknown){
        auto& join=native_join::shared;
        std::lock_guard lock(join.mutex);
        join.FirstHub(native_join::IdentifyHub(node,sub));
        return;
    }
    const auto target=native_join::HostTask(hub,node,sub);
    if(sub!=target)originalStoreHub.load(std::memory_order_acquire)(run,node,target);
}
void __fastcall StorePairedHub(void* run,std::uint64_t node,std::uint64_t sub){
    // Restrict the override to the stock rogue-store-hub wrapper, the native run singleton, and the two retail hub records.
    if(reinterpret_cast<std::uintptr_t>(_ReturnAddress())==gameBase+0x105059a&&reinterpret_cast<std::uintptr_t>(run)==gameBase+0x4162cd0)
        sub=native_join::HostTask(native_join::shared.admittedHostHub.load(),node,sub);
    originalStoreHub.load(std::memory_order_acquire)(run,node,sub);
}
