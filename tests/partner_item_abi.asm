; SPDX-License-Identifier: GPL-3.0-only
option casemap:none
EXTERN ItemEventEntry:PROC
EXTERN BeforeItemPublication:PROC
EXTERN AfterItemPublication:PROC
PUBLIC ItemEventReturn
.code
; Stand in only for the pinned retail addition, including its exact frame.
StockAddition PROC FRAME
    sub rsp,2a8h
    .allocstack 2a8h
    .endprolog
    mov [rsp+40h],rdx
    mov [rsp+48h],r9
    mov rax,[rsp+2d0h]
    mov [rsp+20h],rax
    mov rax,[rsp+2d8h]
    mov [rsp+28h],rax
    call BeforeItemPublication
    mov rcx,[rsp+48h]
    xor edx,edx
    mov r8,[rsp+40h]
    call ItemEventEntry
ItemEventReturn LABEL BYTE
    mov rcx,[rsp+40h]
    call AfterItemPublication
    add rsp,2a8h
    ret
StockAddition ENDP
END
