; Tests only: exercise the production entry at a real CALL, then examine the
; register, FP and return-address state seen by an independent fake stock leaf.
OPTION CASEMAP:NONE
EXTERN TwPlayerFrameDispatch:PROC
PUBLIC TwTestFrameCall
PUBLIC TwTestFrameClobber
PUBLIC TwTestFrameStock
.const
ALIGN 16
vectors DWORD 1,11h,21h,31h,2,12h,22h,32h,3,13h,23h,33h
        DWORD 4,14h,24h,34h,5,15h,25h,35h,6,16h,26h,36h
.code
TwTestFrameCall PROC FRAME
    push rbx
    .pushreg rbx
    sub rsp,20h
    .allocstack 20h
    .endprolog
    mov rbx,rcx
    lea rax,afterStock
    mov [rbx],rax
    stmxcsr [rbx+8]
    mov eax,0B10h
    mov ecx,0B11h
    mov edx,0B12h
    mov r8d,0B13h
    mov r9d,0B14h
    mov r10d,0B15h
    mov r11d,0B16h
    movaps xmm0,XMMWORD PTR [vectors]
    movaps xmm1,XMMWORD PTR [vectors+10h]
    movaps xmm2,XMMWORD PTR [vectors+20h]
    movaps xmm3,XMMWORD PTR [vectors+30h]
    movaps xmm4,XMMWORD PTR [vectors+40h]
    movaps xmm5,XMMWORD PTR [vectors+50h]
    stc
    pushfq
    pop QWORD PTR [rbx+16]
    call TwPlayerFrameDispatch
afterStock:
    mov [rbx+104],rax
    add rsp,20h
    pop rbx
    ret
TwTestFrameCall ENDP

TwTestFrameClobber PROC
    xor eax,eax
    xor ecx,ecx
    xor edx,edx
    xor r8d,r8d
    xor r9d,r9d
    xor r10d,r10d
    xor r11d,r11d
    pxor xmm0,xmm0
    pxor xmm1,xmm1
    pxor xmm2,xmm2
    pxor xmm3,xmm3
    pxor xmm4,xmm4
    pxor xmm5,xmm5
    stmxcsr [rsp+8]
    or DWORD PTR [rsp+8],21h
    ldmxcsr [rsp+8]
    clc
    ret
TwTestFrameClobber ENDP

TwTestFrameStock PROC
    mov [rbx+24],rax
    mov [rbx+32],rcx
    mov [rbx+40],rdx
    mov [rbx+48],r8
    mov [rbx+56],r9
    mov [rbx+64],r10
    mov [rbx+72],r11
    mov rax,[rsp]
    mov [rbx+80],rax
    pushfq
    pop QWORD PTR [rbx+88]
    stmxcsr [rbx+96]
    movups XMMWORD PTR [rbx+112],xmm0
    movups XMMWORD PTR [rbx+128],xmm1
    movups XMMWORD PTR [rbx+144],xmm2
    movups XMMWORD PTR [rbx+160],xmm3
    movups XMMWORD PTR [rbx+176],xmm4
    movups XMMWORD PTR [rbx+192],xmm5
    mov eax,DWORD PTR [rbx+208]
    mov DWORD PTR [rbx+212],eax
    mov eax,0FE546AC1h
    ret
TwTestFrameStock ENDP
EXTERN NR_ObserveProgramEnd:PROC
PUBLIC NR_TestCompletedPass
PUBLIC NR_TestEndReturn
NR_TestCompletedPass PROC FRAME
    push r12
    .pushreg r12
    sub rsp,20h
    .allocstack 20h
    .endprolog
    mov r12,rdx
    mov rdx,rcx
    call NR_ObserveProgramEnd
NR_TestEndReturn LABEL BYTE
    add rsp,20h
    pop r12
    ret
NR_TestCompletedPass ENDP

; Both retail backpack controller callers write DL and leave the rest of RDX live.
PUBLIC TestBackpackForcedStow
TestBackpackForcedStow PROC
    mov dl,1
    jmp r9
TestBackpackForcedStow ENDP
EXTERN NR_ObserveBlend:PROC
PUBLIC TwTestBlendEntry
PUBLIC TwTestBlendResume
; Enter the adapter at the native interpreter's mid-function stack alignment.
TwTestBlendEntry PROC FRAME
    push r12
    .pushreg r12
    push r15
    .pushreg r15
    sub rsp,28h
    .allocstack 28h
    .endprolog
    mov r12,rcx
    xor r15d,r15d
    mov eax,55h
    mov r10d,77h
    mov r11d,99h
    movaps xmm1,XMMWORD PTR [vectors]
    stc
    jmp NR_ObserveBlend
TwTestBlendEntry ENDP
TwTestBlendResume PROC
    jnc blend_bad
    cmp eax,55h
    jne blend_bad
    cmp r10d,77h
    jne blend_bad
    cmp r11d,99h
    jne blend_bad
    cmp rcx,r12
    jne blend_bad
    movd eax,xmm1
    cmp eax,1
    jne blend_bad
    mov eax,1
    jmp blend_return
blend_bad:
    xor eax,eax
blend_return:
    add rsp,28h
    pop r15
    pop r12
    ret
TwTestBlendResume ENDP

END
