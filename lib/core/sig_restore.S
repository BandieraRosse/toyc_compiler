/* SPDX-License-Identifier: MIT */
.text
.globl rt_sig_restore
.type rt_sig_restore, @function
rt_sig_restore:
    mov $15, %rax
    syscall
.size rt_sig_restore, .-rt_sig_restore
.section .note.GNU-stack,"",@progbits
