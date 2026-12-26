 ; Model a pre-existing x64 relative jump to another layer in this EXE.
EXTERN fixture_layer:PROC
.code
fixture_entry PROC
    jmp fixture_layer
fixture_entry ENDP
END
