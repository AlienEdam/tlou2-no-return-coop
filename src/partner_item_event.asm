; SPDX-License-Identifier: GPL-3.0-only
option casemap:none
EXTERN RouteItemEvent:PROC
EXTERN CaptureInventoryOwner:PROC
EXTERN OriginalInventoryAdd:QWORD
PUBLIC InventoryAddReturn
.code
; The pinned addition takes six integer/pointer arguments. Keep the
; recipient by value after the outgoing arguments, on this fiber's stack.
InventoryAddEntry PROC FRAME
    sub rsp,48h
    .allocstack 48h
    .endprolog
    mov [rsp+50h],rcx
    mov [rsp+58h],rdx
    mov [rsp+60h],r8
    mov [rsp+68h],r9
    lea rdx,[rsp+30h]
    call CaptureInventoryOwner
    mov rcx,[rsp+50h]
    mov rdx,[rsp+58h]
    mov r8,[rsp+60h]
    mov r9,[rsp+68h]
    mov rax,[rsp+70h]
    mov [rsp+20h],rax
    mov rax,[rsp+78h]
    mov [rsp+28h],rax
    call QWORD PTR [OriginalInventoryAdd]
InventoryAddReturn LABEL BYTE
    add rsp,48h
    ret
InventoryAddEntry ENDP

; At either publication the router return address is followed by the
; addition's 2a8h-byte frame. Other callers never dereference this address.
ItemEventEntry PROC FRAME
    sub rsp,28h
    .allocstack 28h
    .endprolog
    mov r9,[rsp+28h]
    lea rax,[rsp+28h+2b0h]
    mov [rsp+20h],rax
    call RouteItemEvent
    add rsp,28h
    ret
ItemEventEntry ENDP
END
