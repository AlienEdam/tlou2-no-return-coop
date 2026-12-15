; Exercise the production x64 adapters with ordinary process memory.
option casemap:none
EXTERN ScoreGunFire:PROC,ScoreFlameFire:PROC,ScoreProjectile:PROC,ScoreContact:PROC
EXTERN ScoreArea:PROC,ScoreDeath:PROC,ScoreAlternate:PROC
PUBLIC ScoreStockFire,ScoreStockHit,ScoreStockDeath,ScoreStockAlternate
PUBLIC ScoreStat,ScoreAdapterFixture
.data
ScoreStockFire QWORD OFFSET Original
ScoreStockHit QWORD OFFSET Original
ScoreStockDeath QWORD OFFSET Original
ScoreStockAlternate QWORD OFFSET Original
expectedKind DWORD 0
expectedSource QWORD 0
expectedFlags QWORD 0
observed DWORD 0
.code
ScoreStat PROC
    cmp rcx, 111h
    jne observedBad
    cmp edx, expectedKind
    jne observedBad
    cmp r8, expectedSource
    jne observedBad
    cmp r9, expectedFlags
    jne observedBad
    inc observed
observedBad:
    xor ecx,ecx
    xor edx,edx
    xor r8d,r8d
    xor r9d,r9d
    pxor xmm0,xmm0
    pxor xmm1,xmm1
    pxor xmm2,xmm2
    pxor xmm3,xmm3
    ret
ScoreStat ENDP
Original PROC
    cmp rcx,111h
    jne bad
    cmp rdx,222h
    jne bad
    cmp r8,333h
    jne bad
    cmp r9,444h
    jne bad
    cmp QWORD PTR [rsp+28h],555h
    jne bad
    movd eax,xmm0
    cmp eax,111h
    jne bad
    movd eax,xmm1
    cmp eax,222h
    jne bad
    movd eax,xmm2
    cmp eax,333h
    jne bad
    movd eax,xmm3
    cmp eax,444h
    jne bad
    mov eax,1
    ret
bad:
    xor eax,eax
    ret
Original ENDP
checkOne MACRO adapter,kind,source,flags
    mov ecx,111h
    mov edx,222h
    mov r8d,333h
    mov r9d,444h
    mov QWORD PTR [rsp+20h],555h
    movd xmm0,ecx
    movd xmm1,edx
    movd xmm2,r8d
    movd xmm3,r9d
    mov expectedKind,kind
    mov expectedSource,source
    mov expectedFlags,flags
    call adapter
    test eax,eax
    jz done
ENDM
ScoreAdapterFixture PROC FRAME
    push rsi
    .pushreg rsi
    push rdi
    .pushreg rdi
    push r14
    .pushreg r14
    sub rsp,30h
    .allocstack 30h
    .endprolog
    mov esi,61h
    mov edi,71h
    mov r14d,141h
    mov observed,0
    checkOne ScoreGunFire,0,61h,333h
    checkOne ScoreFlameFire,0,71h,333h
    checkOne ScoreProjectile,1,141h,333h
    checkOne ScoreContact,1,61h,333h
    checkOne ScoreArea,2,71h,333h
    checkOne ScoreDeath,3,333h,444h
    checkOne ScoreAlternate,4,222h,333h
    xor eax,eax
    cmp observed,7
    sete al
done:
    add rsp,30h
    pop r14
    pop rdi
    pop rsi
    ret
ScoreAdapterFixture ENDP
END
