OPTION CASEMAP:NONE
EXTERN StandalonePromptDispatch:PROC
EXTERN StandaloneCheckLayerPlayback:PROC
EXTERN RecordLayerPlaybackResult:PROC
PUBLIC TestPromptDispatch
PUBLIC TestLayerPlaybackQuery
PUBLIC TestLayerPlaybackPresent
.code
TestPromptDispatch PROC
    mov rax,rcx
    jmp StandalonePromptDispatch
TestPromptDispatch ENDP
TestLayerPlaybackQuery PROC
    mov rax,rcx
    jmp StandaloneCheckLayerPlayback
TestLayerPlaybackQuery ENDP
TestLayerPlaybackPresent PROC
    mov rcx,rax
    jmp RecordLayerPlaybackResult
TestLayerPlaybackPresent ENDP
END
