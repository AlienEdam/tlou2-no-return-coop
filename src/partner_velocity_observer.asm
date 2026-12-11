; These three ordinary controller methods have at most three register arguments.
; Forward their integer and vector arguments and both Win64 return registers.
EXTERN NrVelocityBefore:PROC
EXTERN NrVelocityAfter:PROC
EXTERN NrVelocityRay:PROC
EXTERN NrVelocitySelected:PROC
EXTERN NrVelocityTargets:QWORD
.code
SaveArguments MACRO
    mov [rsp+20h],rcx
    mov [rsp+28h],rdx
    mov [rsp+30h],r8
    mov [rsp+38h],r9
    movaps [rsp+40h],xmm0
    movaps [rsp+50h],xmm1
    movaps [rsp+60h],xmm2
    movaps [rsp+70h],xmm3
ENDM
RestoreArguments MACRO
    mov rcx,[rsp+20h]
    mov rdx,[rsp+28h]
    mov r8,[rsp+30h]
    mov r9,[rsp+38h]
    movaps xmm0,[rsp+40h]
    movaps xmm1,[rsp+50h]
    movaps xmm2,[rsp+60h]
    movaps xmm3,[rsp+70h]
ENDM
Writer MACRO name, idx
name PROC FRAME
    sub rsp,208h
    .allocstack 208h
    .endprolog
    SaveArguments
    mov rdx,rcx
    lea rcx,[rsp+80h]
    mov r8d,idx
    mov r9,[rsp+208h]
    call NrVelocityBefore
    RestoreArguments
    call QWORD PTR [NrVelocityTargets + 8 * idx]
    mov [rsp+20h],rax
    movaps [rsp+40h],xmm0
    lea rcx,[rsp+80h]
    call NrVelocityAfter
    mov rax,[rsp+20h]
    movaps xmm0,[rsp+40h]
    add rsp,208h
    ret
name ENDP
ENDM
Writer NrVelocityReset, 0
Writer NrVelocitySet, 1
Writer NrVelocityAdjust, 2

; Normal ray submission. The stock caller retains the partner in RBX, broadcasts
; its actual frame interval into XMM8, and keeps the consumed velocity and ray
; start in its own aligned locals. Its original job and all arguments pass on.
NrVelocityProbe PROC FRAME
    sub rsp,88h
    .allocstack 88h
    .endprolog
    SaveArguments
    mov rcx,rbx
    lea rdx,[rsp+88h+8+190h]
    lea r8,[rsp+88h+8+1e0h]
    movaps xmm3,xmm9
    call NrVelocityRay
    RestoreArguments
    add rsp,88h
    jmp QWORD PTR [NrVelocityTargets+24]
NrVelocityProbe ENDP

; The original selector's scalar return chooses one of the two adjustment stores.
NrVelocitySelector PROC FRAME
    sub rsp,48h
    .allocstack 48h
    .endprolog
    call QWORD PTR [NrVelocityTargets+32]
    mov [rsp+20h],rax
    movaps [rsp+30h],xmm0
    call NrVelocitySelected
    mov rax,[rsp+20h]
    movaps xmm0,[rsp+30h]
    add rsp,48h
    ret
NrVelocitySelector ENDP
END
