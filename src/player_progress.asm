; R14 is the independently named player whose constructor owns this block.
; At entry the stock initializer has already zeroed YMM0. The replica path
; preserves its other register initialization while omitting only the four stores.
EXTERN NrProgressConstructing:QWORD
EXTERN NrProgressStockReset:QWORD
EXTERN NrProgressAfterReset:QWORD
.code
NrProgressResetGate PROC
    pushfq
    push rax
    test r14,r14
    jz stock
    mov rax,[NrProgressConstructing]
    cmp r14,[rax]
    jne stock
    pop rax
    popfq
    vpxor xmm1,xmm1,xmm1
    jmp QWORD PTR [NrProgressAfterReset]
stock:
    pop rax
    popfq
    jmp QWORD PTR [NrProgressStockReset]
NrProgressResetGate ENDP
END
