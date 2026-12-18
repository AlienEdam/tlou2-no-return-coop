OPTION CASEMAP:NONE
PUBLIC NrMeleeCameraC248E2
PUBLIC NrMeleeCameraCB83C0
PUBLIC NrMeleeCameraCE95B4
PUBLIC NrMeleeCameraEC8CA9
PUBLIC NrDirectMeleeCameraDispatch
PUBLIC NrMeleeSampleParticipant
PUBLIC NrMeleeSamplePresent
PUBLIC NrMeleeSampleAbsent
PUBLIC NrImpactController
PUBLIC NrImpactContinue
PUBLIC NrImpactObserver
.data
NrImpactContinue QWORD 0
NrImpactObserver QWORD 0
NrMeleeSamplePresent QWORD 0
NrMeleeSampleAbsent QWORD 0
NrDirectMeleeCameraDispatch QWORD 0
.code
; Each exact retail CALL supplies the player (or the EC8CA9 controller) in a nonvolatile register.
CameraSite MACRO entryName,sourceReg,siteIndex
entryName PROC
    mov r10,sourceReg
    mov r11d,siteIndex
    jmp ForwardMeleeCamera
entryName ENDP
ENDM
CameraSite NrMeleeCameraC248E2,rdi,0
CameraSite NrMeleeCameraCB83C0,rdi,1
CameraSite NrMeleeCameraCE95B4,rbx,2
CameraSite NrMeleeCameraEC8CA9,rbx,3

ForwardMeleeCamera PROC FRAME
    sub rsp,48h
    .allocstack 48h
    .endprolog
    mov rax,[rsp+70h]                ; preserve the three original stack arguments
    mov [rsp+20h],rax
    mov rax,[rsp+78h]
    mov [rsp+28h],rax
    mov rax,[rsp+80h]
    mov [rsp+30h],rax
    mov [rsp+38h],r10
    mov [rsp+40h],r11
    call QWORD PTR [NrDirectMeleeCameraDispatch]
    add rsp,48h
    ret
ForwardMeleeCamera ENDP

; The stock lookup has finished. RAX is the role belonging to the requested actor.
; Both continuations run in the original sampler frame with its output pointer intact.
NrMeleeSampleParticipant PROC
    test rax,rax
    jz absent
    jmp QWORD PTR [NrMeleeSamplePresent]
absent:
    jmp QWORD PTR [NrMeleeSampleAbsent]
NrMeleeSampleParticipant ENDP

; Replaces only MOV RCX,RAX and CALL R8 in the non-null branch.
; Entry is a call site (already aligned). Keep the stock shadow space
; and all original argument registers for the unmodified virtual call.
NrImpactController PROC
    push QWORD PTR [NrImpactContinue]
    jmp ImpactFrame
NrImpactController ENDP
ImpactFrame PROC FRAME
    sub rsp,88h
    .allocstack 88h
    .endprolog
    mov [rsp+20h],rax
    mov [rsp+28h],rdx
    mov [rsp+30h],r8
    mov [rsp+38h],r9
    movdqu [rsp+40h],xmm0
    movdqu [rsp+50h],xmm1
    movdqu [rsp+60h],xmm2
    movdqu [rsp+70h],xmm3
    mov rcx,rax
    xor r9d,r9d
    call QWORD PTR [NrImpactObserver]
    mov rcx,[rsp+20h]
    mov rdx,[rsp+28h]
    mov r8,[rsp+30h]
    mov r9,[rsp+38h]
    movdqu xmm0,[rsp+40h]
    movdqu xmm1,[rsp+50h]
    movdqu xmm2,[rsp+60h]
    movdqu xmm3,[rsp+70h]
    call r8
    mov [rsp+38h],rax
    movdqu [rsp+40h],xmm0
    mov rcx,[rsp+20h]
    mov rdx,[rsp+28h]
    mov r8,[rsp+30h]
    mov r9d,1
    call QWORD PTR [NrImpactObserver]
    mov rax,[rsp+38h]
    movdqu xmm0,[rsp+40h]
    add rsp,88h
    jmp ImpactResume
ImpactFrame ENDP
; Balance the synthetic stack entry without consuming a shadow-stack return.
ImpactResume PROC
    pop r11
    jmp r11
ImpactResume ENDP
END
