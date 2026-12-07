OPTION CASEMAP:NONE
PUBLIC NrBreakAttackSite
PUBLIC NrBreakSwingSite
PUBLIC NrBreakReservedSlot
PUBLIC NrBreakSlotResume
PUBLIC NrBreakOnSlot
PUBLIC NrBreakOnAttack
PUBLIC NrBreakOnSwing
.data
NrBreakSlotResume QWORD 0
NrBreakOnSlot QWORD 0
NrBreakOnAttack QWORD 0
NrBreakOnSwing QWORD 0
.code
; PhysicsResponseToAttack retains NdAttackInfo in R14 across the stock queue call.
NrBreakAttackSite PROC
    mov r8,r14
    jmp QWORD PTR [NrBreakOnAttack]
NrBreakAttackSite ENDP
; CharacterMeleeImpulse::PostJointUpdate saved its character at caller RSP+50h.
NrBreakSwingSite PROC
    mov r8,[rsp+58h]
    jmp QWORD PTR [NrBreakOnSwing]
NrBreakSwingSite ENDP
; After the successful CMPXCHG, RDX is the exact reserved queue slot, RBX is the
; source impulse and R8 points to the rigid handle. The stock block overwrites
; RAX, RCX and XMM0/1. RDX and R8 are still needed by its relocated instructions.
NrBreakReservedSlot PROC FRAME
    sub rsp,30h
    .allocstack 30h
    .endprolog
    mov [rsp+20h],rdx
    mov [rsp+28h],r8
    mov rcx,rdx
    mov rdx,rbx
    call QWORD PTR [NrBreakOnSlot]
    mov rdx,[rsp+20h]
    mov r8,[rsp+28h]
    add rsp,30h
    jmp QWORD PTR [NrBreakSlotResume]
NrBreakReservedSlot ENDP
END
