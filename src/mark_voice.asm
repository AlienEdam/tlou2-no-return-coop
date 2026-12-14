EXTERN NrMarkedEllieRequest:PROC
EXTERN NrMarkGuardStock:QWORD
EXTERN NrMarkGuardYes:QWORD
EXTERN NrMarkTableStock:QWORD
EXTERN NrMarkTableNext:QWORD
.const
EllieVoiceSid QWORD 0c7b0f9ad15cf8832h
.code

; Both adapters run inside the exact-stream worker with its existing aligned frame.
; Preserve the interrupted computation across the C++ predicate.
MarkSpeaker MACRO name, stock, resume, tableRead
LOCAL ordinary
name PROC
    lea rsp,[rsp-0c0h]
    mov [rsp+20h],rax
    mov [rsp+28h],rcx
    mov [rsp+30h],rdx
    mov [rsp+38h],r8
    mov [rsp+40h],r9
    mov [rsp+48h],r10
    mov [rsp+50h],r11
    pushfq
    pop qword ptr [rsp+58h]
    movdqu [rsp+60h],xmm0
    movdqu [rsp+70h],xmm1
    movdqu [rsp+80h],xmm2
    movdqu [rsp+90h],xmm3
    movdqu [rsp+0a0h],xmm4
    movdqu [rsp+0b0h],xmm5
    mov rcx,r12
    mov rdx,r15
    call NrMarkedEllieRequest
    test al,al
    movdqu xmm0,[rsp+60h]
    movdqu xmm1,[rsp+70h]
    movdqu xmm2,[rsp+80h]
    movdqu xmm3,[rsp+90h]
    movdqu xmm4,[rsp+0a0h]
    movdqu xmm5,[rsp+0b0h]
    mov rax,[rsp+20h]
    mov rcx,[rsp+28h]
    mov rdx,[rsp+30h]
    mov r8,[rsp+38h]
    mov r9,[rsp+40h]
    mov r10,[rsp+48h]
    mov r11,[rsp+50h]
    jz ordinary
    push qword ptr [rsp+58h]
    popfq
    lea rsp,[rsp+0c0h]
IF tableRead
    mov rdx,EllieVoiceSid
ELSE
    cmp EllieVoiceSid,0
ENDIF
    jmp qword ptr [resume]
ordinary:
    push qword ptr [rsp+58h]
    popfq
    lea rsp,[rsp+0c0h]
    jmp qword ptr [stock]
name ENDP
ENDM

MarkSpeaker NrMarkGuard, NrMarkGuardStock, NrMarkGuardYes, 0
MarkSpeaker NrMarkTable, NrMarkTableStock, NrMarkTableNext, 1
END
