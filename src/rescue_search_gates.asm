EXTERN NrRecordSearchExit:PROC
EXTERN NrSearchStock:QWORD
EXTERN NrRescueFrameCount:DWORD
EXTERN NrObserveRescueStep:PROC
EXTERN NrSpeechActive:DWORD
EXTERN NrSpeechFilter:QWORD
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
    cmp dword ptr [NrSpeechActive],0
    je checkAttack
    cmp dword ptr [rbp-4ch],12
    jne checkAttack
    ; Only event scripts with the stock post-call instructions can enter.
    cmp dword ptr [rbp-50h],23
    je checkAge
    cmp dword ptr [rbp-50h],34
    je checkFlag
    cmp dword ptr [rbp-50h],60
    je checkSet
    cmp dword ptr [rbp-50h],49
    je checkGrab
    cmp dword ptr [rbp-50h],57
    je checkBroadcast
    cmp dword ptr [rbp-50h],24
    je checkRemove
    cmp dword ptr [rbp-50h],30
    je checkRemove
    cmp dword ptr [rbp-50h],36
    jne checkAttack
checkRemove:
    cmp dword ptr [rdx+23*8],20c0c1bh
    je NrScopedRescueStep
    jmp stockStep
checkBroadcast:
    cmp dword ptr [rdx+57*8],80c15h
    je NrScopedRescueStep
    jmp stockStep
checkGrab:
    cmp dword ptr [rdx+49*8],332dh
    je NrScopedRescueStep
    jmp stockStep
checkSet:
    cmp dword ptr [rdx+60*8],3e2dh
    je NrScopedRescueStep
    jmp stockStep
checkFlag:
    cmp dword ptr [rdx+34*8],0c0c30h
    je NrScopedRescueStep
    jmp stockStep
checkAge:
    cmp dword ptr [rdx+22*8],20c0c1bh
    je NrScopedRescueStep
    jmp stockStep
checkAttack:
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
; Rescue dialogue observers. Both entry and interior sites preserve flags,
; all GPRs and every AVX lane. The stock trampoline owns the displaced code.
EXTERN NrSpeechObserve:PROC
EXTERN NrSpeechStock:QWORD
SpeechGate MACRO labelName, site, space
LOCAL bypass, observe
labelName PROC FRAME
    lea rsp,[rsp-space]
    .allocstack space
    .endprolog
    mov [rsp+20h],rax
    ; The shared fact matcher is hot. Only accept the two dialog selectors.
    ; Each resumes with a flag-writing test, except the symbol path, where
    ; the very next test also replaces flags. Restore flags on both edges.
IF site GE 16
IF site LE 19
    pushfq
    pop qword ptr [rsp+98h]
IF site EQ 16
    mov rax,[rsp+space+0f8h]
ELSE
    mov rax,[rsp+space+0a8h]
    cmp rax,[NrSpeechFilter+16]
    jne bypass
    mov rax,[rsp+space+1a8h]
ENDIF
    cmp rax,[NrSpeechFilter]
    je observe
    cmp rax,[NrSpeechFilter+8]
    je observe
bypass:
    mov rax,[rsp+20h]
    push qword ptr [rsp+98h]
    popfq
    lea rsp,[rsp+space]
    jmp qword ptr [NrSpeechStock+8*site]
observe:
    push qword ptr [rsp+98h]
    popfq
ENDIF
ENDIF
    mov [rsp+28h],rcx
    mov [rsp+30h],rdx
    mov [rsp+38h],r8
    mov [rsp+40h],r9
    mov [rsp+48h],r10
    mov [rsp+50h],r11
    mov [rsp+58h],rbx
    mov [rsp+60h],rbp
    mov [rsp+68h],rsi
    mov [rsp+70h],rdi
    mov [rsp+78h],r12
    mov [rsp+80h],r13
    mov [rsp+88h],r14
    mov [rsp+90h],r15
    pushfq
    pop qword ptr [rsp+98h]
    vmovdqu ymmword ptr [rsp+0a0h],ymm0
    vmovdqu ymmword ptr [rsp+0c0h],ymm1
    vmovdqu ymmword ptr [rsp+0e0h],ymm2
    vmovdqu ymmword ptr [rsp+0100h],ymm3
    vmovdqu ymmword ptr [rsp+0120h],ymm4
    vmovdqu ymmword ptr [rsp+0140h],ymm5
    vmovdqu ymmword ptr [rsp+0160h],ymm6
    vmovdqu ymmword ptr [rsp+0180h],ymm7
    vmovdqu ymmword ptr [rsp+01a0h],ymm8
    vmovdqu ymmword ptr [rsp+01c0h],ymm9
    vmovdqu ymmword ptr [rsp+01e0h],ymm10
    vmovdqu ymmword ptr [rsp+0200h],ymm11
    vmovdqu ymmword ptr [rsp+0220h],ymm12
    vmovdqu ymmword ptr [rsp+0240h],ymm13
    vmovdqu ymmword ptr [rsp+0260h],ymm14
    vmovdqu ymmword ptr [rsp+0280h],ymm15
    vzeroupper
    mov ecx,site
    lea rdx,[rsp+20h]
    lea r8,[rsp+space]
    call NrSpeechObserve
    vmovdqu ymm0,ymmword ptr [rsp+0a0h]
    vmovdqu ymm1,ymmword ptr [rsp+0c0h]
    vmovdqu ymm2,ymmword ptr [rsp+0e0h]
    vmovdqu ymm3,ymmword ptr [rsp+0100h]
    vmovdqu ymm4,ymmword ptr [rsp+0120h]
    vmovdqu ymm5,ymmword ptr [rsp+0140h]
    vmovdqu ymm6,ymmword ptr [rsp+0160h]
    vmovdqu ymm7,ymmword ptr [rsp+0180h]
    vmovdqu ymm8,ymmword ptr [rsp+01a0h]
    vmovdqu ymm9,ymmword ptr [rsp+01c0h]
    vmovdqu ymm10,ymmword ptr [rsp+01e0h]
    vmovdqu ymm11,ymmword ptr [rsp+0200h]
    vmovdqu ymm12,ymmword ptr [rsp+0220h]
    vmovdqu ymm13,ymmword ptr [rsp+0240h]
    vmovdqu ymm14,ymmword ptr [rsp+0260h]
    vmovdqu ymm15,ymmword ptr [rsp+0280h]
    mov rax,[rsp+20h]
    mov rcx,[rsp+28h]
    mov rdx,[rsp+30h]
    mov r8,[rsp+38h]
    mov r9,[rsp+40h]
    mov r10,[rsp+48h]
    mov r11,[rsp+50h]
    push qword ptr [rsp+98h]
    popfq
    lea rsp,[rsp+space]
    jmp qword ptr [NrSpeechStock+8*site]
labelName ENDP
ENDM
SpeechGate NrSpeechScript, 0, 2a8h
SpeechGate NrSpeechNoSpeaker, 1, 2a0h
SpeechGate NrSpeechAiApproach, 2, 2a0h
SpeechGate NrSpeechManager, 3, 2a8h
SpeechGate NrSpeechManagerReturn, 4, 2a0h
SpeechGate NrSpeechRoute, 5, 2a8h
SpeechGate NrSpeechPending, 6, 2a0h
SpeechGate NrSpeechAllocate, 7, 2a0h
SpeechGate NrSpeechEnqueue, 8, 2a0h
SpeechGate NrSpeechProcess, 9, 2a8h
SpeechGate NrSpeechRole, 10, 2a0h
SpeechGate NrSpeechSpeakerGate, 11, 2a0h
SpeechGate NrSpeechProcessExit, 12, 2a0h
SpeechGate NrSpeechSelect, 13, 2a8h
SpeechGate NrSpeechSelectorGate, 14, 2a0h
SpeechGate NrSpeechMap, 15, 2a0h
SpeechGate NrSpeechRow, 16, 2a0h
SpeechGate NrSpeechRange, 17, 2a0h
SpeechGate NrSpeechValue, 18, 2a0h
SpeechGate NrSpeechExists, 19, 2a0h
SpeechGate NrSpeechSingle, 20, 2a0h
SpeechGate NrSpeechMerged, 21, 2a0h
SpeechGate NrSpeechBest, 22, 2a0h
SpeechGate NrSpeechSelectionExit, 23, 2a0h
SpeechGate NrSpeechVox, 24, 2a8h
SpeechGate NrSpeechBank, 25, 2a0h
SpeechGate NrSpeechCharacter, 26, 2a0h
SpeechGate NrSpeechVoxReturn, 27, 2a0h
SpeechGate NrSpeechResult, 28, 2a0h
SpeechGate NrSpeechTake, 29, 2a8h
SpeechGate NrSpeechStart, 30, 2a0h
SpeechGate NrSpeechInterrupt, 31, 2a8h
SpeechGate NrSpeechStop, 32, 2a8h
SpeechGate NrSpeechEnd, 33, 2a0h
SpeechGate NrSpeechSubtitle, 34, 2a8h
SpeechGate NrSpeechExactCharacter, 35, 2a0h
SpeechGate NrSpeechExactResult, 36, 2a0h
END
