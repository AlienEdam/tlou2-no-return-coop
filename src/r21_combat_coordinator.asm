OPTION CASEMAP:NONE
EXTERN R21CoordinatorStockSettings:QWORD
EXTERN R22CoordinatorConstruction:PROC
EXTERN R22CoordinatorCountObject:PROC
EXTERN R22CoordinatorActorObject:PROC
EXTERN R22CoordinatorRow:PROC
PUBLIC R21CoordinatorSettings
PUBLIC R22CoordinatorCountFromRsi
PUBLIC R22CoordinatorCountFromRdi
PUBLIC R22CoordinatorRowFromEdi
PUBLIC R22CoordinatorRowFromEbx
PUBLIC R22CoordinatorActorFromRsi
PUBLIC R22CoordinatorActorFromRdi

; The pinned constructor consumes RAX exactly once at +4566h, then overwrites
; EAX. This private comparison byte lets the stock CMOVE keep one sampled
; choice through a game-mode transition. Both arrays use the resulting EBP.
.const
ALIGN 16
coordinatorCompareView BYTE 4566h DUP(0), 1

.code
R21CoordinatorSettings PROC FRAME
    sub rsp, 28h
    .allocstack 28h
    .endprolog
    xor edx, edx
    xor ecx, ecx
    call QWORD PTR [R21CoordinatorStockSettings]
    test rax, rax
    jz done
    movzx ecx, BYTE PTR [rax+4566h]
    mov DWORD PTR [rsp+20h], ecx
    call R22CoordinatorConstruction
    cmp DWORD PTR [rsp+20h], 0
    jne comparison
    mov ebp, 2                       ; alternative is otherwise the game's 64
comparison:
    lea rax, coordinatorCompareView
done:
    add rsp, 28h
    ret
R21CoordinatorSettings ENDP

; Both retail loops use real E8 calls. Their pinned nonvolatile registers hold
; the current coordinator or loop index. The third argument is unused by the
; genuine two-argument native. Leaf tail dispatch retains the caller's stack.
R22CoordinatorCountFromRsi PROC
    mov r8, rsi
    mov r9d, edi
    jmp R22CoordinatorCountObject
R22CoordinatorCountFromRsi ENDP
R22CoordinatorCountFromRdi PROC
    mov r8, rdi
    mov r9d, ebx
    jmp R22CoordinatorCountObject
R22CoordinatorCountFromRdi ENDP
R22CoordinatorActorFromRsi PROC
    mov r8, rsi
    mov r9d, edi
    jmp R22CoordinatorActorObject
R22CoordinatorActorFromRsi ENDP
R22CoordinatorActorFromRdi PROC
    mov r8, rdi
    mov r9d, ebx
    jmp R22CoordinatorActorObject
R22CoordinatorActorFromRdi ENDP
R22CoordinatorRowFromEdi PROC
    mov r8d, edi
    jmp R22CoordinatorRow
R22CoordinatorRowFromEdi ENDP
R22CoordinatorRowFromEbx PROC
    mov r8d, ebx
    jmp R22CoordinatorRow
R22CoordinatorRowFromEbx ENDP
END
