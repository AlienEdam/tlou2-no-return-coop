OPTION CASEMAP:NONE
PUBLIC NrTestDirectMeleeCamera
.code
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
