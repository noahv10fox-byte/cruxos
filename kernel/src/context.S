.globl context_switch
.type context_switch, @function
context_switch:
    lea 8(%rsp), %rax
    mov %rax, 0x00(%rdi)
    mov (%rsp), %rax
    mov %rax, 0x08(%rdi)
    mov %rbx, 0x10(%rdi)
    mov %rbp, 0x18(%rdi)
    mov %r12, 0x20(%rdi)
    mov %r13, 0x28(%rdi)
    mov %r14, 0x30(%rdi)
    mov %r15, 0x38(%rdi)
    pushfq
    popq %rax
    mov %rax, 0x40(%rdi)

    mov 0x00(%rsi), %rsp
    mov 0x10(%rsi), %rbx
    mov 0x18(%rsi), %rbp
    mov 0x20(%rsi), %r12
    mov 0x28(%rsi), %r13
    mov 0x30(%rsi), %r14
    mov 0x38(%rsi), %r15
    mov 0x40(%rsi), %rax
    or $0x200, %rax
    pushq %rax
    popfq

    mov pending_cr3(%rip), %rax
    test %rax, %rax
    jz 1f
    mov %cr3, %rcx
    cmp %rcx, %rax
    je 1f
    mov %rax, %cr3
1:
    mov 0x08(%rsi), %rax
    jmp *%rax
.size context_switch, . - context_switch

.globl task_trampoline
.type task_trampoline, @function
task_trampoline:
    sti
    mov %r12, %rdi
    call *%r13
    call task_exit
1:
    hlt
    jmp 1b
.size task_trampoline, . - task_trampoline

.section .note.GNU-stack,"",@progbits
