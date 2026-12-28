#if !defined(FROM_ASMFLAGS) || !defined(FROM_WORKSPACE)
#error "asmflags are missing"
#endif
#define RESULT 3
.globl from_preprocessed
.text
from_preprocessed:
  movl $RESULT, %eax
  ret
.section .note.GNU-stack,"",@progbits
