.globl gdt_flush
.type gdt_flush, @function
gdt_flush:
    lgdt (%rdi)
    /* reload data segments */
    mov $0x10, %ax
    mov %ax, %ds
    mov %ax, %es
    mov %ax, %ss
    mov %ax, %fs
    mov %ax, %gs
    /* reload CS with far return */
    pushq $0x08
    lea 1f(%rip), %rax
    pushq %rax
    lretq
1:
    ret
.size gdt_flush, . - gdt_flush

.globl tss_flush
.type tss_flush, @function
tss_flush:
    mov %di, %ax
    ltr %ax
    ret
.size tss_flush, . - tss_flush

.section .note.GNU-stack,"",@progbits
