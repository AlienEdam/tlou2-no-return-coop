; Passive adapters at stock statistics calls. The original routines receive
; their untouched register and stack arguments, including distance in XMM3.
option casemap:none
EXTERN ScoreStat:PROC
EXTERN ScoreStockFire:QWORD
EXTERN ScoreStockHit:QWORD
EXTERN ScoreStockDeath:QWORD
EXTERN ScoreStockAlternate:QWORD
.code
tap MACRO symbol, kind, source, target
PUBLIC symbol
symbol PROC FRAME
    sub rsp, 0A8h
    .allocstack 0A8h
    .endprolog
    mov [rsp+20h], rcx
    mov [rsp+28h], rdx
    mov [rsp+30h], r8
    mov [rsp+38h], r9
    movdqu [rsp+40h], xmm0
    movdqu [rsp+50h], xmm1
    movdqu [rsp+60h], xmm2
    movdqu [rsp+70h], xmm3
    IF kind EQ 4
        mov r9, r8
        mov r8, rdx
    ELSEIF kind LT 3
        mov r9d, r8d
        mov r8, source
    ENDIF
    mov edx, kind
    call ScoreStat
    movdqu xmm0, [rsp+40h]
    movdqu xmm1, [rsp+50h]
    movdqu xmm2, [rsp+60h]
    movdqu xmm3, [rsp+70h]
    mov rcx, [rsp+20h]
    mov rdx, [rsp+28h]
    mov r8,  [rsp+30h]
    mov r9,  [rsp+38h]
    add rsp, 0A8h
    jmp QWORD PTR [target]
symbol ENDP
ENDM
tap ScoreGunFire,    0, rsi, ScoreStockFire
tap ScoreFlameFire,  0, rdi, ScoreStockFire
tap ScoreProjectile, 1, r14, ScoreStockHit
tap ScoreContact,    1, rsi, ScoreStockHit
tap ScoreArea,       2, rdi, ScoreStockHit
tap ScoreDeath,      3, r8, ScoreStockDeath
tap ScoreAlternate,  4, rdx, ScoreStockAlternate
END
