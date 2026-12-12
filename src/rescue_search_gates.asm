EXTERN NrRecordSearchExit:PROC
EXTERN NrSearchStock:QWORD
EXTERN NrRescueFrameCount:DWORD
EXTERN NrObserveRescueStep:PROC
EXTERN NrObserveEventWindow:PROC
.code
; Observe only the taken edge of the three pinned stock Find vetoes.
; These are interior sites with the enclosing Win64 frame already aligned.
RescueVeto MACRO name, index
LOCAL resume
name PROC FRAME
    lea rsp,[rsp-0d0h]
    .allocstack 0d0h
    .endprolog
IF index LT 3
    je resume
ENDIF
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
IF index LT 3
    mov ecx,index
    call NrRecordSearchExit
ELSE
    ; Synchronous dispatch already has the instruction array in RDX.
    lea rcx,[rbp-50h]
    mov r8d,[rcx]
    call NrObserveRescueStep
ENDIF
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
    push qword ptr [rsp+58h]
    popfq
resume:
    lea rsp,[rsp+0d0h]
    jmp qword ptr [NrSearchStock+8*index]
name ENDP
ENDM
RescueVeto NrPairVeto, 0
RescueVeto NrStateVetoA, 1
RescueVeto NrStateVetoB, 2
RescueVeto NrScopedRescueStep, 3
; Retail dispatch reads the PC, advances it, then compares the opcode before using flags.
; Without an active trace, inspect only the observed null-name load. RBP and RDX
; already hold the VM frame base and instruction array at the verified fetch.
NrRescueVmStep PROC
    cmp dword ptr [NrRescueFrameCount],0
    jne NrScopedRescueStep
    cmp dword ptr [rbp-50h],68
    jne stockStep
    cmp qword ptr [rbp+48h],0
    jne stockStep
    cmp dword ptr [rdx+68*8],101051h
    je NrScopedRescueStep
stockStep:
    jmp qword ptr [NrSearchStock+24]
NrRescueVmStep ENDP
; The event scan holds the tested row in RDI. The original four parameters
; are already in the correct integer and floating-point argument registers.
NrRescueEventWindow PROC FRAME
    sub rsp,38h
    .allocstack 38h
    .endprolog
    mov [rsp+20h],rdi
    call NrObserveEventWindow
    add rsp,38h
    ret
NrRescueEventWindow ENDP
END
