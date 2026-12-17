; Match the two pinned entry frames. Stock owns everything after its single
; lookup, including disable-prone-exit and the adjacent predicate's polarity.
EXTERN NrObserveProne:PROC
EXTERN NrProneContinue:QWORD
EXTERN NrAdjacentContinue:QWORD
.code
NrProneExit PROC FRAME
    push rbx
    .pushreg rbx
    sub rsp,40h
    .allocstack 40h
    .endprolog
    mov rbx,rcx
    mov rax,[rcx]
    call qword ptr [rax+248h]
    mov rcx,rbx
    mov rdx,rax
    xor r8d,r8d
    call NrObserveProne
    test rax,rax
    jz absent
    jmp qword ptr [NrProneContinue]
absent:
    add rsp,40h
    pop rbx
    ret
NrProneExit ENDP
NrProneAdjacent PROC FRAME
    sub rsp,28h
    .allocstack 28h
    .endprolog
    mov [rsp+20h],rcx
    mov rax,[rcx]
    call qword ptr [rax+248h]
    mov rcx,[rsp+20h]
    mov rdx,rax
    mov r8d,1
    call NrObserveProne
    test rax,rax
    jz absentAdjacent
    jmp qword ptr [NrAdjacentContinue]
absentAdjacent:
    add rsp,28h
    ret
NrProneAdjacent ENDP
END
