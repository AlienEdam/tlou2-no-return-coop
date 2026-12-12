OPTION CASEMAP:NONE
EXTERN NrStunnedPromptDispatch:PROC
PUBLIC NrTestStunnedPrompt
PUBLIC NrTestStunnedPromptStock
PUBLIC NrTestStunnedPromptSkip
.code
; Enter the actual production adapter with the same four nonvolatile operands and stack alignment.
NrTestStunnedPrompt PROC FRAME
    push rbp
    .pushreg rbp
    push r14
    .pushreg r14
    push r15
    .pushreg r15
    push rdi
    .pushreg rdi
    push rsi
    .pushreg rsi
    sub rsp,30h
    .allocstack 30h
    .endprolog
    mov r14,rcx
    mov r15,rdx
    mov rdi,r8
    mov rsi,r9
    mov [rsp+20h],rsi
    mov rbp,[rsp+80h]                  ; fifth argument, stock candidate output
    lea rbp,[rbp+30h]                  ; retail uses [rbp-30h] for this output
    mov eax,071524516h
    mov ecx,[rsp+88h]                  ; sixth argument, native stun or alternate fact
    mov r10d,02468135h
    movd xmm0,r10d
    pcmpeqd xmm5,xmm5
    cmp r10d,r10d
    jmp NrStunnedPromptDispatch
NrTestStunnedPrompt ENDP
NrTestStunnedPromptStock PROC
    jne badState
    cmp eax,071524516h
    jne badState
    cmp ecx,[rsp+88h]
    jne badState
    mov eax,1
    cmp rsi,[rsp+20h]
    je CheckRestored
    mov rax,06ecd5c09e080c29dh
    cmp rsi,rax
    jne badState
    mov eax,3
    jmp CheckRestored
NrTestStunnedPromptStock ENDP
NrTestStunnedPromptSkip PROC
    jne badState
    cmp eax,071524516h
    jne badState
    cmp ecx,[rsp+88h]
    jne badState
    mov eax,2
    jmp CheckRestored
NrTestStunnedPromptSkip ENDP
CheckRestored PROC
    movmskps edx,xmm5
    cmp edx,0fh
    jne badState
    cmp r10d,02468135h
    jne badState
    movd ecx,xmm0
    cmp ecx,02468135h
    je finish
badState::
    xor eax,eax
finish:
    add rsp,30h
    pop rsi
    pop rdi
    pop r15
    pop r14
    pop rbp
    ret
CheckRestored ENDP
; Enter the VM dispatch at its pinned interior-site stack alignment.
EXTERN NrRescueVmStep:PROC
NrTestParryDispatch PROC FRAME
    push rbp
    .pushreg rbp
    .endprolog
    lea rbp,[rcx+50h]
    jmp NrRescueVmStep
NrTestParryDispatch ENDP
NrTestParryResume PROC
    pop rbp
    ret
NrTestParryResume ENDP
PUBLIC NrTestFinderEarly, NrTestFinderReturn
; Enter at stock interior alignment, with controlled ZF and controller/target.
PUBLIC NrTestQueryHandle, NrTestQueryResume
NrTestQueryHandle PROC
    push rsi
    sub rsp,230h
    mov rsi,rdx
    mov [rsp+220h],r8
    mov [rsp+228h],r9d
    jmp rcx
NrTestQueryHandle ENDP
NrTestQueryResume PROC
    add rsp,230h
    pop rsi
    ret
NrTestQueryResume ENDP
NrTestFinderEarly PROC
    push rdi
    push rbx
    sub rsp,28h
    mov rdi,rdx
    mov rbx,r8
    mov rax,rcx
    mov rcx,r8
    test r9d,r9d
    jmp rax
NrTestFinderEarly ENDP
NrTestFinderReturn PROC
    setz al
    movzx eax,al
    add rsp,28h
    pop rbx
    pop rdi
    ret
NrTestFinderReturn ENDP
END
