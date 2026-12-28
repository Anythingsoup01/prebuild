global from_nasm
section .text
from_nasm:
  mov eax, FROM_ASMFLAGS
  ret
section .note.GNU-stack noalloc noexec nowrite progbits
