// The offline map harness uses this build of the same hook library to enumerate
// every registered patch span. The plugin links its ordinary library object.
#include "../src/third_party/minhook/src/hook.c"

UINT MapHookCount(void) { return g_hooks.size; }

SIZE_T MapHookSpan(UINT i, LPBYTE *begin) {
    PHOOK_ENTRY entry;
    if (i >= g_hooks.size) return 0;
    entry = &g_hooks.pItems[i];
    *begin = (LPBYTE)entry->pTarget - (entry->patchAbove ? sizeof(JMP_REL) : 0);
    return sizeof(JMP_REL) + (entry->patchAbove ? sizeof(JMP_REL_SHORT) : 0);
}

