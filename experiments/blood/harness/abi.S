/* psp-gcc calls with EABI (arguments 5 to 8 in $8-$11), LLVM compiles o32 (from
   16($sp) on, below them a 16-byte area the callee owns). Six words in, none back. */
    .set noreorder
    .section .text.ambient_wash_psp,"ax",@progbits
    .globl ambient_wash_psp
    .type ambient_wash_psp,@function
    .ent ambient_wash_psp
ambient_wash_psp:
    addiu $sp,$sp,-32
    sw $31,28($sp)
    sw $8,16($sp)
    jal ambient_wash
    sw $9,20($sp)
    lw $31,28($sp)
    jr $31
    addiu $sp,$sp,32
    .end ambient_wash_psp
    .size ambient_wash_psp,.-ambient_wash_psp
