; SPDX-License-Identifier: GPL-3.0-only
; Forward the stock router arguments and the inventory operands live at
; the two pinned calls. Other callers never use the additional arguments.
option casemap:none
EXTERN RouteItemEvent:PROC
.code
ItemEventEntry PROC FRAME
    sub rsp,38h
    .allocstack 38h
    .endprolog
    mov r9,r15
    mov [rsp+20h],r12
    mov rax,[rsp+38h]
    mov [rsp+28h],rax
    call RouteItemEvent
    add rsp,38h
    ret
ItemEventEntry ENDP
END
