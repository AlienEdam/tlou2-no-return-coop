OPTION CASEMAP:NONE
EXTERN NrSignedDodgeTypeCheck:PROC
EXTERN NrObserveDodgeEvent:PROC
PUBLIC NrSignedDodgeTypeCheckEntry
PUBLIC NrObserveDodgeEventEntry
.code

; These retail callees are leaf functions. Preserve the caller's volatile
; registers across the C++ observer, except for the ordinary result in RAX.
SaveCaller MACRO
    sub rsp, 128h
    .allocstack 128h
    .endprolog
    mov [rsp+30h], rcx
    mov [rsp+38h], rdx
    mov [rsp+40h], r8
    mov [rsp+48h], r9
    mov [rsp+50h], r10
    mov [rsp+58h], r11
    vmovdqu ymmword ptr [rsp+60h], ymm0
    vmovdqu ymmword ptr [rsp+80h], ymm1
    vmovdqu ymmword ptr [rsp+0a0h], ymm2
    vmovdqu ymmword ptr [rsp+0c0h], ymm3
    vmovdqu ymmword ptr [rsp+0e0h], ymm4
    vmovdqu ymmword ptr [rsp+100h], ymm5
ENDM

RestoreCaller MACRO
    vmovdqu ymm0, ymmword ptr [rsp+60h]
    vmovdqu ymm1, ymmword ptr [rsp+80h]
    vmovdqu ymm2, ymmword ptr [rsp+0a0h]
    vmovdqu ymm3, ymmword ptr [rsp+0c0h]
    vmovdqu ymm4, ymmword ptr [rsp+0e0h]
    vmovdqu ymm5, ymmword ptr [rsp+100h]
    mov rcx, [rsp+30h]
    mov rdx, [rsp+38h]
    mov r8, [rsp+40h]
    mov r9, [rsp+48h]
    mov r10, [rsp+50h]
    mov r11, [rsp+58h]
    add rsp, 128h
    ret
ENDM

NrSignedDodgeTypeCheckEntry PROC FRAME
    SaveCaller
    mov rdx, r12                  ; current initializer descriptor
    mov r8, r15                   ; resolved descriptor attacker
    mov r9, [rsp+180h]            ; retail [rsp+50h] before the call
    mov [rsp+20h], rsi            ; current action instance
    call NrSignedDodgeTypeCheck
    RestoreCaller
NrSignedDodgeTypeCheckEntry ENDP

NrObserveDodgeEventEntry PROC FRAME
    SaveCaller
    mov r8, r13                   ; current authored-event action
    call NrObserveDodgeEvent
    RestoreCaller
NrObserveDodgeEventEntry ENDP
END
