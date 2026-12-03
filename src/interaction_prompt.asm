; The retail interaction presenter has the receiver in RAX at this point.
; Its existing epilogue restores R13 when presentation is skipped.
OPTION CASEMAP:NONE
EXTERN StandalonePromptResume:QWORD
EXTERN StandalonePromptSkip:QWORD
EXTERN StandaloneMissingPrompts:QWORD
EXTERN StandaloneActorLookupResume:QWORD
EXTERN StandaloneActorLookupNext:QWORD
EXTERN StandaloneEmptyActorEntries:QWORD
EXTERN StandaloneLayerPlaybackResume:QWORD
EXTERN StandaloneLayerQueryFalse:QWORD
EXTERN StandaloneEmptyLayerPlaybacks:QWORD
EXTERN NrNoteEmptyLanding:PROC
EXTERN NrOriginalLandingCheck:QWORD
EXTERN NrLandingWithoutAnimation:QWORD
PUBLIC NrLandingSelectionEntry
PUBLIC StandalonePromptDispatch
PUBLIC StandaloneCheckActorEntry
PUBLIC StandaloneCheckLayerPlayback
.code
StandalonePromptDispatch PROC
    test rax,rax
    jz missing_receiver
    jmp QWORD PTR [StandalonePromptResume]
missing_receiver:
    lock inc QWORD PTR [StandaloneMissingPrompts]
    jmp QWORD PTR [StandalonePromptSkip]
StandalonePromptDispatch ENDP
; The encounter lookup has already checked the handle and its generation. A
; missing actor is an ordinary nonmatch. Keep the native search and output index.
StandaloneCheckActorEntry PROC
    test rcx,rcx
    jz empty_entry
    jmp QWORD PTR [StandaloneActorLookupResume]
empty_entry:
    lock inc QWORD PTR [StandaloneEmptyActorEntries]
    jmp QWORD PTR [StandaloneActorLookupNext]
StandaloneCheckActorEntry ENDP
; A layer can exist between playbacks. Use the predicate's own false result
; and argument cleanup, just as it does when the layer itself is absent.
StandaloneCheckLayerPlayback PROC
    test rax,rax
    jnz playback_present
    lock inc QWORD PTR [StandaloneEmptyLayerPlaybacks]
    jmp QWORD PTR [StandaloneLayerQueryFalse]
playback_present:
    jmp QWORD PTR [StandaloneLayerPlaybackResume]
StandaloneCheckLayerPlayback ENDP
; At this interior site RSP is already 16-byte aligned, R14 is the actor
; and RAX is the selector result. The relocated instructions set RDX/RCX
; before calling the two-argument landing predicate.
NrLandingSelectionEntry PROC
    test rax, rax
    jnz landingNative
    mov rcx, r14
    sub rsp, 20h
    call NrNoteEmptyLanding
    add rsp, 20h
    jmp QWORD PTR [NrLandingWithoutAnimation]
landingNative:
    jmp QWORD PTR [NrOriginalLandingCheck]
NrLandingSelectionEntry ENDP
END
