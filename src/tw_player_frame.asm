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
END
