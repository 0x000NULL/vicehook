; 1,100 functions with the opening src/core.cpp's handlerId looks for, each with its own entry in the function table
.code
n = 0
handler macro number
h&number proc frame
  .endprolog
  cmp dword ptr [rcx+10h], 0
  js short @F
  ret
@@:
  mov rax, 5A5A000000000000h + n
  ret
  db 32 dup(0CCh)
h&number endp
endm
public handlers
handlers label proc
rept 1100
  n = n + 1
  handler %n
endm
end
