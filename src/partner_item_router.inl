// SPDX-License-Identifier: GPL-3.0-only
// Included in standalone and the offline ABI fixture.
namespace partner_item {extern "C" {AddFn OriginalInventoryAdd{};}}
extern "C" {
    void CaptureInventoryOwner(std::uintptr_t rows,native_join::native::Handle* mark){
        partner_item::Capture(rows,mark);
    }
    void RouteItemEvent(void* router,void* target,void* event,std::uintptr_t caller,std::uintptr_t frame){
        const auto error=GetLastError();
        const bool suppressed=partner_item::Suppress(event,caller,gameBase,frame);
        SetLastError(error);
        if(!suppressed)coop_revive_outcome::Deliver(router,target,event);
    }
}
