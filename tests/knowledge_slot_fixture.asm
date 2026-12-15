; Exercise the production branch adapter with owned storage and real Win64 returns.
EXTERN NrKnowledgeSlotGate:PROC
PUBLIC NrFixtureCaller, NrFixtureStock, NrFixtureFinish
.code
NrFixtureStimulus PROC FRAME
    sub rsp,28h
    .allocstack 28h
    .endprolog
    call FixtureCreate
NrFixtureCaller LABEL BYTE
    add rsp,28h
    ret
NrFixtureStimulus ENDP

FixtureCreate PROC FRAME
    push rdi
    .pushreg rdi
    sub rsp,0a0h
    .allocstack 0a0h
    .endprolog
    lea rdi,[rcx-228h]
    mov r10d,314159h
    movq xmm4,r10
    jmp NrKnowledgeSlotGate
NrFixtureStock LABEL BYTE
    movq rax,xmm4
    cmp rax,314159h
    jne bad
    cmp r10,rax
    jne bad
    mov eax,1
    jmp finish
bad:
    mov eax,2
NrFixtureFinish LABEL BYTE
finish:
    add rsp,0a0h
    pop rdi
    ret
FixtureCreate ENDP
END
