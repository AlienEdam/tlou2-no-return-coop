; The three pinned direct callers retain the source actor across allocation.
; Forward both candidates before the compiler reuses either nonvolatile register.
; Tail dispatch preserves the original return address and argument slots.
EXTERN CloudSpawnDispatch:PROC
.code
CloudSpawnEntry PROC
    mov r8, r14
    mov r9, rsi
    jmp CloudSpawnDispatch
CloudSpawnEntry ENDP
END
