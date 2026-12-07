OPTION CASEMAP:NONE
EXTERN NrBreakAttackSite:PROC
EXTERN NrBreakSwingSite:PROC
EXTERN NrBreakReservedSlot:PROC
PUBLIC NrTestBreakAttack
PUBLIC NrTestBreakSwing
PUBLIC NrTestBreakSlot
PUBLIC NrTestBreakResume
.code
NrTestBreakAttack PROC FRAME
    push r14
    .pushreg r14
    sub rsp,20h
    .allocstack 20h
    .endprolog
    mov r14,r8
    xor r8d,r8d
    call NrBreakAttackSite
    add rsp,20h
    pop r14
    ret
NrTestBreakAttack ENDP
NrTestBreakSwing PROC FRAME
    sub rsp,58h
    .allocstack 58h
    .endprolog
    mov [rsp+50h],r8
    xor r8d,r8d
    call NrBreakSwingSite
    add rsp,58h
    ret
NrTestBreakSwing ENDP
NrTestBreakSlot PROC FRAME
    push rbx
    .pushreg rbx
    sub rsp,20h
    .allocstack 20h
    .endprolog
    mov rbx,rdx
    mov rdx,rcx
    jmp NrBreakReservedSlot
NrTestBreakResume LABEL NEAR
    mov [r8],rdx
    add rsp,20h
    pop rbx
    ret
NrTestBreakSlot ENDP
END
