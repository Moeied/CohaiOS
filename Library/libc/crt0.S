.code64
.section .text
.global _start
.extern __libc_start_main

_start:
    andq $-16, %rsp
    xorq %rbp, %rbp
    call __libc_start_main
1:
    hlt
    jmp 1b
