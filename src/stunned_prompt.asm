OPTION CASEMAP:NONE
PUBLIC NrStunnedPromptCheck
PUBLIC NrStunnedPromptStock
PUBLIC NrStunnedPromptSkip
PUBLIC NrStunnedPromptDispatch
PUBLIC NrFinderFacingCheck, NrFinderRangeCheck, NrFinderFacingStock, NrFinderRangeStock
PUBLIC NrFinderFacingDispatch, NrFinderRangeDispatch
PUBLIC NrFinderQueryCheck, NrFinderQueryStock, NrFinderQueryDispatch
PUBLIC NrFinderEarlyCheck, NrFinderEarlyStock
PUBLIC NrFinderRequesterExit, NrFinderTaskExit, NrFinderGlobalExit, NrFinderLookupExit, NrFinderOwnerExit
.data
NrFinderQueryCheck QWORD 0
NrFinderQueryStock QWORD 0
NrFinderEarlyCheck QWORD 0
NrFinderEarlyStock QWORD 5 DUP(0)
NrFinderFacingCheck QWORD 0
NrFinderRangeCheck QWORD 0
NrFinderFacingStock QWORD 0
NrFinderRangeStock QWORD 0
NrStunnedPromptCheck QWORD 0
NrStunnedPromptStock QWORD 0
NrStunnedPromptSkip QWORD 0
.code
RestorePresenter MACRO
    movdqu xmm0,[rsp+60h]
    movdqu xmm1,[rsp+70h]
    movdqu xmm2,[rsp+80h]
    movdqu xmm3,[rsp+90h]
    movdqu xmm4,[rsp+0a0h]
    movdqu xmm5,[rsp+0b0h]
    mov rax,[rsp+58h]
    mov rcx,[rsp+0c0h]
    mov rdx,[rsp+30h]
    mov r8,[rsp+38h]
    mov r9,[rsp+40h]
    mov r10,[rsp+48h]
    mov r11,[rsp+50h]
    add rsp,0c8h
    popfq
ENDM
; Interior of the stock presenter. Its stack is aligned for a nested Windows x64 call.
NrStunnedPromptDispatch PROC
    pushfq
    sub rsp,0c8h
    mov [rsp+58h],rax
    mov [rsp+0c0h],rcx
    lea rax,[rbp-30h]                  ; same stock result holds the candidate handle and option byte
    mov [rsp+20h],rax
    movzx eax,cl                       ; native stun or stock alternate fact
    mov [rsp+28h],eax
    mov [rsp+30h],rdx
    mov [rsp+38h],r8
    mov [rsp+40h],r9
    mov [rsp+48h],r10
    mov [rsp+50h],r11
    movdqu [rsp+60h],xmm0
    movdqu [rsp+70h],xmm1
    movdqu [rsp+80h],xmm2
    movdqu [rsp+90h],xmm3
    movdqu [rsp+0a0h],xmm4
    movdqu [rsp+0b0h],xmm5
    mov rcx,r14                        ; melee controller
    mov rdx,r15                        ; generation-checked current target
    mov r8,rdi                         ; authored grab label
    mov r9,rsi                         ; authored strike label
    call QWORD PTR [NrStunnedPromptCheck]
    cmp eax,1
    je partnerChoices
    cmp eax,2
    jne keepLabels
    mov rsi,06ecd5c09e080c29dh          ; stock strike label, consumed by the original tail
keepLabels:
    RestorePresenter
    jmp QWORD PTR [NrStunnedPromptStock]
partnerChoices:
    RestorePresenter
    jmp QWORD PTR [NrStunnedPromptSkip]
NrStunnedPromptDispatch ENDP

; Both sites are aligned interiors immediately before the original unsigned branch.
; Preserve the comparison flags and every volatile register used across the probe.
SaveFinder MACRO
    pushfq
    sub rsp,0c8h
    mov [rsp+58h],rax
    mov [rsp+0c0h],rcx
    mov [rsp+30h],rdx
    mov [rsp+38h],r8
    mov [rsp+40h],r9
    mov [rsp+48h],r10
    mov [rsp+50h],r11
    movdqu [rsp+60h],xmm0
    movdqu [rsp+70h],xmm1
    movdqu [rsp+80h],xmm2
    movdqu [rsp+90h],xmm3
    movdqu [rsp+0a0h],xmm4
    movdqu [rsp+0b0h],xmm5
ENDM
FinderTap MACRO callback, continuation, isRange
    SaveFinder
    mov rcx,rdi
    mov rdx,rbx
    mov [rsp+20h],r14
    IF isRange
        mov [rsp+28h],r15
        movd r8d,xmm7
        movd r9d,xmm6
    ELSE
        mov qword ptr [rsp+28h],0
        movd r8d,xmm2
        movd r9d,xmm4
    ENDIF
    call QWORD PTR [callback]
    RestorePresenter
    jmp QWORD PTR [continuation]
ENDM
; The physical selector is about to resolve its fallback search result. The
; save area is D0h bytes. No handle pointer is followed by this observer.
NrFinderQueryDispatch PROC
    SaveFinder
    mov rcx,rsi
    mov rdx,[rsp+2f0h]
    mov r8d,[rsp+2f8h]
    call QWORD PTR [NrFinderQueryCheck]
    RestorePresenter
    jmp QWORD PTR [NrFinderQueryStock]
NrFinderQueryDispatch ENDP
; Observe only the taken empty-result edge. On both paths the trampoline executes
; the stock condition with its original flags. RDI is the controller throughout.
EarlyTap MACRO procName, slot, passBranch
    LOCAL resume
    procName PROC
        passBranch resume
        SaveFinder
        mov rcx,rdi
        mov edx,slot
        IF slot EQ 3
            mov r8,[rsp+0c0h]          ; the pinned object filter preserves its input in RCX
        ELSEIF slot EQ 4
            mov r8,rbx
        ELSE
            xor r8d,r8d
        ENDIF
        call QWORD PTR [NrFinderEarlyCheck]
        RestorePresenter
    resume:
        jmp QWORD PTR [NrFinderEarlyStock + 8*slot]
    procName ENDP
ENDM
EarlyTap NrFinderRequesterExit, 0, jz
EarlyTap NrFinderTaskExit, 1, jz
EarlyTap NrFinderGlobalExit, 2, jnz
EarlyTap NrFinderLookupExit, 3, jnz
EarlyTap NrFinderOwnerExit, 4, jnz

NrFinderFacingDispatch PROC
    FinderTap NrFinderFacingCheck, NrFinderFacingStock, 0
NrFinderFacingDispatch ENDP
NrFinderRangeDispatch PROC
    FinderTap NrFinderRangeCheck, NrFinderRangeStock, 1
NrFinderRangeDispatch ENDP
END
