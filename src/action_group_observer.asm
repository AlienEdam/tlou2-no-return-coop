EXTERN NrObserveGroupEnable:PROC
EXTERN NrObserveGroupDisable:PROC
EXTERN NrObserveGroupAssertion:PROC
EXTERN NrGroupReportTarget:QWORD
.code

; Both retail player call sites retain their component in RDI. Pass it as the fifth argument.
ObserveGroup MACRO name, observer
name PROC FRAME
    sub rsp,38h
    .allocstack 38h
    .endprolog
    mov [rsp+20h],rdi
    call observer
    add rsp,38h
    ret
name ENDP
ENDM
ObserveGroup NrGroupEnable, NrObserveGroupEnable
ObserveGroup NrGroupDisable, NrObserveGroupDisable

; Only the stock nonpositive branch can reach this call. Forward it with its original return PC.
NrGroupAssertion PROC FRAME
    sub rsp,48h
    .allocstack 48h
    .endprolog
    mov [rsp+20h],rcx
    mov [rsp+28h],rdx
    mov [rsp+30h],r8
    mov [rsp+38h],r9
    mov rcx,r13
    mov edx,r15d
    mov r8d,edi
    call NrObserveGroupAssertion
    mov rcx,[rsp+20h]
    mov rdx,[rsp+28h]
    mov r8,[rsp+30h]
    mov r9,[rsp+38h]
    add rsp,48h
    jmp QWORD PTR [NrGroupReportTarget]
NrGroupAssertion ENDP
END
