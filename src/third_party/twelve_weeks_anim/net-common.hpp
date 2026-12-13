#pragma once
namespace standalone::partner_clips { struct Search; }
// Standalone host bindings for Twelve Weeks 461f22b. The retail animation
// layouts, packet protocol and codec live in their original source files.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <intrin.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
extern uintptr_t g_base;
namespace tw_anim_host {
struct Tables { uintptr_t skel, table, fg; };
uintptr_t StreamedBody(uintptr_t actor,uintptr_t ac,uintptr_t skeleton,uint64_t clip,uint32_t source,bool& identified,bool* queued=nullptr);
bool WarmBodySeed(uintptr_t actor,uintptr_t ac,uintptr_t skeleton,uint64_t clip,uint32_t source);
uintptr_t PartnerBody(uintptr_t actor,uintptr_t ac,uintptr_t skeleton,uint64_t clip,uint32_t source,const char*& reason, standalone::partner_clips::Search& search);
Tables TablesForActor(uintptr_t actor, uintptr_t jobSkeleton = 0);
Tables ReceiveTables(uint32_t generation);
Tables ReplayTables(uintptr_t actor, uintptr_t jobSkeleton);
bool Target(float& target);
float DeltaMilliseconds();
void ClearCapture();
bool FaceClip(uintptr_t actor, uintptr_t skel, uintptr_t table, uint64_t name,
    uint32_t source, float& phase, uintptr_t& clip, bool& effectlessFaceChunk,const char*& reason);
}
