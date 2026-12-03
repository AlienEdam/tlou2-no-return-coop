; Test executable only. The genuine settings call is directed at the shipped
; coordinator handler. Its immediate/CMP/CMOVE and the size calculations use
; the same instructions and constants as the archived retail constructor.
OPTION CASEMAP:NONE
EXTERN R21CoordinatorSettings:PROC
PUBLIC R21TestCoordinatorBranch
PUBLIC R22TestNativeCount
PUBLIC R22TestIndexedFrame
PUBLIC R22TestNestedStage
.code
R21TestCoordinatorBranch PROC FRAME
    push rbx
    .pushreg rbx
    push rbp
    .pushreg rbp
    push rsi
    .pushreg rsi
    push rdi
    .pushreg rdi
    sub rsp, 28h
    .allocstack 28h
    .endprolog
    mov rbx, rcx
    mov ebp, 40h
    xor esi, esi
    xor edx, edx
    xor ecx, ecx
    call R21CoordinatorSettings
    mov QWORD PTR [rbx], rax
    mov DWORD PTR [rbx+8], ebp
    mov DWORD PTR [rbx+12], esi
    mov r9, QWORD PTR [rbx+16]
    test r9, r9
    jz selectCapacity
    mov r8b, BYTE PTR [rbx+24]
    mov BYTE PTR [r9], r8b
selectCapacity:
    mov ecx, 1
    cmp BYTE PTR [rax+4566h], sil
    cmove ebp, ecx
    mov DWORD PTR [rbx+28], ebp
    imul edi, ebp, 13h
    mov eax, 8ch
    mul rdi
    mov QWORD PTR [rbx+32], rax
    mov edi, DWORD PTR [rbx+28]
    mov eax, 8
    mul rdi
    mov QWORD PTR [rbx+40], rax
    mov eax, ebp
    add rsp, 28h
    pop rdi
    pop rsi
    pop rbp
    pop rbx
    ret
R21TestCoordinatorBranch ENDP
; The actual retail loop's vtable lookup and argument convention.
R22TestNativeCount PROC FRAME
    sub rsp, 28h
    .allocstack 28h
    .endprolog
    mov rax, QWORD PTR [rcx]
    mov r8, QWORD PTR [rax+0c8h]
    xor edx, edx
    call r8
    add rsp, 28h
    ret
R22TestNativeCount ENDP
; One fixed caller frame models the two real settings calls and their indirect
; +C8 and +E8 dispatch. RSI/RBX retain the object and loop index between calls.
R22TestIndexedFrame PROC FRAME
    push rbx
    .pushreg rbx
    push rsi
    .pushreg rsi
    push rdi
    .pushreg rdi
    push r12
    .pushreg r12
    sub rsp, 28h
    .allocstack 28h
    .endprolog
    mov rsi, rcx
    mov ebx, edx
    mov rdi, r8
    mov r12, r9
    call rdi
    mov rcx, rax
    mov rdx, QWORD PTR [rax]
    mov r8, QWORD PTR [rdx+0c8h]
    xor edx, edx
    call r8
    cmp ebx, eax
    jae noActor
    mov rcx, rsi
    mov edx, ebx
    call r12
    mov r8b, 1
    mov edx, ebx
    mov rcx, QWORD PTR [rax]
    mov r9, QWORD PTR [rcx+0e8h]
    mov rcx, rax
    call r9
    jmp indexedDone
noActor:
    xor eax, eax
indexedDone:
    add rsp, 28h
    pop r12
    pop rdi
    pop rsi
    pop rbx
    ret
R22TestIndexedFrame ENDP
; Preserve the outer loop but move the settings call onto a nested return slot.
R22TestNestedStage PROC FRAME
    sub rsp, 28h
    .allocstack 28h
    .endprolog
    call QWORD PTR [rcx+8]
    add rsp, 28h
    ret
R22TestNestedStage ENDP
END
