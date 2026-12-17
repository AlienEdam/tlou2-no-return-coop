; SPDX-License-Identifier: GPL-3.0-only
; Entry observer. Preserve mixed integer / floating arguments and forward
; the caller's original stack unchanged, including optional stack arguments.
EXTERN NR_ChoiceNote:PROC
EXTERN NR_ChoiceNext:QWORD
.code
ChoiceEntry MACRO name, index
PUBLIC name
name PROC FRAME
    sub rsp, 0B8h
    .allocstack 0B8h
    .endprolog
    mov [rsp+20h], rcx
    mov [rsp+28h], rdx
    mov [rsp+30h], r8
    mov [rsp+38h], r9
    movdqu [rsp+40h], xmm0
    movdqu [rsp+50h], xmm1
    movdqu [rsp+60h], xmm2
    movdqu [rsp+70h], xmm3
    movdqu [rsp+80h], xmm4
    movdqu [rsp+90h], xmm5
    mov ecx, index
    lea rdx, [rsp+20h]
    mov r8, [rsp+0B8h]
    call NR_ChoiceNote
    movdqu xmm0, [rsp+40h]
    movdqu xmm1, [rsp+50h]
    movdqu xmm2, [rsp+60h]
    movdqu xmm3, [rsp+70h]
    movdqu xmm4, [rsp+80h]
    movdqu xmm5, [rsp+90h]
    mov rcx, [rsp+20h]
    mov rdx, [rsp+28h]
    mov r8, [rsp+30h]
    mov r9, [rsp+38h]
    add rsp, 0B8h
    jmp QWORD PTR [NR_ChoiceNext+index*8]
name ENDP
ENDM
ChoiceEntry NR_ChoiceAttack, 0
ChoiceEntry NR_ChoiceTable, 2
ChoiceEntry NR_ChoiceMove, 3
ChoiceEntry NR_ChoiceGround, 4
ChoiceEntry NR_ChoiceAir, 5
ChoiceEntry NR_ChoiceDeath, 6
ChoiceEntry NR_ChoicePhysics, 7
ChoiceEntry NR_ChoiceFallback, 8
ChoiceEntry NR_ChoiceFallRef, 10
END
