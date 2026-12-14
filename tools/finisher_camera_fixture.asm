OPTION CASEMAP:NONE
PUBLIC NrTestDirectMeleeCamera
EXTERN NrMeleeSampleParticipant:PROC
PUBLIC NrTestSampleParticipant
PUBLIC NrTestSamplePresent
PUBLIC NrTestSampleAbsent
.code
; Place the lookup result in the same register as the stock caller.
NrTestSampleParticipant PROC
    mov rax,rcx
    jmp NrMeleeSampleParticipant
NrTestSampleParticipant ENDP
NrTestSamplePresent PROC
    mov DWORD PTR [rdx],1
    ret
NrTestSamplePresent ENDP
NrTestSampleAbsent PROC
    mov DWORD PTR [rdx],2
    ret
NrTestSampleAbsent ENDP

; Drive the real adapter with distinct RDI/RBX and the original seven camera arguments.
NrTestDirectMeleeCamera PROC FRAME
    push rdi
    .pushreg rdi
    push rbx
    .pushreg rbx
    sub rsp,38h
    .allocstack 38h
    .endprolog
    mov rdi,[rsp+88h]
    mov rbx,[rsp+90h]
    mov rax,[rsp+70h]
    mov [rsp+20h],rax
    mov rax,[rsp+78h]
    mov [rsp+28h],rax
    mov rax,[rsp+80h]
    mov [rsp+30h],rax
    call QWORD PTR [rsp+98h]
    add rsp,38h
    pop rbx
    pop rdi
    ret
NrTestDirectMeleeCamera ENDP
END
