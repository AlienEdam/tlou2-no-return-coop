; A private caller supplies a constructor actor and checks the actual gate's ABI.
EXTERN NrProgressResetGate:PROC
.code
NrFixtureProgressReset PROC FRAME
    push r14
    .pushreg r14
    .endprolog
    mov r14,rcx
    mov eax,56324h
    vpcmpeqd ymm1,ymm1,ymm1
    cmp eax,eax
    stc
    jmp NrProgressResetGate
NrFixtureProgressReset ENDP
NrFixtureProgressStock PROC
    jnc broken
    jnz broken
    cmp eax,56324h
    jne broken
    vptest ymm1,ymm1
    jz broken
    mov eax,1
    jmp finish
NrFixtureProgressStock ENDP
NrFixtureProgressSkip PROC
    jnc broken
    jnz broken
    cmp eax,56324h
    jne broken
    vptest ymm1,ymm1
    jnz broken
    xor eax,eax
    jmp finish
NrFixtureProgressSkip ENDP
broken:
    mov eax,-1
finish:
    vzeroupper
    pop r14
    ret
END
