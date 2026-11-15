# SPDX-License-Identifier: MIT
.text
.globl __tlibc_start
__tlibc_start:
    mov (%rsp), %rdi
    lea 8(%rsp), %rsi
    lea 16(%rsp,%rdi,8), %rdx
    call toy_linux_start
    mov %rax, %rdi
    mov $60, %rax
    syscall
