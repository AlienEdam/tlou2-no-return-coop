; Stand-ins for the two stock continuations. The register returned by the
; lookup must survive observation and reach these with the original frame.
.code
TestExitTail PROC
    movzx eax,byte ptr [rax]
    add rsp,40h
    pop rbx
    ret
TestExitTail ENDP
TestAdjacentTail PROC
    movzx eax,byte ptr [rax+1]
    add rsp,28h
    ret
TestAdjacentTail ENDP
END
