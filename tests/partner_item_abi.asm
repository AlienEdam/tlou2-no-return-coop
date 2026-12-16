; SPDX-License-Identifier: GPL-3.0-only
option casemap:none
EXTERN ItemEventEntry:PROC
PUBLIC ItemEventReturn
.code
SendItemEvent PROC FRAME
    push r12
    .pushreg r12
    push r15
    .pushreg r15
    sub rsp,28h
    .allocstack 28h
    .endprolog
    mov r15,rcx
    mov r12,rdx
    mov rcx,r9
    xor edx,edx
    call ItemEventEntry
ItemEventReturn LABEL BYTE
    add rsp,28h
    pop r15
    pop r12
    ret
SendItemEvent ENDP
END
