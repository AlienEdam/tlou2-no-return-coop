; Twelve Weeks runs before the stock GameDebugUpdate CALL. The CALL to this
; dispatcher has the same return address as the retail instruction. Restore
; machine state and tail-enter its original callee with that return address.
OPTION CASEMAP:NONE
EXTERN TwPlayerFrameBefore:QWORD
EXTERN TwPlayerFrameStock:QWORD
PUBLIC TwPlayerFrameDispatch
.code
TwPlayerFrameDispatch PROC FRAME
    pushfq
    .allocstack 8
    sub rsp,0C0h
    .allocstack 0C0h
    .endprolog
    mov [rsp+20h],rax
    mov [rsp+28h],rcx
    mov [rsp+30h],rdx
    mov [rsp+38h],r8
    mov [rsp+40h],r9
    mov [rsp+48h],r10
    mov [rsp+50h],r11
    stmxcsr [rsp+58h]
    movaps [rsp+60h],xmm0
    movaps [rsp+70h],xmm1
    movaps [rsp+80h],xmm2
    movaps [rsp+90h],xmm3
    movaps [rsp+0A0h],xmm4
    movaps [rsp+0B0h],xmm5
    call QWORD PTR [TwPlayerFrameBefore]
    movaps xmm5,[rsp+0B0h]
    movaps xmm4,[rsp+0A0h]
    movaps xmm3,[rsp+90h]
    movaps xmm2,[rsp+80h]
    movaps xmm1,[rsp+70h]
    movaps xmm0,[rsp+60h]
    ldmxcsr [rsp+58h]
    mov r11,[rsp+50h]
    mov r10,[rsp+48h]
    mov r9,[rsp+40h]
    mov r8,[rsp+38h]
    mov rdx,[rsp+30h]
    mov rcx,[rsp+28h]
    mov rax,[rsp+20h]
    add rsp,0C0h
    popfq
    jmp QWORD PTR [TwPlayerFrameStock]
TwPlayerFrameDispatch ENDP


EXTERN NR_BlendCommand:QWORD
EXTERN NR_BlendEnd:QWORD
EXTERN NR_BlendSerial:QWORD
EXTERN NR_BlendDone:QWORD
EXTERN NR_BlendOriginal:QWORD
EXTERN NR_MeasureBlend:PROC
PUBLIC NR_ObserveBlend
; Mid-function observer at the common blend entry. RSP is already call-aligned.
NR_ObserveBlend PROC FRAME
    pushfq
    .allocstack 8
    sub rsp,0C8h
    .allocstack 0C8h
    .endprolog
    cmp r12,QWORD PTR [NR_BlendCommand]
    jne blend_forward
    mov [rsp+20h],rax
    mov [rsp+28h],rcx
    mov [rsp+30h],rdx
    mov [rsp+38h],r8
    mov [rsp+40h],r9
    mov [rsp+48h],r10
    mov [rsp+50h],r11
    stmxcsr [rsp+58h]
    movaps [rsp+60h],xmm0
    movaps [rsp+70h],xmm1
    movaps [rsp+80h],xmm2
    movaps [rsp+90h],xmm3
    movaps [rsp+0A0h],xmm4
    movaps [rsp+0B0h],xmm5
    mov rcx,r12
    mov rdx,r15
    call NR_MeasureBlend
    movaps xmm5,[rsp+0B0h]
    movaps xmm4,[rsp+0A0h]
    movaps xmm3,[rsp+90h]
    movaps xmm2,[rsp+80h]
    movaps xmm1,[rsp+70h]
    movaps xmm0,[rsp+60h]
    ldmxcsr [rsp+58h]
    mov r11,[rsp+50h]
    mov r10,[rsp+48h]
    mov r9,[rsp+40h]
    mov r8,[rsp+38h]
    mov rdx,[rsp+30h]
    mov rcx,[rsp+28h]
    mov rax,[rsp+20h]
blend_forward:
    add rsp,0C8h
    popfq
    jmp QWORD PTR [NR_BlendOriginal]
NR_ObserveBlend ENDP

EXTERN NR_ProgramEnd:QWORD
EXTERN NR_ProgramSerial:QWORD
EXTERN NR_CompletedProgram:QWORD
EXTERN NR_ProgramCaller:QWORD
EXTERN NR_DeathPrograms:DWORD
EXTERN NR_WoundPrograms:DWORD
EXTERN NR_HumanPrograms:DWORD
EXTERN NR_StockProgramEnd:QWORD
PUBLIC NR_ObserveProgramEnd
; R12 in the pinned retail interpreter points at the actual op-04. Accept only
; the base-joint block of the exact list issued for this player. Record that the
; stock finalizer returned, preserving its result and both original arguments.
NR_ObserveProgramEnd PROC FRAME
    sub rsp,48h
    .allocstack 48h
    .endprolog
    mov QWORD PTR [rsp+38h],0
    cmp r12,QWORD PTR [NR_ProgramEnd]
    je check_caller0
    cmp r12,QWORD PTR [NR_ProgramEnd+8]
    jne wound_scan
    mov r10d,8
    jmp check_caller
check_wounds:
    mov r11d,DWORD PTR [NR_DeathPrograms]
    test r11d,r11d
    jz check_finisher
    lea r9,NR_ProgramEnd
next_death:
    bsf r10d,r11d
    cmp r12,QWORD PTR [r9+r10*8+272]
    je death_found
    btr r11d,r10d
    test r11d,r11d
    jnz next_death
check_finisher:
    cmp r12,QWORD PTR [NR_ProgramEnd+528]
    jne check_humans
    mov r10d,528
    jmp check_caller
check_humans:
    mov r11d,DWORD PTR [NR_HumanPrograms]
    test r11d,r11d
    jz check_blend_only
    lea r9,NR_ProgramEnd
next_human:
    bsf r10d,r11d
    cmp r12,QWORD PTR [r9+r10*8+536]
    je human_found
    btr r11d,r10d
    test r11d,r11d
    jnz next_human
    jmp check_blend_only
check_blend_only:
    cmp r12,QWORD PTR [NR_BlendEnd]
    jne forward_only
    mov r10d,792
    jmp check_caller
human_found:
    lea r10,[r10*8+536]
    jmp check_caller
death_found:
    lea r10,[r10*8+272]
    jmp check_caller
wound_scan:
    mov r11d,DWORD PTR [NR_WoundPrograms]
    test r11d,r11d
    jz check_wounds
    lea r9,NR_ProgramEnd
next_wound:
    bsf r10d,r11d
    cmp r12,QWORD PTR [r9+r10*8+16]
    je wound_found
    btr r11d,r10d
    test r11d,r11d
    jnz next_wound
    jmp check_wounds
wound_found:
    lea r10,[r10*8+16]
    jmp check_caller
check_caller0:
    xor r10d,r10d
check_caller:
    mov r11,QWORD PTR [rsp+48h]
    cmp r11,QWORD PTR [NR_ProgramCaller]
    jne forward_only
    mov r11,QWORD PTR [rdx+20h]
    cmp WORD PTR [r11+6],0
    jne forward_only
    cmp WORD PTR [r11],2
    jb forward_only
    cmp r12,QWORD PTR [NR_BlendEnd]
    jne no_blend_receipt
    mov r11,QWORD PTR [NR_BlendSerial]
    mov QWORD PTR [rsp+38h],r11
no_blend_receipt:
    mov QWORD PTR [rsp+30h],0
    cmp r12,QWORD PTR [NR_ProgramEnd+528]
    jne save_primary
    mov r11,QWORD PTR [NR_ProgramSerial+528]
    mov QWORD PTR [rsp+30h],r11
save_primary:
    mov QWORD PTR [rsp+20h],r10
    lea r11,NR_ProgramSerial
    mov r11,QWORD PTR [r11+r10]
    mov QWORD PTR [rsp+28h],r11
    call QWORD PTR [NR_StockProgramEnd]
    mov r11,QWORD PTR [rsp+38h]
    test r11,r11
    jz no_blend_done
    mov QWORD PTR [NR_BlendDone],r11
no_blend_done:
    mov r10,QWORD PTR [rsp+20h]
    mov r11,QWORD PTR [rsp+28h]
    lea r9,NR_ProgramSerial
    cmp r11,QWORD PTR [r9+r10]
    jne finished
    lea r9,NR_ProgramEnd
    cmp r12,QWORD PTR [r9+r10]
    jne finished
    lea r9,NR_CompletedProgram
    mov QWORD PTR [r9+r10],r11
    ; A wound or dying actor can share this completed program with a signed
    ; finisher. Certify each original serial only while its terminator survives.
    mov r11,QWORD PTR [rsp+30h]
    test r11,r11
    jz finished
    cmp r12,QWORD PTR [NR_ProgramEnd+528]
    jne finished
    cmp r11,QWORD PTR [NR_ProgramSerial+528]
    jne finished
    mov QWORD PTR [NR_CompletedProgram+528],r11
finished:
    add rsp,48h
    ret
forward_only:
    add rsp,48h
    jmp QWORD PTR [NR_StockProgramEnd]
NR_ObserveProgramEnd ENDP
END
