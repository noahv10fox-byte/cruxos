.globl linux_syscall_entry
.type linux_syscall_entry, @function
linux_syscall_entry:
    movq %rsp, user_rsp_saved(%rip)
    movq kernel_rsp_saved(%rip), %rsp

    pushq $0x1b
    pushq user_rsp_saved(%rip)
    pushq %r11
    pushq $0x23
    pushq %rcx

    pushq %rax
    pushq %rbx
    pushq %rcx
    pushq %rdx
    pushq %rsi
    pushq %rdi
    pushq %rbp
    pushq %r8
    pushq %r9
    pushq %r10
    pushq %r11
    pushq %r12
    pushq %r13
    pushq %r14
    pushq %r15

    movq %rsp, %rdi
    call linux_syscall_dispatch

    movq user_mode_active(%rip), %rax
    testq %rax, %rax
    jz 1f

    popq %r15
    popq %r14
    popq %r13
    popq %r12
    popq %r11
    popq %r10
    popq %r9
    popq %r8
    popq %rbp
    popq %rdi
    popq %rsi
    popq %rdx
    popq %rcx
    popq %rbx
    popq %rax

    popq %rcx
    addq $8, %rsp
    popq %r11
    popq %rsp
    sysretq

1:
    movq kernel_rsp_saved(%rip), %rsp
    ret
.size linux_syscall_entry, . - linux_syscall_entry

.globl linux_enter
.type linux_enter, @function
linux_enter:
    movq %rsp, kernel_rsp_saved(%rip)
    movq %rsi, %rsp
    pushq $0x1b
    pushq %rsi
    pushq $0x202
    pushq $0x23
    pushq %rdi
    iretq
.size linux_enter, . - linux_enter

.section .bss
.globl user_rsp_saved
user_rsp_saved: .quad 0
.previous

.section .note.GNU-stack,"",@progbits
