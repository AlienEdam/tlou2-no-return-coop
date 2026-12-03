OPTION CASEMAP:NONE
EXTERN NrStunnedPromptDispatch:PROC
PUBLIC NrTestStunnedPrompt
PUBLIC NrTestStunnedPromptStock
PUBLIC NrTestStunnedPromptSkip
.code
; Enter the actual production adapter with the same four nonvolatile operands and stack alignment.
NrTestStunnedPrompt PROC FRAME
    push r14
    .pushreg r14
    push r15
    .pushreg r15
    push rdi
    .pushreg rdi
    push rsi
    .pushreg rsi
    sub rsp,28h
    .allocstack 28h
    .endprolog
    mov r14,rcx
    mov r15,rdx
    mov rdi,r8
    mov rsi,r9
    mov r10d,02468135h
    movd xmm0,r10d
    cmp r10d,r10d
    jmp NrStunnedPromptDispatch
NrTestStunnedPrompt ENDP
NrTestStunnedPromptStock PROC
    mov eax,1
    jmp CheckRestored
NrTestStunnedPromptStock ENDP
NrTestStunnedPromptSkip PROC
    mov eax,2
    jmp CheckRestored
NrTestStunnedPromptSkip ENDP
CheckRestored PROC
    jne badState
    cmp r10d,02468135h
    jne badState
    movd ecx,xmm0
    cmp ecx,02468135h
    je finish
badState:
    xor eax,eax
finish:
    add rsp,28h
    pop rsi
    pop rdi
    pop r15
    pop r14
    ret
CheckRestored ENDP
END
