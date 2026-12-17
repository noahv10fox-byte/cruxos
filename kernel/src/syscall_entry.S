.globl syscall_entry
.type syscall_entry, @function
syscall_entry:
    /* CPU already pushed: rip, cs, rflags, rsp, ss (iret frame) */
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
    call syscall_dispatch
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
    iretq
.size syscall_entry, . - syscall_entry

.globl user_enter
.type user_enter, @function
user_enter:
    /* rdi = entry, rsi = user stack top */
    movq %rsp, kernel_rsp_saved(%rip)
    movq %rsi, %rsp
    pushq $0x1b            /* SS = user data | 3 */
    pushq %rsi             /* RSP */
    pushq $0x202           /* RFLAGS (IF) */
    pushq $0x23            /* CS = user code | 3 */
    pushq %rdi             /* RIP */
    iretq
.size user_enter, . - user_enter

.globl user_return_point
.type user_return_point, @function
user_return_point:
    ret
.size user_return_point, . - user_return_point

.section .note.GNU-stack,"",@progbits
