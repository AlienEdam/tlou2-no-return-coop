# Third-party code

| Path | Origin | License |
|---|---|---|
| `src/third_party/twelve_weeks_anim/` | [Twelve Weeks](https://twelve-weeks.com) animation capture, encoding, replay and effects, revision `461f22bc`, adapted for this project. `LICENSE` and `net-protocol.hpp` are unchanged. | GPL-3.0 |
| `tools/tw_movement_upstream.inc` | Verbatim parts of Twelve Weeks `tools/ext/netsmooth.c`, used only by the movement test oracle | GPL-3.0 |
| Other Twelve Weeks ports in `src/` and `method6/src/` | Listed in [`notices/Twelve-Weeks-NOTICE.txt`](notices/Twelve-Weeks-NOTICE.txt) and [`method6/THIRD_PARTY_NOTICES.txt`](method6/THIRD_PARTY_NOTICES.txt) | GPL-3.0 |
| `src/third_party/minhook/` | [MinHook](https://github.com/TsudaKageyu/minhook) v1.3.4. `src/hook.c` and `include/MinHook.h` add `MH_CreateCallHook`. `fetch-minhook.ps1` downloads the unchanged files. | BSD 2-Clause |
| `src/action-follow/minhook_trampoline.c` | MinHook `trampoline.c`, changed to stop decoding once the entry jump is covered | BSD 2-Clause |

The plugin as a whole is GPL-3.0.
