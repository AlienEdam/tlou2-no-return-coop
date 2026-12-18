; These three ordinary controller methods have at most three register arguments.
; Forward their integer and vector arguments and both Win64 return registers.
EXTERN NrVelocityBefore:PROC
EXTERN NrVelocityGuard:PROC
EXTERN NrVelocityAfter:PROC
EXTERN NrVelocityRay:PROC
EXTERN NrProbeOriginInputs:PROC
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
    LOCAL traced,stopped
name PROC FRAME
    sub rsp,2c8h
    .allocstack 2c8h
    .endprolog
    SaveArguments
    IF idx EQ 2
        mov r8,[rsp+2c8h]
        call NrVelocityGuard
        test eax,eax
        jz traced
        cmp eax,1
        je stopped
        RestoreArguments
        add rsp,2c8h
        jmp QWORD PTR [NrVelocityTargets + 8 * idx]
stopped:
        add rsp,2c8h
        ret
traced:
        RestoreArguments
    ENDIF
    mov rdx,rcx
    lea rcx,[rsp+80h]
    mov r8d,idx
    mov r9,[rsp+2c8h]
    call NrVelocityBefore
    RestoreArguments
    call QWORD PTR [NrVelocityTargets + 8 * idx]
    mov [rsp+20h],rax
    movaps [rsp+40h],xmm0
    lea rcx,[rsp+80h]
    call NrVelocityAfter
    mov rax,[rsp+20h]
    movaps xmm0,[rsp+40h]
    add rsp,2c8h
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

; Both calls are inside the pinned playable probe-origin getter. At either call
; RBX is the actor and RDI the output. Only the component path has a rotation
; (XMM7). The fallback writes to RDI; the world reader returns its pose in RAX.
OriginInputs MACRO name, idx, component
name PROC FRAME
    sub rsp,58h
    .allocstack 58h
    .endprolog
    call QWORD PTR [NrVelocityTargets + 8 * idx]
    mov [rsp+30h],rax
    mov rcx,rbx
    mov rdx,rdi
    IF component
        mov r8,rax
        movaps [rsp+40h],xmm7
        lea r9,[rsp+40h]
    ELSE
        mov r8,rdi
        xor r9d,r9d
    ENDIF
    ; 78h getter frame, its nested return address, plus our own frame.
    mov rax,[rsp+58h+80h]
    mov [rsp+20h],rax
    call NrProbeOriginInputs
    mov rax,[rsp+30h]
    add rsp,58h
    ret
name ENDP
ENDM
OriginInputs NrProbeWorld, 5, 1
OriginInputs NrProbeFallback, 6, 0

; The original selector's scalar return chooses one of the two adjustment stores.
NrVelocitySelector PROC FRAME
    sub rsp,48h
    .allocstack 48h
    .endprolog
    call QWORD PTR [NrVelocityTargets+32]
    mov [rsp+20h],rax
    movaps [rsp+30h],xmm0
    ; The animation clock site retains its actor in RDI. Distinguish that
    ; caller from the two conversion selectors before using the actor.
    mov rdx,[rsp+48h]
    mov r8,rdi
    call NrVelocitySelected
    mov rax,[rsp+20h]
    movaps xmm0,[rsp+30h]
    add rsp,48h
    ret
NrVelocitySelector ENDP

; At the following stock call RCX is the player, RAX is the tested controller
; and XMM4 is the exact displacement just stored. RAX is zero on the skip edge.
EXTERN NrObserveDisplacement:PROC
EXTERN NrAfterDisplacement:QWORD
NrDisplacementStored PROC FRAME
    sub rsp,98h
    .allocstack 98h
    .endprolog
    SaveArguments
    mov rdx,rax
    movaps [rsp+80h],xmm4
    lea r8,[rsp+80h]
    call NrObserveDisplacement
    RestoreArguments
    add rsp,98h
    jmp QWORD PTR [NrAfterDisplacement]
NrDisplacementStored ENDP

; The pinned normalization check receives the final quaternion in RCX and
; its stock second operand in RDX. RDX is passed through unchanged in R9.
; XMM6 still holds the product, XMM4 the horizontal sum of squares,
; XMM7 the requested rotation, and RDI the current joint-context slot.
EXTERN NrCheckAnkle:PROC
NrAnkleOperands PROC FRAME
    sub rsp,58h
    .allocstack 58h
    .endprolog
    movaps [rsp+20h],xmm6
    movaps [rsp+30h],xmm4
    movaps [rsp+40h],xmm7
    mov r9,rdx
    lea rdx,[rsp+20h]
    mov r8,rdi
    call NrCheckAnkle
    add rsp,58h
    ret
NrAnkleOperands ENDP
END
