OPTION CASEMAP:NONE
PUBLIC NrMeleeCameraC248E2
PUBLIC NrMeleeCameraCB83C0
PUBLIC NrMeleeCameraCE95B4
PUBLIC NrMeleeCameraEC8CA9
PUBLIC NrDirectMeleeCameraDispatch
PUBLIC NrMeleeSampleParticipant
PUBLIC NrMeleeSamplePresent
PUBLIC NrMeleeSampleAbsent
.data
NrMeleeSamplePresent QWORD 0
NrMeleeSampleAbsent QWORD 0
NrDirectMeleeCameraDispatch QWORD 0
.code
; Each exact retail CALL supplies the player (or the EC8CA9 controller) in a nonvolatile register.
CameraSite MACRO entryName,sourceReg,siteIndex
entryName PROC
    mov r10,sourceReg
    mov r11d,siteIndex
    jmp ForwardMeleeCamera
entryName ENDP
ENDM
CameraSite NrMeleeCameraC248E2,rdi,0
CameraSite NrMeleeCameraCB83C0,rdi,1
CameraSite NrMeleeCameraCE95B4,rbx,2
CameraSite NrMeleeCameraEC8CA9,rbx,3

ForwardMeleeCamera PROC FRAME
    sub rsp,48h
    .allocstack 48h
    .endprolog
    mov rax,[rsp+70h]                ; preserve the three original stack arguments
    mov [rsp+20h],rax
    mov rax,[rsp+78h]
    mov [rsp+28h],rax
    mov rax,[rsp+80h]
    mov [rsp+30h],rax
    mov [rsp+38h],r10
    mov [rsp+40h],r11
    call QWORD PTR [NrDirectMeleeCameraDispatch]
    add rsp,48h
    ret
ForwardMeleeCamera ENDP

; The stock lookup has finished. RAX is the role belonging to the requested actor.
; Both continuations run in the original sampler frame with its output pointer intact.
NrMeleeSampleParticipant PROC
    test rax,rax
    jz absent
    jmp QWORD PTR [NrMeleeSamplePresent]
absent:
    jmp QWORD PTR [NrMeleeSampleAbsent]
NrMeleeSampleParticipant ENDP
END
