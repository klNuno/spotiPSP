	.text
	.section	.mdebug.abi32,"",@progbits
	.nan	legacy
	.text
	.file	"llvm-link"
	.section	.text.unlikely.__blood_trap_bounds_check_id,"ax",@progbits
	.p2align	2                               # -- Begin function __blood_trap_bounds_check_id
	.type	__blood_trap_bounds_check_id,@function
	.set	nomicromips
	.set	nomips16
	.ent	__blood_trap_bounds_check_id
__blood_trap_bounds_check_id:           # @__blood_trap_bounds_check_id
	.frame	$sp,0,$ra
	.mask 	0x00000000,0
	.fmask	0x00000000,0
	.set	noreorder
	.set	nomacro
	.set	noat
# %bb.0:                                # %entry
	lui	$1, %hi(__blood_last_trap)
	addiu	$2, $zero, 4
	sw	$2, %lo(__blood_last_trap)($1)
	addiu	$1, $1, %lo(__blood_last_trap)
	sw	$5, 4($1)
	sw	$4, 8($1)
	sw	$zero, 12($1)
	break
	.set	at
	.set	macro
	.set	reorder
	.end	__blood_trap_bounds_check_id
$func_end0:
	.size	__blood_trap_bounds_check_id, ($func_end0)-__blood_trap_bounds_check_id
                                        # -- End function
	.section	.rodata.cst4,"aM",@progbits,4
	.p2align	2, 0x0                          # -- Begin function bl_back_long
$CPI1_0:
	.4byte	0x3f3504f3                      # float 0.707106769
	.section	.text.bl_back_long,"ax",@progbits
	.globl	bl_back_long
	.p2align	2
	.type	bl_back_long,@function
	.set	nomicromips
	.set	nomips16
	.ent	bl_back_long
bl_back_long:                           # @bl_back_long
	.frame	$sp,72,$ra
	.mask 	0x00010000,-52
	.fmask	0xfff00000,-4
	.set	noreorder
	.set	nomacro
	.set	noat
# %bb.0:                                # %entry
	addiu	$sp, $sp, -72
	swc1	$f31, 68($sp)                   # 4-byte Folded Spill
	swc1	$f30, 64($sp)                   # 4-byte Folded Spill
	swc1	$f29, 60($sp)                   # 4-byte Folded Spill
	swc1	$f28, 56($sp)                   # 4-byte Folded Spill
	swc1	$f27, 52($sp)                   # 4-byte Folded Spill
	swc1	$f26, 48($sp)                   # 4-byte Folded Spill
	swc1	$f25, 44($sp)                   # 4-byte Folded Spill
	swc1	$f24, 40($sp)                   # 4-byte Folded Spill
	swc1	$f23, 36($sp)                   # 4-byte Folded Spill
	swc1	$f22, 32($sp)                   # 4-byte Folded Spill
	swc1	$f21, 28($sp)                   # 4-byte Folded Spill
	swc1	$f20, 24($sp)                   # 4-byte Folded Spill
	sw	$16, 20($sp)                    # 4-byte Folded Spill
	lui	$7, %hi(__blood_rt_tls.0)
	lui	$1, %hi(qconst_val_0109ef3d49e0793a68653b7163ac1379)
	addiu	$8, $7, %lo(__blood_rt_tls.0)
	addiu	$2, $1, %lo(qconst_val_0109ef3d49e0793a68653b7163ac1379)
	lw	$1, %lo(__blood_rt_tls.0)($7)
	lw	$3, 4($8)
	sw	$1, 8($sp)
	sw	$3, 12($sp)
	or	$1, $1, $3
	lui	$3, %hi(qconst_val_4426e94de9b6cb704c7c77d490a49ef6)
	addiu	$6, $3, %lo(qconst_val_4426e94de9b6cb704c7c77d490a49ef6)
	lui	$3, %hi(qconst_val_06feb3b276aa6ec2febfc13385057c43)
	addiu	$3, $3, %lo(qconst_val_06feb3b276aa6ec2febfc13385057c43)
	#APP
	#NO_APP
	beqz	$1, $BB1_2
	nop
# %bb.1:                                # %cs_sv_clr
	sw	$zero, %lo(__blood_rt_tls.0)($7)
	sw	$zero, 4($8)
$BB1_2:                                 # %cs_sv_done
	lui	$1, %hi($CPI1_0)
	lwc1	$f0, %lo($CPI1_0)($1)
	addiu	$7, $3, 32
	addiu	$8, $5, 2048
	addiu	$9, $4, 2048
	addiu	$10, $6, 28
	addiu	$12, $zero, 896
	addiu	$11, $zero, 1024
	#APP
	#NO_APP
	#APP
	#NO_APP
	swc1	$f0, 0($sp)                     # 4-byte Folded Spill
$BB1_3:                                 # %idx_ok_0.i.i.6.i
                                        # =>This Inner Loop Header: Depth=1
	addiu	$1, $12, -512
	addiu	$14, $12, -640
	xori	$1, $1, 1023
	xori	$14, $14, 1023
	sll	$1, $1, 2
	xori	$25, $12, 1023
	sll	$14, $14, 2
	sll	$25, $25, 2
	addu	$1, $4, $1
	addiu	$16, $12, -896
	addiu	$13, $12, -128
	addu	$25, $4, $25
	addu	$14, $4, $14
	lwc1	$f7, 0($1)
	xori	$1, $16, 1023
	addiu	$15, $12, -256
	xori	$13, $13, 1023
	addiu	$24, $12, -384
	lwc1	$f5, 28($7)
	lwc1	$f6, 1536($9)
	lwc1	$f8, 0($25)
	lwc1	$f9, -8($7)
	lwc1	$f10, -4($7)
	lwc1	$f12, -512($9)
	lwc1	$f13, 24($7)
	lwc1	$f14, -12($7)
	lwc1	$f16, 0($14)
	lwc1	$f17, -16($7)
	sll	$1, $1, 2
	lwc1	$f18, -1024($9)
	xori	$24, $24, 1023
	sll	$13, $13, 2
	xori	$15, $15, 1023
	addu	$1, $4, $1
	addu	$13, $4, $13
	sll	$24, $24, 2
	sll	$15, $15, 2
	mul.s	$f15, $f6, $f5
	mul.s	$f19, $f8, $f13
	mul.s	$f20, $f12, $f10
	mul.s	$f21, $f7, $f9
	mul.s	$f25, $f18, $f14
	mul.s	$f29, $f16, $f17
	mul.s	$f12, $f12, $f9
	mul.s	$f10, $f7, $f10
	mul.s	$f16, $f16, $f14
	lwc1	$f14, 0($1)
	addiu	$1, $12, -768
	addu	$24, $4, $24
	lwc1	$f3, 0($13)
	addu	$13, $4, $15
	xori	$1, $1, 1023
	lwc1	$f11, 8($7)
	lwc1	$f22, 0($7)
	lwc1	$f23, 0($9)
	lwc1	$f24, 512($9)
	lwc1	$f27, 0($13)
	lwc1	$f28, 12($7)
	mul.s	$f7, $f6, $f13
	lwc1	$f13, 0($24)
	lwc1	$f0, 4($7)
	sll	$1, $1, 2
	addu	$1, $4, $1
	mul.s	$f26, $f8, $f5
	sub.s	$f5, $f19, $f15
	mul.s	$f15, $f24, $f11
	sub.s	$f6, $f21, $f20
	mul.s	$f19, $f23, $f22
	mul.s	$f17, $f18, $f17
	mul.s	$f18, $f27, $f28
	add.s	$f10, $f12, $f10
	mul.s	$f21, $f13, $f0
	mul.s	$f12, $f24, $f28
	lwc1	$f24, -24($7)
	lwc1	$f28, -1536($9)
	sub.s	$f25, $f29, $f25
	mul.s	$f0, $f23, $f0
	lwc1	$f23, 0($1)
	lwc1	$f29, -20($7)
	mul.s	$f22, $f13, $f22
	mul.s	$f13, $f28, $f24
	mul.s	$f11, $f27, $f11
	mul.s	$f27, $f23, $f29
	mul.s	$f28, $f28, $f29
	mul.s	$f23, $f23, $f24
	add.s	$f7, $f7, $f26
	add.s	$f15, $f15, $f18
	add.s	$f18, $f13, $f27
	sub.s	$f24, $f11, $f12
	sub.s	$f23, $f23, $f28
	sub.s	$f27, $f6, $f5
	sub.s	$f28, $f18, $f15
	sub.s	$f12, $f10, $f7
	sub.s	$f13, $f23, $f24
	lwc1	$f1, 16($7)
	lwc1	$f2, 20($7)
	lwc1	$f4, 1024($9)
	mul.s	$f31, $f3, $f1
	mul.s	$f30, $f4, $f2
	mul.s	$f1, $f4, $f1
	mul.s	$f2, $f3, $f2
	sub.s	$f3, $f28, $f27
	add.s	$f4, $f13, $f12
	sub.s	$f26, $f31, $f30
	add.s	$f16, $f17, $f16
	add.s	$f17, $f19, $f21
	sub.s	$f19, $f4, $f3
	lwc1	$f8, -28($7)
	lwc1	$f9, -32($7)
	lwc1	$f20, -2048($9)
	add.s	$f31, $f1, $f2
	lwc1	$f1, 0($sp)                     # 4-byte Folded Reload
	mul.s	$f29, $f20, $f9
	mul.s	$f30, $f14, $f8
	mul.s	$f2, $f19, $f1
	sub.s	$f19, $f25, $f26
	add.s	$f23, $f23, $f24
	add.s	$f24, $f25, $f26
	mul.s	$f20, $f20, $f8
	mul.s	$f25, $f14, $f9
	sub.s	$f0, $f22, $f0
	add.s	$f22, $f29, $f30
	lwc1	$f29, 8($10)
	sub.s	$f20, $f25, $f20
	swc1	$f29, 4($sp)                    # 4-byte Folded Spill
	add.s	$f6, $f6, $f5
	sub.s	$f29, $f22, $f17
	add.s	$f17, $f22, $f17
	add.s	$f7, $f10, $f7
	add.s	$f10, $f18, $f15
	add.s	$f15, $f16, $f31
	add.s	$f18, $f20, $f0
	sub.s	$f0, $f20, $f0
	sub.s	$f22, $f10, $f7
	add.s	$f7, $f10, $f7
	sub.s	$f10, $f18, $f24
	add.s	$f20, $f17, $f15
	add.s	$f18, $f18, $f24
	add.s	$f24, $f23, $f6
	sub.s	$f6, $f23, $f6
	sub.s	$f15, $f17, $f15
	add.s	$f21, $f4, $f3
	sub.s	$f16, $f16, $f31
	add.s	$f27, $f28, $f27
	add.s	$f28, $f15, $f6
	add.s	$f30, $f18, $f24
	sub.s	$f18, $f18, $f24
	add.s	$f24, $f20, $f7
	sub.s	$f20, $f20, $f7
	sub.s	$f7, $f13, $f12
	sub.s	$f12, $f10, $f22
	lwc1	$f26, -16($10)
	mul.s	$f21, $f21, $f1
	add.s	$f25, $f0, $f16
	sub.s	$f17, $f29, $f19
	sub.s	$f15, $f15, $f6
	add.s	$f10, $f10, $f22
	add.s	$f6, $f29, $f19
	mul.s	$f13, $f28, $f26
	mul.s	$f19, $f12, $f26
	add.s	$f22, $f7, $f27
	sub.s	$f26, $f7, $f27
	lwc1	$f8, 12($10)
	lwc1	$f9, 16($10)
	lwc1	$f14, 0($10)
	lwc1	$f4, -4($10)
	lwc1	$f11, 24($10)
	lwc1	$f3, 20($10)
	lwc1	$f5, -20($10)
	add.s	$f23, $f25, $f21
	sub.s	$f31, $f17, $f2
	mul.s	$f7, $f22, $f1
	lwc1	$f22, 4($10)
	swc1	$f30, -2044($8)
	mul.s	$f27, $f20, $f14
	mul.s	$f14, $f18, $f14
	swc1	$f24, -2048($8)
	mul.s	$f24, $f15, $f9
	mul.s	$f9, $f10, $f9
	mul.s	$f10, $f10, $f8
	mul.s	$f8, $f15, $f8
	mul.s	$f15, $f26, $f1
	sub.s	$f0, $f0, $f16
	mul.s	$f16, $f18, $f4
	mul.s	$f4, $f20, $f4
	sub.s	$f21, $f25, $f21
	mul.s	$f12, $f12, $f5
	add.s	$f1, $f17, $f2
	mul.s	$f25, $f31, $f11
	sub.s	$f18, $f6, $f7
	sub.s	$f20, $f0, $f15
	mul.s	$f5, $f28, $f5
	mul.s	$f29, $f31, $f3
	mul.s	$f3, $f23, $f3
	add.s	$f4, $f4, $f14
	lwc1	$f14, -8($10)
	add.s	$f8, $f8, $f9
	lwc1	$f9, -12($10)
	lwc1	$f30, 4($sp)                    # 4-byte Folded Reload
	sub.s	$f12, $f12, $f13
	sub.s	$f13, $f16, $f27
	mul.s	$f16, $f1, $f14
	mul.s	$f14, $f21, $f14
	mul.s	$f1, $f1, $f9
	mul.s	$f11, $f23, $f11
	mul.s	$f26, $f18, $f30
	mul.s	$f28, $f20, $f22
	sub.s	$f3, $f3, $f25
	add.s	$f5, $f5, $f19
	mul.s	$f2, $f20, $f30
	mul.s	$f18, $f18, $f22
	sub.s	$f10, $f10, $f24
	add.s	$f6, $f6, $f7
	add.s	$f0, $f0, $f15
	add.s	$f1, $f1, $f14
	lwc1	$f14, -24($10)
	lwc1	$f7, 0($6)
	sub.s	$f17, $f28, $f26
	add.s	$f11, $f29, $f11
	mul.s	$f9, $f21, $f9
	add.s	$f2, $f18, $f2
	swc1	$f10, 1028($8)
	swc1	$f8, 1024($8)
	swc1	$f13, 4($8)
	swc1	$f4, 0($8)
	swc1	$f12, -1020($8)
	swc1	$f5, -1024($8)
	swc1	$f3, 1540($8)
	mul.s	$f3, $f14, $f6
	mul.s	$f4, $f14, $f0
	mul.s	$f0, $f7, $f0
	mul.s	$f5, $f7, $f6
	sub.s	$f9, $f9, $f16
	swc1	$f11, 1536($8)
	swc1	$f17, 516($8)
	swc1	$f2, 512($8)
	sub.s	$f0, $f0, $f3
	add.s	$f2, $f5, $f4
	addiu	$1, $12, 2
	swc1	$f9, -508($8)
	swc1	$f1, -512($8)
	swc1	$f0, -1532($8)
	swc1	$f2, -1536($8)
	addiu	$6, $6, 56
	addiu	$7, $7, 64
	addiu	$8, $8, 8
	addiu	$9, $9, 8
	addiu	$10, $10, 56
	bne	$1, $11, $BB1_3
	move	$12, $1
# %bb.4:                                # %bsl_ok_13.i.preheader
	lui	$1, %hi($CPI1_0)
	lwc1	$f0, %lo($CPI1_0)($1)
	lui	$1, %hi(qconst_val_0109ef3d49e0793a68653b7163ac1379)
	addiu	$6, $5, 256
	addiu	$7, $zero, 0
	addiu	$8, $1, %lo(qconst_val_0109ef3d49e0793a68653b7163ac1379)
	addiu	$9, $zero, 448
	addiu	$10, $zero, 8
$BB1_5:                                 # %bsl_ok_13.i
                                        # =>This Loop Header: Depth=1
                                        #     Child Loop BB1_6 Depth 2
	move	$11, $6
	addiu	$12, $zero, 0
$BB1_6:                                 # %idx_ok_17.i.i.6.i
                                        #   Parent Loop BB1_5 Depth=1
                                        # =>  This Inner Loop Header: Depth=2
	lwc1	$f1, 68($11)
	lwc1	$f2, 192($11)
	lwc1	$f3, -64($11)
	lwc1	$f4, -188($11)
	lwc1	$f6, 196($11)
	lwc1	$f7, -60($11)
	lwc1	$f8, 64($11)
	lwc1	$f9, -192($11)
	sub.s	$f5, $f3, $f2
	sub.s	$f10, $f7, $f6
	sub.s	$f11, $f9, $f8
	sub.s	$f12, $f4, $f1
	lwc1	$f15, 132($11)
	lwc1	$f16, 128($11)
	sub.s	$f13, $f11, $f10
	add.s	$f14, $f12, $f5
	add.s	$f10, $f11, $f10
	sub.s	$f5, $f12, $f5
	lwc1	$f17, -128($11)
	lwc1	$f18, 0($11)
	lwc1	$f19, -256($11)
	lwc1	$f11, -124($11)
	lwc1	$f12, 4($11)
	lwc1	$f20, -252($11)
	add.s	$f23, $f11, $f15
	add.s	$f2, $f3, $f2
	add.s	$f3, $f17, $f16
	add.s	$f6, $f7, $f6
	sub.s	$f7, $f5, $f10
	add.s	$f5, $f5, $f10
	sub.s	$f10, $f11, $f15
	sub.s	$f11, $f20, $f12
	add.s	$f12, $f20, $f12
	add.s	$f8, $f9, $f8
	add.s	$f1, $f4, $f1
	add.s	$f4, $f19, $f18
	sub.s	$f21, $f14, $f13
	add.s	$f13, $f14, $f13
	sub.s	$f14, $f19, $f18
	sub.s	$f22, $f17, $f16
	sub.s	$f15, $f1, $f6
	sub.s	$f16, $f4, $f3
	sub.s	$f17, $f8, $f2
	sub.s	$f18, $f12, $f23
	add.s	$f8, $f8, $f2
	add.s	$f20, $f4, $f3
	add.s	$f1, $f1, $f6
	add.s	$f6, $f12, $f23
	mul.s	$f2, $f5, $f0
	mul.s	$f3, $f7, $f0
	add.s	$f4, $f14, $f10
	sub.s	$f5, $f11, $f22
	mul.s	$f9, $f13, $f0
	mul.s	$f13, $f21, $f0
	add.s	$f19, $f11, $f22
	sub.s	$f12, $f14, $f10
	sub.s	$f10, $f6, $f1
	sub.s	$f11, $f20, $f8
	sub.s	$f21, $f18, $f17
	add.s	$f22, $f16, $f15
	add.s	$f8, $f20, $f8
	add.s	$f6, $f6, $f1
	add.s	$f17, $f18, $f17
	sub.s	$f15, $f16, $f15
	addu	$1, $8, $12
	lwc1	$f24, 12($1)
	lwc1	$f25, 28($1)
	sub.s	$f20, $f5, $f3
	sub.s	$f1, $f4, $f2
	lwc1	$f16, 8($1)
	lwc1	$f18, 24($1)
	lwc1	$f26, 40($1)
	lwc1	$f27, 44($1)
	sub.s	$f7, $f12, $f13
	add.s	$f14, $f19, $f9
	lwc1	$f23, 52($1)
	lwc1	$f28, 32($1)
	add.s	$f12, $f12, $f13
	mul.s	$f13, $f11, $f25
	mul.s	$f25, $f10, $f25
	sub.s	$f9, $f19, $f9
	lwc1	$f19, 36($1)
	swc1	$f6, -252($11)
	mul.s	$f6, $f22, $f24
	swc1	$f8, -256($11)
	mul.s	$f8, $f15, $f27
	mul.s	$f27, $f17, $f27
	mul.s	$f17, $f17, $f26
	mul.s	$f15, $f15, $f26
	mul.s	$f10, $f10, $f18
	mul.s	$f22, $f22, $f16
	mul.s	$f11, $f11, $f18
	mul.s	$f16, $f21, $f16
	mul.s	$f24, $f21, $f24
	lwc1	$f18, 48($1)
	mul.s	$f21, $f1, $f19
	add.s	$f2, $f4, $f2
	mul.s	$f4, $f20, $f19
	mul.s	$f1, $f1, $f28
	mul.s	$f26, $f7, $f23
	mul.s	$f23, $f14, $f23
	mul.s	$f14, $f14, $f18
	mul.s	$f7, $f7, $f18
	mul.s	$f18, $f20, $f28
	add.s	$f3, $f5, $f3
	sub.s	$f6, $f16, $f6
	add.s	$f11, $f11, $f25
	lwc1	$f16, 20($1)
	sub.s	$f10, $f10, $f13
	lwc1	$f13, 16($1)
	add.s	$f15, $f15, $f27
	sub.s	$f8, $f17, $f8
	addu	$13, $2, $12
	mul.s	$f19, $f12, $f16
	mul.s	$f16, $f9, $f16
	mul.s	$f12, $f12, $f13
	mul.s	$f9, $f9, $f13
	lwc1	$f13, 0($13)
	add.s	$f1, $f1, $f4
	lwc1	$f4, 4($1)
	sub.s	$f5, $f18, $f21
	add.s	$f7, $f7, $f23
	sub.s	$f14, $f14, $f26
	add.s	$f18, $f22, $f24
	swc1	$f8, 132($11)
	swc1	$f15, 128($11)
	swc1	$f10, 4($11)
	swc1	$f11, 0($11)
	swc1	$f6, -124($11)
	mul.s	$f6, $f4, $f2
	mul.s	$f4, $f4, $f3
	mul.s	$f3, $f13, $f3
	mul.s	$f2, $f13, $f2
	add.s	$f12, $f12, $f16
	sub.s	$f9, $f9, $f19
	swc1	$f18, -128($11)
	swc1	$f14, 196($11)
	swc1	$f7, 192($11)
	swc1	$f5, 68($11)
	swc1	$f1, 64($11)
	sub.s	$f1, $f3, $f6
	add.s	$f2, $f2, $f4
	addiu	$1, $12, 56
	swc1	$f9, -60($11)
	swc1	$f12, -64($11)
	swc1	$f1, -188($11)
	swc1	$f2, -192($11)
	addiu	$11, $11, 8
	bne	$1, $9, $BB1_6
	move	$12, $1
# %bb.7:                                # %"blood$vorbis_vorbis.middle$5fc0c47d2126b9b105f964b73f4c1563.exit.i"
                                        #   in Loop: Header=BB1_5 Depth=1
	addiu	$7, $7, 1
	bne	$7, $10, $BB1_5
	addiu	$6, $6, 512
# %bb.8:                                # %bb_8.i.preheader
	lui	$1, %hi($CPI1_0)
	lwc1	$f27, %lo($CPI1_0)($1)
	addiu	$2, $3, 32
	addiu	$3, $4, 2556
	addiu	$4, $4, 2048
	addiu	$5, $5, 32
	addiu	$6, $zero, 0
	addiu	$7, $zero, -64
	addiu	$8, $zero, 8
$BB1_9:                                 # %bb_8.i
                                        # =>This Loop Header: Depth=1
                                        #     Child Loop BB1_10 Depth 2
	move	$10, $2
	move	$11, $4
	move	$9, $5
	addiu	$12, $zero, 0
$BB1_10:                                # %idx_ok_33.i.3.i
                                        #   Parent Loop BB1_9 Depth=1
                                        # =>  This Inner Loop Header: Depth=2
	lwc1	$f1, 12($9)
	lwc1	$f2, -20($9)
	lwc1	$f3, 28($9)
	lwc1	$f4, -4($9)
	lwc1	$f0, 4($9)
	lwc1	$f6, -28($9)
	lwc1	$f7, 20($9)
	lwc1	$f8, -12($9)
	lwc1	$f9, 8($9)
	lwc1	$f10, 24($9)
	lwc1	$f11, -8($9)
	lwc1	$f12, -24($9)
	lwc1	$f20, 16($9)
	lwc1	$f21, -16($9)
	lwc1	$f22, 0($9)
	lwc1	$f23, -32($9)
	add.s	$f14, $f11, $f10
	add.s	$f15, $f12, $f9
	add.s	$f16, $f8, $f7
	add.s	$f17, $f6, $f0
	add.s	$f18, $f4, $f3
	sub.s	$f3, $f4, $f3
	sub.s	$f4, $f12, $f9
	add.s	$f19, $f2, $f1
	sub.s	$f11, $f11, $f10
	sub.s	$f1, $f2, $f1
	add.s	$f24, $f21, $f20
	add.s	$f25, $f23, $f22
	add.s	$f2, $f4, $f3
	sub.s	$f26, $f1, $f11
	add.s	$f9, $f19, $f18
	add.s	$f10, $f15, $f14
	add.s	$f13, $f25, $f24
	add.s	$f12, $f17, $f16
	sub.s	$f3, $f4, $f3
	add.s	$f1, $f1, $f11
	add.s	$f4, $f13, $f10
	add.s	$f11, $f12, $f9
	sub.s	$f22, $f23, $f22
	add.s	$f28, $f26, $f2
	sub.s	$f26, $f26, $f2
	sub.s	$f8, $f8, $f7
	sub.s	$f20, $f21, $f20
	sub.s	$f0, $f6, $f0
	sub.s	$f23, $f1, $f3
	add.s	$f5, $f1, $f3
	lwc1	$f1, -32($10)
	lwc1	$f2, -28($10)
	mul.s	$f29, $f1, $f11
	mul.s	$f30, $f2, $f4
	mul.s	$f31, $f2, $f11
	mul.s	$f21, $f1, $f4
	sub.s	$f3, $f15, $f14
	sub.s	$f2, $f17, $f16
	mul.s	$f11, $f26, $f27
	mul.s	$f14, $f28, $f27
	sub.s	$f15, $f0, $f20
	add.s	$f16, $f22, $f8
	sub.s	$f1, $f22, $f8
	add.s	$f8, $f0, $f20
	add.s	$f0, $f21, $f31
	add.s	$f21, $f15, $f11
	add.s	$f22, $f16, $f14
	sub.s	$f6, $f19, $f18
	lwc1	$f18, -20($10)
	lwc1	$f19, -24($10)
	sub.s	$f7, $f25, $f24
	sub.s	$f17, $f30, $f29
	neg.s	$f0, $f0
	mul.s	$f24, $f19, $f21
	mul.s	$f25, $f22, $f18
	swc1	$f17, -2048($11)
	swc1	$f0, 0($11)
	mul.s	$f17, $f21, $f18
	sub.s	$f0, $f25, $f24
	mul.s	$f18, $f19, $f22
	sub.s	$f20, $f2, $f3
	lwc1	$f19, -16($10)
	swc1	$f0, -1536($11)
	add.s	$f0, $f7, $f6
	add.s	$f17, $f18, $f17
	lwc1	$f18, -12($10)
	mul.s	$f21, $f20, $f19
	mul.s	$f22, $f0, $f18
	mul.s	$f4, $f5, $f27
	mul.s	$f5, $f23, $f27
	sub.s	$f9, $f12, $f9
	neg.s	$f12, $f17
	sub.s	$f10, $f13, $f10
	sub.s	$f13, $f22, $f21
	add.s	$f23, $f1, $f5
	sub.s	$f26, $f8, $f4
	mul.s	$f0, $f0, $f19
	mul.s	$f17, $f20, $f18
	swc1	$f12, 512($11)
	lwc1	$f12, -8($10)
	swc1	$f13, -1024($11)
	lwc1	$f13, -4($10)
	add.s	$f0, $f0, $f17
	mul.s	$f17, $f26, $f12
	mul.s	$f18, $f23, $f13
	mul.s	$f12, $f23, $f12
	mul.s	$f13, $f26, $f13
	sub.s	$f14, $f16, $f14
	neg.s	$f0, $f0
	sub.s	$f16, $f18, $f17
	add.s	$f12, $f12, $f13
	sub.s	$f11, $f15, $f11
	swc1	$f0, 1024($11)
	swc1	$f16, -512($11)
	neg.s	$f0, $f12
	lwc1	$f12, 4($10)
	lwc1	$f13, 0($10)
	mul.s	$f15, $f9, $f12
	mul.s	$f16, $f10, $f13
	mul.s	$f10, $f10, $f12
	mul.s	$f9, $f9, $f13
	swc1	$f0, 1536($11)
	lwc1	$f12, 8($10)
	add.s	$f0, $f16, $f15
	sub.s	$f9, $f9, $f10
	lwc1	$f10, 12($10)
	addu	$1, $3, $12
	mul.s	$f13, $f11, $f10
	mul.s	$f10, $f14, $f10
	mul.s	$f11, $f11, $f12
	mul.s	$f12, $f14, $f12
	swc1	$f9, 1536($1)
	swc1	$f0, -512($1)
	sub.s	$f0, $f11, $f10
	add.s	$f9, $f12, $f13
	add.s	$f2, $f2, $f3
	sub.s	$f3, $f7, $f6
	add.s	$f4, $f8, $f4
	sub.s	$f1, $f1, $f5
	lwc1	$f10, 16($10)
	lwc1	$f11, 20($10)
	swc1	$f0, 1024($1)
	swc1	$f9, -1024($1)
	lwc1	$f0, 24($10)
	lwc1	$f9, 28($10)
	mul.s	$f5, $f2, $f11
	mul.s	$f6, $f3, $f10
	mul.s	$f3, $f3, $f11
	mul.s	$f2, $f2, $f10
	mul.s	$f7, $f1, $f9
	mul.s	$f8, $f4, $f0
	mul.s	$f4, $f4, $f9
	mul.s	$f0, $f1, $f0
	sub.s	$f1, $f2, $f3
	add.s	$f2, $f6, $f5
	sub.s	$f3, $f8, $f7
	add.s	$f0, $f0, $f4
	addiu	$13, $12, -8
	addiu	$10, $10, 64
	addiu	$11, $11, 8
	addiu	$9, $9, 512
	move	$12, $13
	swc1	$f1, 512($1)
	swc1	$f2, -1536($1)
	swc1	$f3, 0($1)
	bne	$13, $7, $BB1_10
	swc1	$f0, -2048($1)
# %bb.11:                               # %bb_7.loopexit.i
                                        #   in Loop: Header=BB1_9 Depth=1
	addiu	$2, $2, 512
	addiu	$3, $3, -64
	addiu	$4, $4, 64
	addiu	$6, $6, 1
	bne	$6, $8, $BB1_9
	addiu	$5, $5, 64
# %bb.12:                               # %"blood$vorbis_vorbis.back_long$b0736a3f89a0d1673f4506696e97c8c7.exit"
	lui	$2, %hi(__blood_rt_tls.0)
	addiu	$4, $2, %lo(__blood_rt_tls.0)
	lw	$1, %lo(__blood_rt_tls.0)($2)
	lw	$3, 8($sp)
	lw	$6, 4($4)
	lw	$5, 12($sp)
	xor	$1, $1, $3
	xor	$6, $6, $5
	or	$1, $1, $6
	beqz	$1, $BB1_14
	nop
# %bb.13:                               # %cs_rs_st_n
	sw	$3, %lo(__blood_rt_tls.0)($2)
	sw	$5, 4($4)
$BB1_14:                                # %cs_rs_done_n
	lw	$16, 20($sp)                    # 4-byte Folded Reload
	lwc1	$f20, 24($sp)                   # 4-byte Folded Reload
	lwc1	$f21, 28($sp)                   # 4-byte Folded Reload
	lwc1	$f22, 32($sp)                   # 4-byte Folded Reload
	lwc1	$f23, 36($sp)                   # 4-byte Folded Reload
	lwc1	$f24, 40($sp)                   # 4-byte Folded Reload
	lwc1	$f25, 44($sp)                   # 4-byte Folded Reload
	lwc1	$f26, 48($sp)                   # 4-byte Folded Reload
	lwc1	$f27, 52($sp)                   # 4-byte Folded Reload
	lwc1	$f28, 56($sp)                   # 4-byte Folded Reload
	lwc1	$f29, 60($sp)                   # 4-byte Folded Reload
	lwc1	$f30, 64($sp)                   # 4-byte Folded Reload
	lwc1	$f31, 68($sp)                   # 4-byte Folded Reload
	jr	$ra
	addiu	$sp, $sp, 72
	.set	at
	.set	macro
	.set	reorder
	.end	bl_back_long
$func_end1:
	.size	bl_back_long, ($func_end1)-bl_back_long
                                        # -- End function
	.section	.rodata.cst4,"aM",@progbits,4
	.p2align	2, 0x0                          # -- Begin function bl_back_short
$CPI2_0:
	.4byte	0x3f3504f3                      # float 0.707106769
	.section	.text.bl_back_short,"ax",@progbits
	.globl	bl_back_short
	.p2align	2
	.type	bl_back_short,@function
	.set	nomicromips
	.set	nomips16
	.ent	bl_back_short
bl_back_short:                          # @bl_back_short
	.frame	$sp,64,$ra
	.mask 	0x00000000,0
	.fmask	0xfff00000,-4
	.set	noreorder
	.set	nomacro
	.set	noat
# %bb.0:                                # %entry
	addiu	$sp, $sp, -64
	swc1	$f31, 60($sp)                   # 4-byte Folded Spill
	swc1	$f30, 56($sp)                   # 4-byte Folded Spill
	swc1	$f29, 52($sp)                   # 4-byte Folded Spill
	swc1	$f28, 48($sp)                   # 4-byte Folded Spill
	swc1	$f27, 44($sp)                   # 4-byte Folded Spill
	swc1	$f26, 40($sp)                   # 4-byte Folded Spill
	swc1	$f25, 36($sp)                   # 4-byte Folded Spill
	swc1	$f24, 32($sp)                   # 4-byte Folded Spill
	swc1	$f23, 28($sp)                   # 4-byte Folded Spill
	swc1	$f22, 24($sp)                   # 4-byte Folded Spill
	swc1	$f21, 20($sp)                   # 4-byte Folded Spill
	swc1	$f20, 16($sp)                   # 4-byte Folded Spill
	lui	$6, %hi(__blood_rt_tls.0)
	addiu	$7, $6, %lo(__blood_rt_tls.0)
	lw	$1, 4($7)
	lw	$2, %lo(__blood_rt_tls.0)($6)
	lui	$3, %hi(qconst_val_0109ef3d49e0793a68653b7163ac1379)
	sw	$2, 8($sp)
	sw	$1, 12($sp)
	or	$1, $2, $1
	lui	$2, %hi(qconst_val_721f1a510e58fc84ad411140de49cd6a)
	addiu	$3, $3, %lo(qconst_val_0109ef3d49e0793a68653b7163ac1379)
	addiu	$2, $2, %lo(qconst_val_721f1a510e58fc84ad411140de49cd6a)
	#APP
	#NO_APP
	beqz	$1, $BB2_2
	nop
# %bb.1:                                # %cs_sv_clr
	sw	$zero, %lo(__blood_rt_tls.0)($6)
	sw	$zero, 4($7)
$BB2_2:                                 # %cs_sv_done
	lui	$1, %hi($CPI2_0)
	lwc1	$f0, %lo($CPI2_0)($1)
	addiu	$6, $2, 32
	addiu	$7, $5, 256
	addiu	$8, $4, 256
	addiu	$9, $3, 28
	addiu	$11, $zero, 112
	addiu	$10, $zero, 128
	#APP
	#NO_APP
	swc1	$f0, 0($sp)                     # 4-byte Folded Spill
$BB2_3:                                 # %idx_ok_0.i.i.6.i
                                        # =>This Inner Loop Header: Depth=1
	addiu	$1, $11, -64
	addiu	$13, $11, -80
	xori	$1, $1, 127
	xori	$13, $13, 127
	sll	$1, $1, 2
	xori	$24, $11, 127
	sll	$13, $13, 2
	sll	$24, $24, 2
	addu	$1, $4, $1
	addiu	$25, $11, -112
	addiu	$12, $11, -16
	addu	$24, $4, $24
	addu	$13, $4, $13
	lwc1	$f7, 0($1)
	xori	$1, $25, 127
	addiu	$14, $11, -32
	xori	$12, $12, 127
	addiu	$15, $11, -48
	lwc1	$f5, 28($6)
	lwc1	$f6, 192($8)
	lwc1	$f8, 0($24)
	lwc1	$f9, -8($6)
	lwc1	$f10, -4($6)
	lwc1	$f12, -64($8)
	lwc1	$f13, 24($6)
	lwc1	$f14, -12($6)
	lwc1	$f16, 0($13)
	lwc1	$f17, -16($6)
	sll	$1, $1, 2
	lwc1	$f18, -128($8)
	xori	$15, $15, 127
	sll	$12, $12, 2
	xori	$14, $14, 127
	addu	$1, $4, $1
	addu	$12, $4, $12
	sll	$15, $15, 2
	sll	$14, $14, 2
	mul.s	$f15, $f6, $f5
	mul.s	$f19, $f8, $f13
	mul.s	$f20, $f12, $f10
	mul.s	$f21, $f7, $f9
	mul.s	$f25, $f18, $f14
	mul.s	$f29, $f16, $f17
	mul.s	$f12, $f12, $f9
	mul.s	$f10, $f7, $f10
	mul.s	$f16, $f16, $f14
	lwc1	$f14, 0($1)
	addiu	$1, $11, -96
	addu	$15, $4, $15
	lwc1	$f3, 0($12)
	addu	$12, $4, $14
	xori	$1, $1, 127
	lwc1	$f11, 8($6)
	lwc1	$f22, 0($6)
	lwc1	$f23, 0($8)
	lwc1	$f24, 64($8)
	lwc1	$f27, 0($12)
	lwc1	$f28, 12($6)
	mul.s	$f7, $f6, $f13
	lwc1	$f13, 0($15)
	lwc1	$f0, 4($6)
	sll	$1, $1, 2
	addu	$1, $4, $1
	mul.s	$f26, $f8, $f5
	sub.s	$f5, $f19, $f15
	mul.s	$f15, $f24, $f11
	sub.s	$f6, $f21, $f20
	mul.s	$f19, $f23, $f22
	mul.s	$f17, $f18, $f17
	mul.s	$f18, $f27, $f28
	add.s	$f10, $f12, $f10
	mul.s	$f21, $f13, $f0
	mul.s	$f12, $f24, $f28
	lwc1	$f24, -24($6)
	lwc1	$f28, -192($8)
	sub.s	$f25, $f29, $f25
	mul.s	$f0, $f23, $f0
	lwc1	$f23, 0($1)
	lwc1	$f29, -20($6)
	mul.s	$f22, $f13, $f22
	mul.s	$f13, $f28, $f24
	mul.s	$f11, $f27, $f11
	mul.s	$f27, $f23, $f29
	mul.s	$f28, $f28, $f29
	mul.s	$f23, $f23, $f24
	add.s	$f7, $f7, $f26
	add.s	$f15, $f15, $f18
	add.s	$f18, $f13, $f27
	sub.s	$f24, $f11, $f12
	sub.s	$f23, $f23, $f28
	sub.s	$f27, $f6, $f5
	sub.s	$f28, $f18, $f15
	sub.s	$f12, $f10, $f7
	sub.s	$f13, $f23, $f24
	lwc1	$f1, 16($6)
	lwc1	$f2, 20($6)
	lwc1	$f4, 128($8)
	mul.s	$f31, $f3, $f1
	mul.s	$f30, $f4, $f2
	mul.s	$f1, $f4, $f1
	mul.s	$f2, $f3, $f2
	sub.s	$f3, $f28, $f27
	add.s	$f4, $f13, $f12
	sub.s	$f26, $f31, $f30
	add.s	$f16, $f17, $f16
	add.s	$f17, $f19, $f21
	sub.s	$f19, $f4, $f3
	lwc1	$f8, -28($6)
	lwc1	$f9, -32($6)
	lwc1	$f20, -256($8)
	add.s	$f31, $f1, $f2
	lwc1	$f1, 0($sp)                     # 4-byte Folded Reload
	mul.s	$f29, $f20, $f9
	mul.s	$f30, $f14, $f8
	mul.s	$f2, $f19, $f1
	sub.s	$f19, $f25, $f26
	add.s	$f23, $f23, $f24
	add.s	$f24, $f25, $f26
	mul.s	$f20, $f20, $f8
	mul.s	$f25, $f14, $f9
	sub.s	$f0, $f22, $f0
	add.s	$f22, $f29, $f30
	lwc1	$f29, 8($9)
	sub.s	$f20, $f25, $f20
	swc1	$f29, 4($sp)                    # 4-byte Folded Spill
	add.s	$f6, $f6, $f5
	sub.s	$f29, $f22, $f17
	add.s	$f17, $f22, $f17
	add.s	$f7, $f10, $f7
	add.s	$f10, $f18, $f15
	add.s	$f15, $f16, $f31
	add.s	$f18, $f20, $f0
	sub.s	$f0, $f20, $f0
	sub.s	$f22, $f10, $f7
	add.s	$f7, $f10, $f7
	sub.s	$f10, $f18, $f24
	add.s	$f20, $f17, $f15
	add.s	$f18, $f18, $f24
	add.s	$f24, $f23, $f6
	sub.s	$f6, $f23, $f6
	sub.s	$f15, $f17, $f15
	add.s	$f21, $f4, $f3
	sub.s	$f16, $f16, $f31
	add.s	$f27, $f28, $f27
	add.s	$f28, $f15, $f6
	add.s	$f30, $f18, $f24
	sub.s	$f18, $f18, $f24
	add.s	$f24, $f20, $f7
	sub.s	$f20, $f20, $f7
	sub.s	$f7, $f13, $f12
	sub.s	$f12, $f10, $f22
	lwc1	$f26, -16($9)
	mul.s	$f21, $f21, $f1
	add.s	$f25, $f0, $f16
	sub.s	$f17, $f29, $f19
	sub.s	$f15, $f15, $f6
	add.s	$f10, $f10, $f22
	add.s	$f6, $f29, $f19
	mul.s	$f13, $f28, $f26
	mul.s	$f19, $f12, $f26
	add.s	$f22, $f7, $f27
	sub.s	$f26, $f7, $f27
	lwc1	$f8, 12($9)
	lwc1	$f9, 16($9)
	lwc1	$f14, 0($9)
	lwc1	$f4, -4($9)
	lwc1	$f11, 24($9)
	lwc1	$f3, 20($9)
	lwc1	$f5, -20($9)
	add.s	$f23, $f25, $f21
	sub.s	$f31, $f17, $f2
	mul.s	$f7, $f22, $f1
	lwc1	$f22, 4($9)
	swc1	$f30, -252($7)
	mul.s	$f27, $f20, $f14
	mul.s	$f14, $f18, $f14
	swc1	$f24, -256($7)
	mul.s	$f24, $f15, $f9
	mul.s	$f9, $f10, $f9
	mul.s	$f10, $f10, $f8
	mul.s	$f8, $f15, $f8
	mul.s	$f15, $f26, $f1
	sub.s	$f0, $f0, $f16
	mul.s	$f16, $f18, $f4
	mul.s	$f4, $f20, $f4
	sub.s	$f21, $f25, $f21
	mul.s	$f12, $f12, $f5
	add.s	$f1, $f17, $f2
	mul.s	$f25, $f31, $f11
	sub.s	$f18, $f6, $f7
	sub.s	$f20, $f0, $f15
	mul.s	$f5, $f28, $f5
	mul.s	$f29, $f31, $f3
	mul.s	$f3, $f23, $f3
	add.s	$f4, $f4, $f14
	lwc1	$f14, -8($9)
	add.s	$f8, $f8, $f9
	lwc1	$f9, -12($9)
	lwc1	$f30, 4($sp)                    # 4-byte Folded Reload
	sub.s	$f12, $f12, $f13
	sub.s	$f13, $f16, $f27
	mul.s	$f16, $f1, $f14
	mul.s	$f14, $f21, $f14
	mul.s	$f1, $f1, $f9
	mul.s	$f11, $f23, $f11
	mul.s	$f26, $f18, $f30
	mul.s	$f28, $f20, $f22
	sub.s	$f3, $f3, $f25
	add.s	$f5, $f5, $f19
	mul.s	$f2, $f20, $f30
	mul.s	$f18, $f18, $f22
	sub.s	$f10, $f10, $f24
	add.s	$f6, $f6, $f7
	add.s	$f0, $f0, $f15
	add.s	$f1, $f1, $f14
	lwc1	$f14, -24($9)
	lwc1	$f7, 0($3)
	sub.s	$f17, $f28, $f26
	add.s	$f11, $f29, $f11
	mul.s	$f9, $f21, $f9
	add.s	$f2, $f18, $f2
	swc1	$f10, 132($7)
	swc1	$f8, 128($7)
	swc1	$f13, 4($7)
	swc1	$f4, 0($7)
	swc1	$f12, -124($7)
	swc1	$f5, -128($7)
	swc1	$f3, 196($7)
	mul.s	$f3, $f14, $f6
	mul.s	$f4, $f14, $f0
	mul.s	$f0, $f7, $f0
	mul.s	$f5, $f7, $f6
	sub.s	$f9, $f9, $f16
	swc1	$f11, 192($7)
	swc1	$f17, 68($7)
	swc1	$f2, 64($7)
	sub.s	$f0, $f0, $f3
	add.s	$f2, $f5, $f4
	addiu	$1, $11, 2
	swc1	$f9, -60($7)
	swc1	$f1, -64($7)
	swc1	$f0, -188($7)
	swc1	$f2, -192($7)
	addiu	$3, $3, 56
	addiu	$6, $6, 64
	addiu	$7, $7, 8
	addiu	$8, $8, 8
	addiu	$9, $9, 56
	bne	$1, $10, $BB2_3
	move	$11, $1
# %bb.4:                                # %idx_ok_33.i.3.i.preheader
	lui	$1, %hi($CPI2_0)
	lwc1	$f0, %lo($CPI2_0)($1)
	addiu	$6, $4, 316
	addiu	$7, $4, 256
	addiu	$3, $5, 60
	addiu	$4, $zero, 0
	addiu	$5, $zero, 512
$BB2_5:                                 # %idx_ok_33.i.3.i
                                        # =>This Inner Loop Header: Depth=1
	addu	$1, $3, $4
	lwc1	$f10, -28($1)
	lwc1	$f11, -60($1)
	lwc1	$f2, -12($1)
	lwc1	$f7, -44($1)
	lwc1	$f12, -16($1)
	lwc1	$f13, -48($1)
	lwc1	$f14, 0($1)
	lwc1	$f15, -32($1)
	lwc1	$f9, -24($1)
	lwc1	$f16, -8($1)
	lwc1	$f17, -40($1)
	lwc1	$f18, -56($1)
	lwc1	$f21, -4($1)
	lwc1	$f22, -36($1)
	lwc1	$f23, -20($1)
	lwc1	$f24, -52($1)
	add.s	$f19, $f17, $f16
	add.s	$f20, $f15, $f14
	add.s	$f6, $f7, $f2
	add.s	$f25, $f22, $f21
	add.s	$f26, $f24, $f23
	add.s	$f8, $f11, $f10
	add.s	$f27, $f13, $f12
	add.s	$f28, $f18, $f9
	sub.s	$f21, $f22, $f21
	sub.s	$f12, $f13, $f12
	sub.s	$f13, $f15, $f14
	sub.s	$f14, $f24, $f23
	add.s	$f4, $f26, $f25
	add.s	$f5, $f8, $f6
	add.s	$f1, $f27, $f20
	add.s	$f3, $f28, $f19
	sub.s	$f23, $f14, $f13
	add.s	$f24, $f12, $f21
	add.s	$f13, $f14, $f13
	sub.s	$f12, $f12, $f21
	add.s	$f15, $f3, $f1
	add.s	$f22, $f5, $f4
	sub.s	$f16, $f17, $f16
	sub.s	$f17, $f11, $f10
	sub.s	$f11, $f27, $f20
	sub.s	$f20, $f12, $f13
	sub.s	$f21, $f7, $f2
	sub.s	$f18, $f18, $f9
	add.s	$f2, $f12, $f13
	addu	$1, $2, $4
	lwc1	$f29, 0($1)
	lwc1	$f30, 4($1)
	sub.s	$f25, $f26, $f25
	sub.s	$f19, $f28, $f19
	sub.s	$f26, $f24, $f23
	mul.s	$f28, $f30, $f22
	mul.s	$f30, $f30, $f15
	mul.s	$f22, $f29, $f22
	add.s	$f14, $f24, $f23
	mul.s	$f12, $f20, $f0
	sub.s	$f13, $f18, $f21
	mul.s	$f20, $f2, $f0
	add.s	$f23, $f17, $f16
	sub.s	$f9, $f17, $f16
	add.s	$f16, $f22, $f30
	add.s	$f17, $f13, $f12
	add.s	$f22, $f23, $f20
	mul.s	$f7, $f26, $f0
	lwc1	$f24, 12($1)
	lwc1	$f26, 8($1)
	mul.s	$f15, $f29, $f15
	mul.s	$f27, $f17, $f24
	mul.s	$f29, $f26, $f22
	sub.s	$f10, $f19, $f25
	sub.s	$f15, $f28, $f15
	add.s	$f2, $f19, $f25
	neg.s	$f16, $f16
	add.s	$f19, $f29, $f27
	swc1	$f15, -256($7)
	sub.s	$f6, $f8, $f6
	lwc1	$f15, 16($1)
	swc1	$f16, 0($7)
	neg.s	$f16, $f19
	mul.s	$f17, $f26, $f17
	mul.s	$f19, $f22, $f24
	add.s	$f24, $f6, $f11
	mul.s	$f14, $f14, $f0
	add.s	$f18, $f18, $f21
	sub.s	$f17, $f19, $f17
	lwc1	$f8, 20($1)
	mul.s	$f22, $f10, $f15
	sub.s	$f12, $f13, $f12
	mul.s	$f13, $f24, $f8
	mul.s	$f15, $f24, $f15
	mul.s	$f8, $f10, $f8
	swc1	$f16, 64($7)
	swc1	$f17, -192($7)
	add.s	$f17, $f9, $f7
	sub.s	$f19, $f18, $f14
	sub.s	$f4, $f5, $f4
	lwc1	$f5, 28($1)
	lwc1	$f16, 24($1)
	add.s	$f8, $f15, $f8
	sub.s	$f6, $f6, $f11
	sub.s	$f10, $f13, $f22
	add.s	$f11, $f18, $f14
	mul.s	$f13, $f19, $f16
	mul.s	$f14, $f17, $f5
	mul.s	$f5, $f19, $f5
	mul.s	$f15, $f17, $f16
	neg.s	$f8, $f8
	swc1	$f10, -128($7)
	sub.s	$f10, $f14, $f13
	add.s	$f5, $f15, $f5
	sub.s	$f1, $f3, $f1
	swc1	$f8, 128($7)
	lwc1	$f8, 32($1)
	swc1	$f10, -64($7)
	lwc1	$f10, 36($1)
	neg.s	$f5, $f5
	mul.s	$f13, $f4, $f8
	mul.s	$f14, $f1, $f10
	mul.s	$f1, $f1, $f8
	mul.s	$f4, $f4, $f10
	sub.s	$f3, $f23, $f20
	swc1	$f5, 192($7)
	lwc1	$f8, 40($1)
	sub.s	$f1, $f1, $f4
	lwc1	$f4, 44($1)
	sub.s	$f7, $f9, $f7
	mul.s	$f9, $f12, $f4
	mul.s	$f4, $f3, $f4
	mul.s	$f10, $f12, $f8
	mul.s	$f3, $f3, $f8
	add.s	$f5, $f13, $f14
	swc1	$f1, 192($6)
	sub.s	$f1, $f10, $f4
	add.s	$f3, $f3, $f9
	swc1	$f5, -64($6)
	lwc1	$f4, 48($1)
	lwc1	$f5, 52($1)
	swc1	$f1, 128($6)
	swc1	$f3, -128($6)
	mul.s	$f1, $f2, $f5
	mul.s	$f3, $f6, $f4
	mul.s	$f5, $f6, $f5
	mul.s	$f2, $f2, $f4
	lwc1	$f4, 60($1)
	lwc1	$f6, 56($1)
	mul.s	$f8, $f7, $f4
	mul.s	$f9, $f11, $f6
	mul.s	$f4, $f11, $f4
	mul.s	$f6, $f7, $f6
	sub.s	$f2, $f2, $f5
	add.s	$f1, $f3, $f1
	sub.s	$f3, $f9, $f8
	add.s	$f4, $f6, $f4
	swc1	$f2, 64($6)
	swc1	$f1, -192($6)
	swc1	$f3, 0($6)
	swc1	$f4, -256($6)
	addiu	$6, $6, -8
	addiu	$4, $4, 64
	bne	$4, $5, $BB2_5
	addiu	$7, $7, 8
# %bb.6:                                # %"blood$vorbis_vorbis.back_short$77cb2367c21b9e4db941f001aa4055c7.exit"
	lui	$2, %hi(__blood_rt_tls.0)
	addiu	$4, $2, %lo(__blood_rt_tls.0)
	lw	$1, %lo(__blood_rt_tls.0)($2)
	lw	$3, 8($sp)
	lw	$6, 4($4)
	lw	$5, 12($sp)
	xor	$1, $1, $3
	xor	$6, $6, $5
	or	$1, $1, $6
	beqz	$1, $BB2_8
	nop
# %bb.7:                                # %cs_rs_st_n
	sw	$3, %lo(__blood_rt_tls.0)($2)
	sw	$5, 4($4)
$BB2_8:                                 # %cs_rs_done_n
	lwc1	$f20, 16($sp)                   # 4-byte Folded Reload
	lwc1	$f21, 20($sp)                   # 4-byte Folded Reload
	lwc1	$f22, 24($sp)                   # 4-byte Folded Reload
	lwc1	$f23, 28($sp)                   # 4-byte Folded Reload
	lwc1	$f24, 32($sp)                   # 4-byte Folded Reload
	lwc1	$f25, 36($sp)                   # 4-byte Folded Reload
	lwc1	$f26, 40($sp)                   # 4-byte Folded Reload
	lwc1	$f27, 44($sp)                   # 4-byte Folded Reload
	lwc1	$f28, 48($sp)                   # 4-byte Folded Reload
	lwc1	$f29, 52($sp)                   # 4-byte Folded Reload
	lwc1	$f30, 56($sp)                   # 4-byte Folded Reload
	lwc1	$f31, 60($sp)                   # 4-byte Folded Reload
	jr	$ra
	addiu	$sp, $sp, 64
	.set	at
	.set	macro
	.set	reorder
	.end	bl_back_short
$func_end2:
	.size	bl_back_short, ($func_end2)-bl_back_short
                                        # -- End function
	.section	.text.bl_floor,"ax",@progbits
	.globl	bl_floor                        # -- Begin function bl_floor
	.p2align	2
	.type	bl_floor,@function
	.set	nomicromips
	.set	nomips16
	.ent	bl_floor
bl_floor:                               # @bl_floor
	.frame	$sp,32,$ra
	.mask 	0x003f0000,-4
	.fmask	0x00000000,0
	.set	noreorder
	.set	nomacro
	.set	noat
# %bb.0:                                # %entry
	addiu	$sp, $sp, -32
	sw	$21, 28($sp)                    # 4-byte Folded Spill
	sw	$20, 24($sp)                    # 4-byte Folded Spill
	sw	$19, 20($sp)                    # 4-byte Folded Spill
	sw	$18, 16($sp)                    # 4-byte Folded Spill
	sw	$17, 12($sp)                    # 4-byte Folded Spill
	sw	$16, 8($sp)                     # 4-byte Folded Spill
	lui	$2, %hi(__blood_rt_tls.0)
	lw	$1, %lo(__blood_rt_tls.0)($2)
	addiu	$3, $2, %lo(__blood_rt_tls.0)
	sw	$1, 0($sp)
	lw	$7, 4($3)
	or	$1, $1, $7
	beqz	$1, $BB3_2
	sw	$7, 4($sp)
# %bb.1:                                # %cs_sv_clr
	sw	$zero, %lo(__blood_rt_tls.0)($2)
	sw	$zero, 4($3)
$BB3_2:                                 # %cs_sv_done
	sltiu	$1, $6, 4097
	beqz	$1, $BB3_6
	addiu	$2, $zero, 0
# %bb.3:                                # %bb_4.i
	lw	$9, 0($4)
	beqz	$9, $BB3_6
	addiu	$7, $zero, 0
# %bb.4:                                # %bb_10.i
	addiu	$2, $zero, 1
	bne	$9, $2, $BB3_9
	sltu	$1, $7, $6
$BB3_5:                                 # %bb_21.i
	movn	$6, $7, $1
	move	$2, $6
$BB3_6:                                 # %"blood$vorbis_vorbis.floor$9410a1e91429b5dc3b99c53efb7b5019.exit"
	lw	$3, 4($sp)
	lw	$4, 0($sp)
	or	$1, $4, $3
	beqz	$1, $BB3_8
	lui	$1, %hi(__blood_rt_tls.0)
# %bb.7:                                # %cs_rs_st_n
	sw	$4, %lo(__blood_rt_tls.0)($1)
	addiu	$1, $1, %lo(__blood_rt_tls.0)
	sw	$3, 4($1)
$BB3_8:                                 # %cs_rs_done_n
	lw	$16, 8($sp)                     # 4-byte Folded Reload
	lw	$17, 12($sp)                    # 4-byte Folded Reload
	lw	$18, 16($sp)                    # 4-byte Folded Reload
	lw	$19, 20($sp)                    # 4-byte Folded Reload
	lw	$20, 24($sp)                    # 4-byte Folded Reload
	lw	$21, 28($sp)                    # 4-byte Folded Reload
	jr	$ra
	addiu	$sp, $sp, 32
$BB3_9:                                 # %bb_15.lr.ph.i
	lui	$1, %hi(qconst_val_1cbe3c6f36da1689e6f306c983ea7555)
	addiu	$3, $1, %lo(qconst_val_1cbe3c6f36da1689e6f306c983ea7555)
	addiu	$4, $4, 4
	sltiu	$1, $9, 65
	addiu	$8, $zero, 65
	movn	$8, $9, $1
	lbu	$11, 0($4)
	lui	$1, 255
	addiu	$9, $5, 8
	addiu	$7, $zero, 0
	ori	$10, $1, 65535
	#APP
	#NO_APP
	j	$BB3_11
	nop
$BB3_10:                                # %bb_20.i
                                        #   in Loop: Header=BB3_11 Depth=1
	addiu	$2, $2, 1
	beq	$2, $8, $BB3_5
	sltu	$1, $7, $6
$BB3_11:                                # %bb_15.i
                                        # =>This Loop Header: Depth=1
                                        #     Child Loop BB3_14 Depth 2
                                        #     Child Loop BB3_19 Depth 2
	sll	$1, $2, 2
	addu	$1, $4, $1
	lw	$12, 0($1)
	move	$14, $7
	srl	$7, $12, 8
	sltu	$1, $7, $6
	move	$15, $6
	movn	$15, $7, $1
	move	$13, $11
	sltu	$1, $14, $15
	beqz	$1, $BB3_10
	andi	$11, $12, 255
# %bb.12:                               # %bb_18.i
                                        #   in Loop: Header=BB3_11 Depth=1
	subu	$1, $12, $13
	sltu	$24, $11, $13
	subu	$12, $13, $12
	movn	$1, $12, $24
	sll	$1, $1, 24
	subu	$12, $7, $14
	addu	$1, $12, $1
	addiu	$1, $1, -1
	divu	$zero, $1, $12
	sll	$13, $13, 24
	subu	$17, $15, $14
	or	$16, $13, $10
	sltiu	$25, $17, 4
	movn	$13, $16, $24
	mflo	$12
	negu	$1, $12
	bnez	$25, $BB3_17
	movn	$12, $1, $24
# %bb.13:                               # %bb_21.i.lr.ph.i
                                        #   in Loop: Header=BB3_11 Depth=1
	sll	$24, $12, 1
	sll	$1, $14, 2
	addu	$25, $9, $1
	addu	$16, $24, $12
	addiu	$18, $17, -4
	sll	$17, $12, 2
$BB3_14:                                # %bb_21.i.i
                                        #   Parent Loop BB3_11 Depth=1
                                        # =>  This Inner Loop Header: Depth=2
	addiu	$14, $14, 4
	sltu	$1, $6, $14
	bnez	$1, $BB3_22
	addu	$1, $16, $13
# %bb.15:                               # %"blood$vorbis_vorbis.four$3bcd9c25b8bfa8868a9f91b7f2bc94ae.exit.i"
                                        #   in Loop: Header=BB3_14 Depth=2
	addu	$19, $12, $13
	addu	$21, $24, $13
	srl	$19, $19, 22
	srl	$1, $1, 22
	srl	$20, $13, 22
	srl	$21, $21, 22
	andi	$19, $19, 1020
	andi	$1, $1, 1020
	andi	$20, $20, 1020
	andi	$21, $21, 1020
	addu	$1, $3, $1
	addu	$20, $3, $20
	addu	$19, $3, $19
	addu	$21, $3, $21
	lwc1	$f0, 0($21)
	lwc1	$f1, 0($19)
	lwc1	$f2, 4($25)
	lwc1	$f3, -8($25)
	lwc1	$f4, 0($20)
	lwc1	$f5, 0($1)
	#APP
	.set	push
	.set	at
	.set	macro
	.set	reorder

	cvt.s.w $f3,$f3

	.set	pop
	#NO_APP
	#APP
	.set	push
	.set	at
	.set	macro
	.set	reorder

	cvt.s.w $f2,$f2

	.set	pop
	#NO_APP
	lwc1	$f6, 0($25)
	lwc1	$f7, -4($25)
	#APP
	.set	push
	.set	at
	.set	macro
	.set	reorder

	cvt.s.w $f6,$f6

	.set	pop
	#NO_APP
	#APP
	.set	push
	.set	at
	.set	macro
	.set	reorder

	cvt.s.w $f7,$f7

	.set	pop
	#NO_APP
	mul.s	$f3, $f4, $f3
	mul.s	$f2, $f5, $f2
	mul.s	$f0, $f0, $f6
	mul.s	$f1, $f1, $f7
	sltu	$1, $14, $15
	addu	$13, $13, $17
	swc1	$f3, -8($25)
	swc1	$f2, 4($25)
	swc1	$f0, 0($25)
	beqz	$1, $BB3_17
	swc1	$f1, -4($25)
# %bb.16:                               # %"blood$vorbis_vorbis.four$3bcd9c25b8bfa8868a9f91b7f2bc94ae.exit.i"
                                        #   in Loop: Header=BB3_14 Depth=2
	sltiu	$1, $18, 4
	addiu	$18, $18, -4
	beqz	$1, $BB3_14
	addiu	$25, $25, 16
$BB3_17:                                # %bb_24.i.preheader.i
                                        #   in Loop: Header=BB3_11 Depth=1
	sltu	$1, $14, $15
	beqz	$1, $BB3_10
	subu	$24, $6, $14
# %bb.18:                               # %bb_26.i.i.preheader
                                        #   in Loop: Header=BB3_11 Depth=1
	sltu	$1, $6, $24
	movn	$24, $zero, $1
	sll	$1, $14, 2
	subu	$15, $15, $14
	addu	$14, $5, $1
$BB3_19:                                # %bb_26.i.i
                                        #   Parent Loop BB3_11 Depth=1
                                        # =>  This Inner Loop Header: Depth=2
	beqz	$24, $BB3_23
	srl	$1, $13, 22
# %bb.20:                               # %idx_ok_7.i.i
                                        #   in Loop: Header=BB3_19 Depth=2
	andi	$1, $1, 1020
	addu	$1, $3, $1
	lwc1	$f0, 0($14)
	lwc1	$f1, 0($1)
	#APP
	.set	push
	.set	at
	.set	macro
	.set	reorder

	cvt.s.w $f0,$f0

	.set	pop
	#NO_APP
	mul.s	$f0, $f1, $f0
	addu	$13, $13, $12
	addiu	$24, $24, -1
	addiu	$15, $15, -1
	swc1	$f0, 0($14)
	bnez	$15, $BB3_19
	addiu	$14, $14, 4
# %bb.21:                               # %idx_ok_7.i.i
                                        #   in Loop: Header=BB3_11 Depth=1
	j	$BB3_10
	nop
$BB3_22:                                # %slstrap_5.i.i
	lui	$1, 26258
	ori	$4, $1, 28976
	jal	__blood_trap_bounds_check_id
	addiu	$5, $zero, 62
$BB3_23:                                # %idx_trap_7.i.i
	lui	$1, 26258
	ori	$4, $1, 28976
	jal	__blood_trap_bounds_check_id
	addiu	$5, $zero, 96
	.set	at
	.set	macro
	.set	reorder
	.end	bl_floor
$func_end3:
	.size	bl_floor, ($func_end3)-bl_floor
                                        # -- End function
	.section	.rodata.cst4,"aM",@progbits,4
	.p2align	2, 0x0                          # -- Begin function bl_lap_long
$CPI4_0:
	.4byte	0xbe800000                      # float -0.25
$CPI4_1:
	.4byte	0x4b400000                      # float 12582912
	.section	.text.bl_lap_long,"ax",@progbits
	.globl	bl_lap_long
	.p2align	2
	.type	bl_lap_long,@function
	.set	nomicromips
	.set	nomips16
	.ent	bl_lap_long
bl_lap_long:                            # @bl_lap_long
	.frame	$sp,8,$ra
	.mask 	0x00000000,0
	.fmask	0x00000000,0
	.set	noreorder
	.set	nomacro
	.set	noat
# %bb.0:                                # %entry
	addiu	$sp, $sp, -8
	lui	$3, %hi(__blood_rt_tls.0)
	lw	$1, %lo(__blood_rt_tls.0)($3)
	addiu	$7, $3, %lo(__blood_rt_tls.0)
	sw	$1, 0($sp)
	lw	$2, 4($7)
	sw	$2, 4($sp)
	or	$1, $1, $2
	lui	$2, %hi(qconst_val_06bb8666ee9fe671798233f777a83e73)
	beqz	$1, $BB4_2
	addiu	$2, $2, %lo(qconst_val_06bb8666ee9fe671798233f777a83e73)
# %bb.1:                                # %cs_sv_clr
	sw	$zero, %lo(__blood_rt_tls.0)($3)
	sw	$zero, 4($7)
$BB4_2:                                 # %cs_sv_done
	lui	$1, %hi($CPI4_0)
	lwc1	$f0, %lo($CPI4_0)($1)
	lui	$1, %hi($CPI4_1)
	lwc1	$f1, %lo($CPI4_1)($1)
	lui	$1, 19263
	ori	$10, $1, 32768
	lui	$1, 19264
	move	$3, $2
	addiu	$9, $zero, 0
	addiu	$7, $zero, 2032
	addiu	$8, $zero, 2060
	ori	$11, $1, 32767
	#APP
	#NO_APP
$BB4_3:                                 # %idx_ok_31.i.3.i
                                        # =>This Inner Loop Header: Depth=1
	addu	$1, $5, $8
	addu	$12, $3, $8
	addu	$13, $4, $8
	addu	$14, $3, $7
	lwc1	$f3, -2060($1)
	lwc1	$f4, -12($12)
	lwc1	$f5, -2060($13)
	lwc1	$f6, 12($14)
	mul.s	$f2, $f4, $f3
	mul.s	$f7, $f6, $f5
	addu	$14, $2, $7
	lwc1	$f8, -2048($13)
	lwc1	$f9, 0($12)
	add.s	$f2, $f7, $f2
	lwc1	$f7, -2048($1)
	lwc1	$f10, 0($14)
	mul.s	$f11, $f9, $f8
	add.s	$f2, $f2, $f0
	mul.s	$f12, $f10, $f7
	mul.s	$f7, $f9, $f7
	mul.s	$f8, $f10, $f8
	add.s	$f2, $f2, $f1
	lwc1	$f9, -2052($13)
	lwc1	$f10, -4($12)
	add.s	$f7, $f8, $f7
	lwc1	$f13, -2052($1)
	lwc1	$f14, 4($14)
	sub.s	$f11, $f12, $f11
	mul.s	$f4, $f4, $f5
	mul.s	$f3, $f6, $f3
	mul.s	$f15, $f10, $f9
	mul.s	$f16, $f14, $f13
	mfc1	$15, $f2
	add.s	$f2, $f7, $f0
	mul.s	$f7, $f10, $f13
	mul.s	$f9, $f14, $f9
	lwc1	$f10, -8($12)
	lwc1	$f12, -2056($1)
	lwc1	$f13, 8($14)
	lwc1	$f14, -2056($13)
	add.s	$f11, $f11, $f0
	mul.s	$f5, $f10, $f12
	mul.s	$f6, $f13, $f14
	sub.s	$f3, $f3, $f4
	sub.s	$f8, $f16, $f15
	add.s	$f7, $f9, $f7
	add.s	$f9, $f11, $f1
	mul.s	$f11, $f10, $f14
	mul.s	$f15, $f13, $f12
	add.s	$f3, $f3, $f0
	add.s	$f5, $f6, $f5
	add.s	$f6, $f7, $f0
	sub.s	$f7, $f15, $f11
	add.s	$f3, $f3, $f1
	add.s	$f5, $f5, $f0
	#APP
	.set	push
	.set	at
	.set	macro
	.set	reorder

	max $13,$15,$10

	.set	pop
	#NO_APP
	addu	$12, $6, $7
	#APP
	.set	push
	.set	at
	.set	macro
	.set	reorder

	min $13,$13,$11

	.set	pop
	#NO_APP
	sh	$13, 12($12)
	mfc1	$13, $f3
	add.s	$f3, $f5, $f1
	add.s	$f5, $f7, $f0
	add.s	$f8, $f8, $f0
	#APP
	.set	push
	.set	at
	.set	macro
	.set	reorder

	max $13,$13,$10

	.set	pop
	#NO_APP
	mfc1	$24, $f3
	add.s	$f3, $f5, $f1
	addu	$14, $6, $8
	#APP
	.set	push
	.set	at
	.set	macro
	.set	reorder

	min $13,$13,$11

	.set	pop
	#NO_APP
	sh	$13, -12($14)
	#APP
	.set	push
	.set	at
	.set	macro
	.set	reorder

	max $13,$24,$10

	.set	pop
	#NO_APP
	mfc1	$24, $f3
	add.s	$f3, $f6, $f1
	#APP
	.set	push
	.set	at
	.set	macro
	.set	reorder

	min $13,$13,$11

	.set	pop
	#NO_APP
	add.s	$f4, $f8, $f1
	sh	$13, 8($12)
	#APP
	.set	push
	.set	at
	.set	macro
	.set	reorder

	max $13,$24,$10

	.set	pop
	#NO_APP
	#APP
	.set	push
	.set	at
	.set	macro
	.set	reorder

	min $13,$13,$11

	.set	pop
	#NO_APP
	mfc1	$24, $f3
	sh	$13, -8($14)
	#APP
	.set	push
	.set	at
	.set	macro
	.set	reorder

	max $13,$24,$10

	.set	pop
	#NO_APP
	add.s	$f2, $f2, $f1
	#APP
	.set	push
	.set	at
	.set	macro
	.set	reorder

	min $13,$13,$11

	.set	pop
	#NO_APP
	sh	$13, 4($12)
	mfc1	$13, $f4
	#APP
	.set	push
	.set	at
	.set	macro
	.set	reorder

	max $13,$13,$10

	.set	pop
	#NO_APP
	#APP
	.set	push
	.set	at
	.set	macro
	.set	reorder

	min $13,$13,$11

	.set	pop
	#NO_APP
	mfc1	$24, $f2
	sh	$13, -4($14)
	#APP
	.set	push
	.set	at
	.set	macro
	.set	reorder

	max $13,$24,$10

	.set	pop
	#NO_APP
	sltiu	$1, $9, 508
	mfc1	$15, $f9
	#APP
	.set	push
	.set	at
	.set	macro
	.set	reorder

	min $13,$13,$11

	.set	pop
	#NO_APP
	sh	$13, 0($12)
	#APP
	.set	push
	.set	at
	.set	macro
	.set	reorder

	max $12,$15,$10

	.set	pop
	#NO_APP
	#APP
	.set	push
	.set	at
	.set	macro
	.set	reorder

	min $12,$12,$11

	.set	pop
	#NO_APP
	beqz	$1, $BB4_5
	sh	$12, 0($14)
# %bb.4:                                # %idx_ok_31.i.3.i
                                        #   in Loop: Header=BB4_3 Depth=1
	addiu	$1, $9, 512
	addiu	$9, $9, 4
	addiu	$8, $8, 16
	sltiu	$1, $1, 1017
	bnez	$1, $BB4_3
	addiu	$7, $7, -16
$BB4_5:                                 # %"blood$vorbis_vorbis.lap_long$440eb71b6702945b5415d101b592a85f.exit"
	lui	$2, %hi(__blood_rt_tls.0)
	addiu	$4, $2, %lo(__blood_rt_tls.0)
	lw	$1, %lo(__blood_rt_tls.0)($2)
	lw	$3, 0($sp)
	lw	$6, 4($4)
	lw	$5, 4($sp)
	xor	$1, $1, $3
	xor	$6, $6, $5
	or	$1, $1, $6
	beqz	$1, $BB4_7
	nop
# %bb.6:                                # %cs_rs_st_n
	sw	$3, %lo(__blood_rt_tls.0)($2)
	sw	$5, 4($4)
$BB4_7:                                 # %cs_rs_done_n
	jr	$ra
	addiu	$sp, $sp, 8
	.set	at
	.set	macro
	.set	reorder
	.end	bl_lap_long
$func_end4:
	.size	bl_lap_long, ($func_end4)-bl_lap_long
                                        # -- End function
	.section	.rodata.cst4,"aM",@progbits,4
	.p2align	2, 0x0                          # -- Begin function bl_lap_short
$CPI5_0:
	.4byte	0xbe800000                      # float -0.25
$CPI5_1:
	.4byte	0x4b400000                      # float 12582912
	.section	.text.bl_lap_short,"ax",@progbits
	.globl	bl_lap_short
	.p2align	2
	.type	bl_lap_short,@function
	.set	nomicromips
	.set	nomips16
	.ent	bl_lap_short
bl_lap_short:                           # @bl_lap_short
	.frame	$sp,8,$ra
	.mask 	0x00000000,0
	.fmask	0x00000000,0
	.set	noreorder
	.set	nomacro
	.set	noat
# %bb.0:                                # %entry
	addiu	$sp, $sp, -8
	lui	$3, %hi(__blood_rt_tls.0)
	lw	$1, %lo(__blood_rt_tls.0)($3)
	addiu	$7, $3, %lo(__blood_rt_tls.0)
	sw	$1, 0($sp)
	lw	$2, 4($7)
	sw	$2, 4($sp)
	or	$1, $1, $2
	lui	$2, %hi(qconst_val_4508d82b016da9edab0dc19b3e9b358e)
	beqz	$1, $BB5_2
	addiu	$2, $2, %lo(qconst_val_4508d82b016da9edab0dc19b3e9b358e)
# %bb.1:                                # %cs_sv_clr
	sw	$zero, %lo(__blood_rt_tls.0)($3)
	sw	$zero, 4($7)
$BB5_2:                                 # %cs_sv_done
	lui	$1, %hi($CPI5_0)
	lwc1	$f0, %lo($CPI5_0)($1)
	lui	$1, %hi($CPI5_1)
	lwc1	$f1, %lo($CPI5_1)($1)
	lui	$1, 19263
	ori	$10, $1, 32768
	lui	$1, 19264
	move	$3, $2
	addiu	$9, $zero, 0
	addiu	$7, $zero, 240
	addiu	$8, $zero, 268
	ori	$11, $1, 32767
	#APP
	#NO_APP
$BB5_3:                                 # %idx_ok_31.i.3.i
                                        # =>This Inner Loop Header: Depth=1
	addu	$1, $5, $8
	addu	$12, $3, $8
	addu	$13, $4, $8
	addu	$14, $3, $7
	lwc1	$f3, -268($1)
	lwc1	$f4, -12($12)
	lwc1	$f5, -268($13)
	lwc1	$f6, 12($14)
	mul.s	$f2, $f4, $f3
	mul.s	$f7, $f6, $f5
	addu	$14, $2, $7
	lwc1	$f8, -256($13)
	lwc1	$f9, 0($12)
	add.s	$f2, $f7, $f2
	lwc1	$f7, -256($1)
	lwc1	$f10, 0($14)
	mul.s	$f11, $f9, $f8
	add.s	$f2, $f2, $f0
	mul.s	$f12, $f10, $f7
	mul.s	$f7, $f9, $f7
	mul.s	$f8, $f10, $f8
	add.s	$f2, $f2, $f1
	lwc1	$f9, -260($13)
	lwc1	$f10, -4($12)
	add.s	$f7, $f8, $f7
	lwc1	$f13, -260($1)
	lwc1	$f14, 4($14)
	sub.s	$f11, $f12, $f11
	mul.s	$f4, $f4, $f5
	mul.s	$f3, $f6, $f3
	mul.s	$f15, $f10, $f9
	mul.s	$f16, $f14, $f13
	mfc1	$15, $f2
	add.s	$f2, $f7, $f0
	mul.s	$f7, $f10, $f13
	mul.s	$f9, $f14, $f9
	lwc1	$f10, -8($12)
	lwc1	$f12, -264($1)
	lwc1	$f13, 8($14)
	lwc1	$f14, -264($13)
	add.s	$f11, $f11, $f0
	mul.s	$f5, $f10, $f12
	mul.s	$f6, $f13, $f14
	sub.s	$f3, $f3, $f4
	sub.s	$f8, $f16, $f15
	add.s	$f7, $f9, $f7
	add.s	$f9, $f11, $f1
	mul.s	$f11, $f10, $f14
	mul.s	$f15, $f13, $f12
	add.s	$f3, $f3, $f0
	add.s	$f5, $f6, $f5
	add.s	$f6, $f7, $f0
	sub.s	$f7, $f15, $f11
	add.s	$f3, $f3, $f1
	add.s	$f5, $f5, $f0
	#APP
	.set	push
	.set	at
	.set	macro
	.set	reorder

	max $13,$15,$10

	.set	pop
	#NO_APP
	addu	$12, $6, $7
	#APP
	.set	push
	.set	at
	.set	macro
	.set	reorder

	min $13,$13,$11

	.set	pop
	#NO_APP
	sh	$13, 12($12)
	mfc1	$13, $f3
	add.s	$f3, $f5, $f1
	add.s	$f5, $f7, $f0
	add.s	$f8, $f8, $f0
	#APP
	.set	push
	.set	at
	.set	macro
	.set	reorder

	max $13,$13,$10

	.set	pop
	#NO_APP
	mfc1	$24, $f3
	add.s	$f3, $f5, $f1
	addu	$14, $6, $8
	#APP
	.set	push
	.set	at
	.set	macro
	.set	reorder

	min $13,$13,$11

	.set	pop
	#NO_APP
	sh	$13, -12($14)
	#APP
	.set	push
	.set	at
	.set	macro
	.set	reorder

	max $13,$24,$10

	.set	pop
	#NO_APP
	mfc1	$24, $f3
	add.s	$f3, $f6, $f1
	#APP
	.set	push
	.set	at
	.set	macro
	.set	reorder

	min $13,$13,$11

	.set	pop
	#NO_APP
	add.s	$f4, $f8, $f1
	sh	$13, 8($12)
	#APP
	.set	push
	.set	at
	.set	macro
	.set	reorder

	max $13,$24,$10

	.set	pop
	#NO_APP
	#APP
	.set	push
	.set	at
	.set	macro
	.set	reorder

	min $13,$13,$11

	.set	pop
	#NO_APP
	mfc1	$24, $f3
	sh	$13, -8($14)
	#APP
	.set	push
	.set	at
	.set	macro
	.set	reorder

	max $13,$24,$10

	.set	pop
	#NO_APP
	add.s	$f2, $f2, $f1
	#APP
	.set	push
	.set	at
	.set	macro
	.set	reorder

	min $13,$13,$11

	.set	pop
	#NO_APP
	sh	$13, 4($12)
	mfc1	$13, $f4
	#APP
	.set	push
	.set	at
	.set	macro
	.set	reorder

	max $13,$13,$10

	.set	pop
	#NO_APP
	#APP
	.set	push
	.set	at
	.set	macro
	.set	reorder

	min $13,$13,$11

	.set	pop
	#NO_APP
	mfc1	$24, $f2
	sh	$13, -4($14)
	#APP
	.set	push
	.set	at
	.set	macro
	.set	reorder

	max $13,$24,$10

	.set	pop
	#NO_APP
	sltiu	$1, $9, 60
	mfc1	$15, $f9
	#APP
	.set	push
	.set	at
	.set	macro
	.set	reorder

	min $13,$13,$11

	.set	pop
	#NO_APP
	sh	$13, 0($12)
	#APP
	.set	push
	.set	at
	.set	macro
	.set	reorder

	max $12,$15,$10

	.set	pop
	#NO_APP
	#APP
	.set	push
	.set	at
	.set	macro
	.set	reorder

	min $12,$12,$11

	.set	pop
	#NO_APP
	beqz	$1, $BB5_5
	sh	$12, 0($14)
# %bb.4:                                # %idx_ok_31.i.3.i
                                        #   in Loop: Header=BB5_3 Depth=1
	addiu	$1, $9, 64
	addiu	$9, $9, 4
	addiu	$8, $8, 16
	sltiu	$1, $1, 121
	bnez	$1, $BB5_3
	addiu	$7, $7, -16
$BB5_5:                                 # %"blood$vorbis_vorbis.lap_short$8340d1328ca7212e7d75337646af9217.exit"
	lui	$2, %hi(__blood_rt_tls.0)
	addiu	$4, $2, %lo(__blood_rt_tls.0)
	lw	$1, %lo(__blood_rt_tls.0)($2)
	lw	$3, 0($sp)
	lw	$6, 4($4)
	lw	$5, 4($sp)
	xor	$1, $1, $3
	xor	$6, $6, $5
	or	$1, $1, $6
	beqz	$1, $BB5_7
	nop
# %bb.6:                                # %cs_rs_st_n
	sw	$3, %lo(__blood_rt_tls.0)($2)
	sw	$5, 4($4)
$BB5_7:                                 # %cs_rs_done_n
	jr	$ra
	addiu	$sp, $sp, 8
	.set	at
	.set	macro
	.set	reorder
	.end	bl_lap_short
$func_end5:
	.size	bl_lap_short, ($func_end5)-bl_lap_short
                                        # -- End function
	.section	.text.bl_residue,"ax",@progbits
	.globl	bl_residue                      # -- Begin function bl_residue
	.p2align	2
	.type	bl_residue,@function
	.set	nomicromips
	.set	nomips16
	.ent	bl_residue
bl_residue:                             # @bl_residue
	.frame	$sp,8,$ra
	.mask 	0x00010000,-4
	.fmask	0x00000000,0
	.set	noreorder
	.set	nomacro
	.set	noat
# %bb.0:                                # %entry
	addiu	$sp, $sp, -8
	sw	$16, 4($sp)                     # 4-byte Folded Spill
	lui	$1, 255
	ori	$1, $1, 65535
	sltu	$1, $1, $6
	bnez	$1, $BB6_32
	addiu	$2, $zero, 0
# %bb.1:                                # %entry
	sltiu	$1, $8, 8193
	beqz	$1, $BB6_32
	nop
# %bb.2:                                # %entry
	bne	$8, $10, $BB6_32
	addiu	$1, $zero, 8
# %bb.3:                                # %bb_12.i
	lw	$3, 8($4)
	beq	$3, $1, $BB6_20
	addiu	$1, $zero, 4
# %bb.4:                                # %bb_12.i
	beq	$3, $1, $BB6_12
	addiu	$1, $zero, 2
# %bb.5:                                # %bb_12.i
	bne	$3, $1, $BB6_32
	nop
# %bb.6:                                # %bb_17.i
	lw	$3, 0($4)
	beqz	$8, $BB6_30
	addiu	$2, $zero, -1
# %bb.7:                                # %bb_5.i.lr.ph.i
	lw	$1, 4($4)
	sllv	$2, $2, $1
	not	$2, $2
	andi	$10, $2, 255
	andi	$11, $1, 31
	addiu	$12, $4, 1036
	addiu	$13, $4, 12
	addiu	$2, $zero, 0
$BB6_8:                                 # %bb_5.i.i
                                        # =>This Inner Loop Header: Depth=1
	srl	$14, $3, 3
	addiu	$1, $14, 8
	sltu	$1, $6, $1
	bnez	$1, $BB6_31
	addu	$1, $5, $14
# %bb.9:                                # %bb_12.i.i
                                        #   in Loop: Header=BB6_8 Depth=1
	lwl	$14, 3($1)
	lwr	$14, 0($1)
	andi	$1, $3, 7
	srlv	$1, $14, $1
	andi	$1, $1, 255
	sll	$1, $1, 2
	addu	$1, $13, $1
	lw	$14, 0($1)
	beqz	$14, $BB6_31
	and	$1, $14, $10
# %bb.10:                               # %idx_ok_25.i.i
                                        #   in Loop: Header=BB6_8 Depth=1
	sll	$1, $1, 2
	addu	$1, $12, $1
	srlv	$15, $14, $11
	lw	$1, 0($1)
	lw	$24, 0($7)
	and	$15, $15, $10
	sll	$15, $15, 2
	addu	$1, $1, $24
	srl	$14, $14, 27
	sw	$1, 0($7)
	addu	$1, $12, $15
	addu	$3, $14, $3
	lw	$1, 0($1)
	lw	$14, 0($9)
	addiu	$7, $7, 4
	addu	$1, $1, $14
	sw	$1, 0($9)
	addiu	$2, $2, 1
	bne	$8, $2, $BB6_8
	addiu	$9, $9, 4
# %bb.11:
	j	$BB6_31
	move	$2, $8
$BB6_12:                                # %bb_18.i
	lw	$3, 0($4)
	sltiu	$1, $8, 2
	bnez	$1, $BB6_31
	addiu	$2, $zero, 0
# %bb.13:                               # %bb_5.i20.lr.ph.i
	lw	$1, 4($4)
	addiu	$2, $zero, -1
	sllv	$2, $2, $1
	not	$2, $2
	andi	$10, $2, 255
	andi	$11, $1, 31
	addiu	$7, $7, 4
	addiu	$9, $9, 4
	addiu	$14, $8, -2
	addiu	$12, $4, 1036
	addiu	$13, $4, 12
	addiu	$2, $zero, 0
$BB6_14:                                # %bb_5.i20.i
                                        # =>This Inner Loop Header: Depth=1
	srl	$15, $3, 3
	addiu	$1, $15, 8
	sltu	$1, $6, $1
	bnez	$1, $BB6_31
	addu	$1, $5, $15
# %bb.15:                               # %bb_12.i26.i
                                        #   in Loop: Header=BB6_14 Depth=1
	lwl	$15, 3($1)
	lwr	$15, 0($1)
	andi	$1, $3, 7
	srlv	$1, $15, $1
	andi	$1, $1, 255
	sll	$1, $1, 2
	addu	$1, $13, $1
	lw	$15, 0($1)
	beqz	$15, $BB6_31
	and	$1, $15, $10
# %bb.16:                               # %idx_ok_25.i78.i
                                        #   in Loop: Header=BB6_14 Depth=1
	sll	$1, $1, 2
	addu	$1, $12, $1
	lw	$1, 0($1)
	lw	$25, -4($7)
	srlv	$24, $15, $11
	and	$16, $24, $10
	addu	$1, $1, $25
	sw	$1, -4($7)
	sll	$1, $16, 2
	addu	$1, $12, $1
	lw	$1, 0($1)
	lw	$16, -4($9)
	addiu	$25, $2, 1
	sltu	$25, $25, $8
	addu	$1, $1, $16
	beqz	$25, $BB6_34
	sw	$1, -4($9)
# %bb.17:                               # %idx_ok_25.i78.1.i
                                        #   in Loop: Header=BB6_14 Depth=1
	srlv	$1, $24, $11
	and	$24, $1, $10
	sll	$24, $24, 2
	addu	$24, $12, $24
	lw	$24, 0($24)
	srlv	$1, $1, $11
	lw	$25, 0($7)
	and	$1, $1, $10
	sll	$1, $1, 2
	addu	$24, $24, $25
	srl	$15, $15, 27
	sw	$24, 0($7)
	addu	$1, $12, $1
	addu	$3, $15, $3
	lw	$1, 0($1)
	lw	$15, 0($9)
	addiu	$2, $2, 2
	sltu	$24, $2, $8
	addu	$1, $1, $15
	beqz	$24, $BB6_31
	sw	$1, 0($9)
# %bb.18:                               # %idx_ok_25.i78.1.i
                                        #   in Loop: Header=BB6_14 Depth=1
	addiu	$7, $7, 8
	addiu	$9, $9, 8
	sltiu	$1, $14, 2
	beqz	$1, $BB6_14
	addiu	$14, $14, -2
# %bb.19:                               # %idx_ok_25.i78.1.i
	j	$BB6_31
	nop
$BB6_20:                                # %bb_19.i
	lw	$3, 0($4)
	sltiu	$1, $8, 4
	bnez	$1, $BB6_31
	addiu	$2, $zero, 0
# %bb.21:                               # %bb_5.i125.lr.ph.i
	lw	$1, 4($4)
	addiu	$2, $zero, -1
	sllv	$2, $2, $1
	not	$2, $2
	andi	$10, $2, 255
	andi	$11, $1, 31
	addiu	$7, $7, 8
	addiu	$9, $9, 8
	addiu	$14, $8, -4
	addiu	$12, $4, 1036
	addiu	$13, $4, 12
	addiu	$2, $zero, 0
$BB6_22:                                # %bb_5.i125.i
                                        # =>This Inner Loop Header: Depth=1
	srl	$15, $3, 3
	addiu	$1, $15, 8
	sltu	$1, $6, $1
	bnez	$1, $BB6_31
	addu	$1, $5, $15
# %bb.23:                               # %bb_12.i131.i
                                        #   in Loop: Header=BB6_22 Depth=1
	lwl	$15, 3($1)
	lwr	$15, 0($1)
	andi	$1, $3, 7
	srlv	$1, $15, $1
	andi	$1, $1, 255
	sll	$1, $1, 2
	addu	$1, $13, $1
	lw	$15, 0($1)
	beqz	$15, $BB6_31
	and	$1, $15, $10
# %bb.24:                               # %idx_ok_25.i183.i
                                        #   in Loop: Header=BB6_22 Depth=1
	sll	$1, $1, 2
	addu	$1, $12, $1
	lw	$1, 0($1)
	lw	$25, -8($7)
	srlv	$24, $15, $11
	and	$16, $24, $10
	addu	$1, $1, $25
	sw	$1, -8($7)
	sll	$1, $16, 2
	addu	$1, $12, $1
	lw	$1, 0($1)
	lw	$16, -8($9)
	addiu	$25, $2, 1
	sltu	$25, $25, $8
	addu	$1, $1, $16
	beqz	$25, $BB6_33
	sw	$1, -8($9)
# %bb.25:                               # %idx_ok_25.i183.1.i
                                        #   in Loop: Header=BB6_22 Depth=1
	srlv	$1, $24, $11
	and	$24, $1, $10
	sll	$24, $24, 2
	addu	$24, $12, $24
	lw	$25, 0($24)
	srlv	$24, $1, $11
	lw	$16, -4($7)
	and	$1, $24, $10
	sll	$1, $1, 2
	addu	$25, $25, $16
	addu	$1, $12, $1
	sw	$25, -4($7)
	lw	$1, 0($1)
	lw	$25, -4($9)
	addiu	$16, $2, 2
	sltu	$16, $16, $8
	addu	$1, $1, $25
	beqz	$16, $BB6_33
	sw	$1, -4($9)
# %bb.26:                               # %idx_ok_25.i183.2.i
                                        #   in Loop: Header=BB6_22 Depth=1
	srlv	$1, $24, $11
	and	$24, $1, $10
	sll	$24, $24, 2
	addu	$24, $12, $24
	lw	$25, 0($24)
	srlv	$24, $1, $11
	lw	$16, 0($7)
	and	$1, $24, $10
	sll	$1, $1, 2
	addu	$25, $25, $16
	addu	$1, $12, $1
	sw	$25, 0($7)
	lw	$1, 0($1)
	lw	$25, 0($9)
	addiu	$16, $2, 3
	sltu	$16, $16, $8
	addu	$1, $1, $25
	beqz	$16, $BB6_33
	sw	$1, 0($9)
# %bb.27:                               # %idx_ok_25.i183.3.i
                                        #   in Loop: Header=BB6_22 Depth=1
	srl	$1, $15, 27
	addu	$3, $1, $3
	srlv	$1, $24, $11
	and	$15, $1, $10
	sll	$15, $15, 2
	addu	$15, $12, $15
	lw	$15, 0($15)
	srlv	$1, $1, $11
	lw	$24, 4($7)
	and	$1, $1, $10
	addu	$15, $15, $24
	sll	$1, $1, 2
	sw	$15, 4($7)
	addu	$1, $12, $1
	lw	$1, 0($1)
	lw	$15, 4($9)
	addiu	$2, $2, 4
	sltu	$24, $2, $8
	addu	$1, $1, $15
	beqz	$24, $BB6_31
	sw	$1, 4($9)
# %bb.28:                               # %idx_ok_25.i183.3.i
                                        #   in Loop: Header=BB6_22 Depth=1
	addiu	$7, $7, 16
	addiu	$9, $9, 16
	sltiu	$1, $14, 4
	beqz	$1, $BB6_22
	addiu	$14, $14, -4
# %bb.29:                               # %idx_ok_25.i183.3.i
	j	$BB6_31
	nop
$BB6_30:
	addiu	$2, $zero, 0
$BB6_31:                                # %common.ret.sink.split.i
	sw	$3, 0($4)
$BB6_32:                                # %"blood$vorbis_vorbis.residue$afb99b8e7c73f61dec4c94dbba14f033.exit"
	lw	$16, 4($sp)                     # 4-byte Folded Reload
	jr	$ra
	addiu	$sp, $sp, 8
$BB6_33:                                # %idx_trap_25.i182.i
	lui	$1, 17831
	ori	$4, $1, 37146
	jal	__blood_trap_bounds_check_id
	addiu	$5, $zero, 122
$BB6_34:                                # %idx_trap_25.i77.i
	lui	$1, 17831
	ori	$4, $1, 37146
	jal	__blood_trap_bounds_check_id
	addiu	$5, $zero, 122
	.set	at
	.set	macro
	.set	reorder
	.end	bl_residue
$func_end6:
	.size	bl_residue, ($func_end6)-bl_residue
                                        # -- End function
	.type	__blood_last_trap,@object       # @__blood_last_trap
	.local	__blood_last_trap
	.comm	__blood_last_trap,16,4
	.type	qconst_val_0109ef3d49e0793a68653b7163ac1379,@object # @qconst_val_0109ef3d49e0793a68653b7163ac1379
	.section	.rodata,"a",@progbits
	.p2align	2, 0x0
qconst_val_0109ef3d49e0793a68653b7163ac1379:
	.ascii	"\000\000\200?\000\000\000\000\000\000\200?\000\000\000\000\000\000\200?\000\000\000\000\000\000\200?\000\000\000\000\000\000\200?\000\000\000\000\000\000\200?\000\000\000\000\000\000\200?\000\000\000\000m\304~?6\275\310=\276\024{?\302\305G>\013\372t?1\240\224>^\203l?\025\357\303>\230\305a?\352Z\361>1\333T?\3329\016?\003\344E?\231g\"?\276\024{?\302\305G>^\203l?\025\357\303>1\333T?\3329\016?\363\0045?\363\0045?\3329\016?1\333T?\025\357\303>^\203l?\302\305G>\276\024{?\013\372t?1\240\224>1\333T?\3329\016?\231g\"?\003\344E?\025\357\303>^\203l?6\275\310=m\304~?\302\305G\276\276\024{?\352Z\361\276\230\305a?^\203l?\025\357\303>\363\0045?\363\0045?\025\357\303>^\203l?21\215$\000\000\200?\025\357\303\276^\203l?\363\0045\277\363\0045?^\203l\277\025\357\303>\230\305a?\352Z\361>\3329\016?1\333T?6\275\310=m\304~?\025\357\303\276^\203l?\003\344E\277\231g\"?\276\024{\277\302\305G>\013\372t\2771\240\224\2761\333T?\3329\016?\025\357\303>^\203l?\302\305G\276\276\024{?\363\0045\277\363\0045?\276\024{\277\302\305G>^\203l\277\025\357\303\276\3329\016\2771\333T\277\003\344E?\231g\"?\302\305G>\276\024{?\352Z\361\276\230\305a?^\203l\277\025\357\303>\013\372t\2771\240\224\276\3329\016\2771\333T\2776\275\310=m\304~\277"
	.size	qconst_val_0109ef3d49e0793a68653b7163ac1379, 448

	.type	qconst_val_06bb8666ee9fe671798233f777a83e73,@object # @qconst_val_06bb8666ee9fe671798233f777a83e73
	.p2align	2, 0x0
qconst_val_06bb8666ee9fe671798233f777a83e73:
	.ascii	"\330\f\3700+\207\2132\315\311A3`\351\2753\177\367\0344\272zj4\031\277\2434\326\000\33249\001\f5\345\341.5W\242U5=!\2005\030a\2275\260\220\2605\364\257\3135\324\276\3505\237\336\0036\217U\02460\304%6x*86Z\210K6\313\335_6\277*u6\224\267\2056|U\2216\020o\2356I\004\2526\037\025\2676\212\241\3046\201\251\3226\374,\3416\362+\3606X\246\3776\023\316\0077\251\006\0207\351|\0307\3140!7O\"*7kQ37\032\276<7VhF7\032PP7_uZ7\037\330d7Sxo7\364Uz7~\270\2027\261d\2107\221/\2167\031\031\2247F!\2327\023H\2407~\215\2467\201\361\2547\031t\2637A\025\2727\366\324\30072\263\3077\363\257\31672\313\3257\353\004\3357\032]\3447\272\323\3537\306h\3637:\034\3737\007w\0018!o\0058fv\t8\324\214\r8i\262\0218!\347\0258\373*\0328\363}\0368\006\340\"82Q'8s\321+8\307`08*\37748\232\25498\023i>8\2224C8\024\017H8\225\370L8\023\361Q8\211\370V8\365\016\\8S4a8\240hf8\327\253k8\366\375p8\371^v8\334\316{8\315\246\2008\231m\2038\317;\2068n\021\2118r\356\2138\334\322\2168\247\276\2218\323\261\2248^\254\2278D\256\2328\205\267\2358\036\310\2408\f\340\2438N\377\2468\341%\2528\304S\2558\363\210\2608m\305\2638/\t\26787T\2728\202\246\2758\017\000\3018\332`\3048\342\310\3078#8\3138\234\256\3168I,\3228(\261\32587=\3318s\320\3348\331j\3408g\f\3448\031\265\3478\356d\3538\343\033\3578\364\331\3628\036\237\3668`k\3728\266>\3768\217\f\0019I\375\0029\212\361\0049O\351\0069\226\344\b9^\343\n9\247\345\f9m\353\0169\257\364\0209m\001\0239\244\021\0259S%\0279x<\0319\021W\0339\036u\0359\233\226\0379\210\273!9\342\343#9\251\017&9\332>(9tq*9t\247,9\332\340.9\242\03519\315]39W\24159>\35079\2022:9 \200<9\026\321>9b%A9\002}C9\365\327E996H9\313\227J9\251\374L9\323dO9D\320Q9\374>T9\371\260V98&Y9\270\236[9u\032^9o\231`9\243\033c9\016\241e9\257)h9\204\265j9\212Dm9\277\326o9!lr9\256\004u9c\240w9>?z9=\341|9]\206\1779N\027\2019\374l\20298\304\2039\377\034\2059Qw\2069-\323\2079\2210\2119}\217\2129\356\357\2139\344Q\2159^\265\2169Y\032\2209\326\200\2219\322\350\2229MR\2249E\275\2259\270)\2279\246\227\2309\r\007\2329\354w\2339A\352\2349\013^\2369I\323\2379\372I\2419\034\302\2429\255;\2449\254\266\2459\0303\2479\360\260\250920\2529\334\260\2539\3562\2559e\266\2569@;\2609~\301\2619\036I\2639\035\322\2649{\\\26696\350\2679Lu\2719\273\003\2739\203\223\2749\242$\2769\026\267\2779\336J\3019\370\337\3029bv\3049\034\016\3069#\247\3079uA\3119\022\335\3129\367y\3149#\030\3169\225\267\3179JX\3219B\372\3229y\235\3249\360A\3269\243\347\3279\222\216\3319\2726\3339\032\340\3349\261\212\3369|6\3409z\343\3419\251\221\3439\007A\3459\223\361\3469K\243\3509,V\35296\n\3549f\277\3559\273u\35793-\3619\314\345\3629\204\237\3649ZZ\3669K\026\3709U\323\3719x\221\3739\260P\3759\375\020\3779.i\000:eJ\001:$,\002:i\016\003:4\361\003:\202\324\004:T\270\005:\251\234\006:\177\201\007:\325f\b:\253L\t:\3772\n:\321\031\013: \001\f:\351\350\f:.\321\r:\354\271\016:\"\243\017:\320\214\020:\364v\021:\216a\022:\234L\023:\0358\024:\021$\025:v\020\026:L\375\026:\220\352\027:C\330\030:c\306\031:\357\264\032:\346\243\033:G\223\034:\021\203\035:Cs\036:\333c\037:\332T :<F!:\0038\":+*#:\265\034$:\240\017%:\351\002&:\221\366&:\225\352':\365\336(:\260\323):\305\310*:2\276+:\366\263,:\021\252-:\201\240.:E\227/:[\2160:\304\2051:}}2:\205u3:\334m4:\200f5:p_6:\253X7:/R8:\374K9:\021F::l@;:\013;<:\3575=:\0261>:~,?:&(@:\r$A:3 B:\226\034C:4\031D:\f\026E:\036\023F:h\020G:\351\rH:\237\013I:\212\tJ:\251\007K:\371\005L:{\004M:,\003N:\013\002O:\030\001P:Q\000Q:\265\377Q:B\377R:\370\376S:\325\376T:\330\376U:\377\376V:K\377W:\270\377X:G\000Z:\365\000[:\303\001\\:\255\002]:\264\003^:\326\004_:\021\006`:e\007a:\320\bb:Q\nc:\347\013d:\220\re:L\017f:\031\021g:\365\022h:\340\024i:\331\026j:\335\030k:\354\032l:\005\035m:'\037n:O!o:}#p:\260%q:\346'r:\037*s:X,t:\221.u:\3100v:\3752w:-5x:X7y:|9z:\231;{:\254=|:\265?}:\263A~:\243C\177:\303\"\200:\255\243\200:\216$\201:f\245\201:5&\202:\372\246\202:\264'\203:c\250\203:\005)\204:\233\251\204:$*\205:\237\252\205:\f+\206:i\253\206:\267+\207:\364\253\207: ,\210:;\254\210:D,\211::\254\211:\034,\212:\353\253\212:\244+\213:I\253\213:\330*\214:P\252\214:\261)\215:\373\250\215:,(\216:E\247\216:D&\217:)\245\217:\363#\220:\242\242\220:5!\221:\254\237\221:\005\036\222:A\234\222:_\032\223:^\230\223:=\026\224:\374\223\224:\233\021\225:\030\217\225:t\f\226:\255\211\226:\303\006\227:\266\203\227:\205\000\230:.}\230:\263\371\230:\022v\231:J\362\231:[n\232:E\352\232:\006f\233:\237\341\233:\016]\234:T\330\234:oS\235:_\316\235:$I\236:\274\303\236:(>\237:f\270\237:w2\240:Z\254\240:\016&\241:\222\237\241:\346\030\242:\n\222\242:\375\n\243:\276\203\243:M\374\243:\251t\244:\323\354\244:\310d\245:\212\334\245:\026T\246:n\313\246:\217B\247:z\271\247:/0\250:\254\246\250:\361\034\251:\376\222\251:\322\b\252:l~\252:\315\363\252:\363h\253:\337\335\253:\217R\254:\003\307\254:;;\255:6\257\255:\364\"\256:t\226\256:\266\t\257:\271|\257:}\357\257:\001b\260:E\324\260:HF\261:\n\270\261:\213)\262:\312\232\262:\306\013\263:\177|\263:\366\354\263:(]\264:\026\315\264:\277<\265:$\254\265:B\033\266:\033\212\266:\256\370\266:\371f\267:\376\324\267:\273B\270:/\260\270:[\035\271:?\212\271:\331\366\271:)c\272:0\317\272:\354:\273:]\246\273:\202\021\274:]|\274:\353\346\274:,Q\275:!\273\275:\311$\276:#\216\276:0\367\276:\356_\277:^\310\277:~0\300:P\230\300:\321\377\300:\003g\301:\344\315\301:u4\302:\265\232\302:\243\000\303:@f\303:\213\313\303:\2030\304:)\225\304:|\371\304:{]\305:'\301\305:\177$\306:\204\207\306:3\352\306:\216L\307:\224\256\307:D\020\310:\237q\310:\244\322\310:S3\311:\254\223\311:\256\363\311:YS\312:\255\262\312:\251\021\313:Mp\313:\232\316\313:\217,\314:+\212\314:n\347\314:YD\315:\352\240\315:\"\375\315:\000Y\316:\205\264\316:\260\017\317:\200j\317:\366\304\317:\022\037\320:\322x\320:8\322\320:B+\321:\362\203\321:E\334\321:=4\322:\331\213\322:\030\343\322:\3749\323:\203\220\323:\256\346\323:{<\324:\354\221\324:\000\347\324:\267;\325:\020\220\325:\f\344\325:\2527\326:\353\212\326:\316\335\326:S0\327:y\202\327:B\324\327:\254%\330:\270v\330:e\307\330:\264\027\331:\244g\331:5\267\331:h\006\332:;U\332:\257\243\332:\305\361\332:{?\333:\322\214\333:\311\331\333:a&\334:\232r\334:s\276\334:\355\t\335:\007U\335:\302\237\335:\035\352\335:\0304\336:\263}\336:\357\306\336:\313\017\337:HX\337:d\240\337:!\350\337:~/\340:{v\340:\030\275\340:U\003\341:3I\341:\261\216\341:\317\323\341:\215\030\342:\354\\\342:\353\240\342:\212\344\342:\312'\343:\252j\343:*\255\343:K\357\343:\r1\344:or\344:r\263\344:\025\364\344:Z4\345:?t\345:\305\263\345:\354\362\345:\2641\346:\035p\346:'\256\346:\323\353\346: )\347:\017f\347:\237\242\347:\321\336\347:\244\032\350:\032V\350:1\221\350:\353\313\350:G\006\351:E@\351:\346y\351:*\263\351:\020\354\351:\231$\352:\305\\\352:\224\224\352:\007\314\352:\035\003\353:\3269\353:4p\353:5\246\353:\332\333\353:$\021\354:\022F\354:\244z\354:\334\256\354:\270\342\354:9\026\355:`I\355:,|\355:\235\256\355:\265\340\355:s\022\356:\326C\356:\341t\356:\222\245\356:\351\325\356:\350\005\357:\2165\357:\333d\357:\321\223\357:n\302\357:\263\360\357:\240\036\360:6L\360:uy\360:]\246\360:\357\322\360:)\377\360:\016+\361:\234V\361:\325\201\361:\270\254\361:F\327\361:\177\001\362:c+\362:\363T\362:.~\362:\025\247\362:\251\317\362:\351\367\362:\326\037\363:qG\363:\270n\363:\255\225\363:P\274\363:\242\342\363:\241\b\364:P.\364:\256S\364:\273x\364:w\235\364:\344\301\364:\001\346\364:\316\t\365:L-\365:{P\365:\\s\365:\356\225\365:3\270\365:*\332\365:\323\373\365:0\035\366:@>\366:\003_\366:z\177\366:\246\237\366:\206\277\366:\033\337\366:e\376\366:e\035\367:\033<\367:\207Z\367:\251x\367:\203\226\367:\023\264\367:[\321\367:[\356\367:\024\013\370:\204'\370:\256C\370:\221_\370:.{\370:\204\226\370:\225\261\370:`\314\370:\347\346\370:)\001\371:&\033\371:\3374\371:UN\371:\210g\371:x\200\371:%\231\371:\220\261\371:\271\311\371:\241\341\371:H\371\371:\256\020\372:\324'\372:\271>\372:`U\372:\306k\372:\356\201\372:\330\227\372:\203\255\372:\361\302\372:!\330\372:\024\355\372:\312\001\373:D\026\373:\202*\373:\205>\373:MR\373:\331e\373:+y\373:D\214\373:\"\237\373:\310\261\373:4\304\373:h\326\373:c\350\373:'\372\373:\264\013\374:\t\035\374:(.\374:\021?\374:\304O\374:A`\374:\211p\374:\234\200\374:|\220\374:'\240\374:\236\257\374:\342\276\374:\364\315\374:\323\334\374:\200\353\374:\373\371\374:E\b\375:^\026\375:G$\375:\3771\375:\210?\375:\341L\375:\013Z\375:\007g\375:\324s\375:s\200\375:\345\214\375:*\231\375:B\245\375:.\261\375:\356\274\375:\202\310\375:\353\323\375:)\337\375:=\352\375:&\365\375:\346\377\375:|\n\376:\352\024\376:/\037\376:K)\376:@3\376:\r=\376:\264F\376:3P\376:\214Y\376:\277b\376:\315k\376:\265t\376:x}\376:\027\206\376:\222\216\376:\351\226\376:\034\237\376:,\247\376:\032\257\376:\345\266\376:\216\276\376:\026\306\376:|\315\376:\302\324\376:\347\333\376:\353\342\376:\320\351\376:\225\360\376:;\367\376:\303\375\376:,\004\377:v\n\377:\243\020\377:\263\026\377:\245\034\377:{\"\377:4(\377:\322-\377:S3\377:\2728\377:\005>\377:5C\377:KH\377:HM\377:*R\377:\363V\377:\243[\377::`\377:\271d\377: i\377:om\377:\246q\377:\307u\377:\320y\377:\304}\377:\241\201\377:h\205\377:\031\211\377:\266\214\377:=\220\377:\260\223\377:\016\227\377:Y\232\377:\217\235\377:\263\240\377:\303\243\377:\300\246\377:\253\251\377:\204\254\377:J\257\377:\377\261\377:\243\264\377:5\267\377:\267\271\377:(\274\377:\211\276\377:\331\300\377:\032\303\377:L\305\377:o\307\377:\202\311\377:\207\313\377:~\315\377:f\317\377:A\321\377:\016\323\377:\315\324\377:\200\326\377:&\330\377:\277\331\377:L\333\377:\314\334\377:A\336\377:\252\337\377:\b\341\377:[\342\377:\243\343\377:\340\344\377:\023\346\377:;\347\377:Z\350\377:n\351\377:z\352\377:|\353\377:t\354\377:d\355\377:K\356\377:*\357\377:\001\360\377:\317\360\377:\225\361\377:T\362\377:\f\363\377:\274\363\377:e\364\377:\007\365\377:\242\365\377:7\366\377:\306\366\377:N\367\377:\321\367\377:M\370\377:\304\370\377:6\371\377:\242\371\377:\t\372\377:l\372\377:\311\372\377:\"\373\377:v\373\377:\306\373\377:\022\374\377:Y\374\377:\235\374\377:\335\374\377:\032\375\377:S\375\377:\210\375\377:\273\375\377:\352\375\377:\026\376\377:@\376\377:g\376\377:\213\376\377:\255\376\377:\314\376\377:\352\376\377:\005\377\377:\036\377\377:5\377\377:J\377\377:^\377\377:p\377\377:\200\377\377:\217\377\377:\235\377\377:\251\377\377:\264\377\377:\277\377\377:\310\377\377:\320\377\377:\327\377\377:\335\377\377:\343\377\377:\350\377\377:\354\377\377:\357\377\377:\363\377\377:\365\377\377:\370\377\377:\371\377\377:\373\377\377:\374\377\377:\375\377\377:\376\377\377:\377\377\377:\377\377\377:\377\377\377:\000\000\000;\000\000\000;\000\000\000;\000\000\000;\000\000\000;\000\000\000;\000\000\000;\000\000\000;"
	.size	qconst_val_06bb8666ee9fe671798233f777a83e73, 4096

	.type	qconst_val_06feb3b276aa6ec2febfc13385057c43,@object # @qconst_val_06feb3b276aa6ec2febfc13385057c43
	.p2align	2, 0x0
qconst_val_06feb3b276aa6ec2febfc13385057c43:
	.ascii	"\377\377\177?\332\017\3119\326\017{?Z(H>\277yl?\205\035\304>:\315T?\277N\016?-\3634?\270\0265?\363$\016?'\351T?\244\300\303>\374\214l?(cG>\244\031{?\234\377\177?\2711b;<\350z?\330<K>s,l?\275\220\305>3]T?\265\365\016?\273d4?\236\2445?\217}\r?\211XU?\325L\302>\222\331l?\020ND>}@{?\233\376\177?u\240\325;\006\300z?\331PN>\224\336k?{\003\307>\252\354S?S\234\017?\332\3253?\02426?\324\325\f?g\307U?\216\330\300>\226%m?\1778A>\273f{?\375\374\177?\305\023\035<7\227z?ZdQ>%\220k?\276u\310>\236{S?\231B\020?\212F3?\032\2776?\302-\f?\3025V?\320c\277>\bqm?v\">>^\214{?\301\372\177?\357VO<\314mz?ZwT>$Ak?\205\347\311>\020\nS?\205\350\020?\313\2662?\257K7?Y\205\013?\231\243V?\235\356\275>\347\273m?\371\013;>f\261{?\346\367\177?\314\314\200<\307Cz?\327\211W>\221\361j?\320X\313>\377\227R?\031\216\021?\236&2?\323\3277?\233\334\n?\353\020W?\364x\274>4\006n?\b\3657>\322\325{?n\364\177?\322\355\231<(\031z?\317\233Z>n\241j?\236\311\314>m%R?R3\022?\004\2261?\206c8?\2063\n?\270}W?\326\002\273>\356On?\246\3354>\243\371{?X\360\177?x\016\263<\356\355y?@\255]>\272Pj?\3559\316>Y\262Q?1\330\022?\373\0041?\307\3568?\035\212\t?\001\352W?F\214\271>\024\231n?\324\3051>\331\034|?\244\353\177?\260.\314<\032\302y?)\276`>v\377i?\275\251\317>\303>Q?\266|\023?\206s0?\225y9?^\340\b?\304UX?C\025\270>\250\341n?\224\255.>s?|?R\346\177?jN\345<\255\225y?\207\316c>\241\255i?\r\031\321>\255\312P?\340 \024?\244\341/?\362\003:?K6\b?\002\301X?\316\235\266>\250)o?\351\224+>qa|?b\340\177?\227m\376<\245hy?X\336f>=[i?\334\207\322>\025VP?\256\304\024?UO/?\333\215:?\344\213\007?\272+Y?\351%\265>\025qo?\324{(>\324\202|?\325\331\177?\023\306\013=\003;y?\233\355i>H\bi?)\366\323>\376\340O?!h\025?\232\274.?R\027;?*\341\006?\354\225Y?\224\255\263>\356\267o?Wb%>\233\243|?\251\322\177?\005U\030=\310\fy?N\374l>\303\264h?\363c\325>ekO?7\013\026?s).?U\240;?\0346\006?\230\377Y?\3204\262>4\376o?tH\">\306\303|?\340\312\177?\231\343$=\363\335x?n\np>\257`h?:\321\326>M\365N?\361\255\026?\341\225-?\344(<?\274\212\005?\276hZ?\237\273\260>\345Cp?,.\037>U\343|?y\302\177?\306q1=\204\256x?\372\027s>\f\fh?\374=\330>\266~N?NP\027?\344\001-?\000\261<?\t\337\004?\\\321Z?\000B\257>\002\211p?\203\023\034>I\002}?u\271\177?\207\377==}~x?\361$v>\331\266g?9\252\331>\237\007N?M\362\027?|m,?\2478=?\0043\004?t9[?\365\307\255>\212\315p?y\370\030>\240 }?\322\257\177?\322\214J=\333Mx?O1y>\030ag?\360\025\333>\t\220M?\357\223\030?\252\330+?\331\277=?\256\206\003?\005\241[?\177M\254>\177\021q?\021\335\025>[>}?\222\245\177?\241\031W=\241\034x?\024=|>\307\ng?\037\201\334>\364\027M?35\031?mC+?\226F>?\006\332\002?\016\b\\?\237\322\252>\336Tq?M\301\022>z[}?\264\232\177?\352\245c=\316\352w?=H\177>\351\263f?\307\353\335>`\237L?\030\326\031?\307\255*?\336\314>?\016-\002?\217n\\?UW\251>\250\227q?.\245\017>\374w}?9\217\177?\2501p=a\270w?e)\201>|\\f?\345U\337>N&L?\236v\032?\270\027*?\260R??\305\177\001?\211\324\\?\243\333\247>\336\331q?\266\210\f>\342\223}?\037\203\177?\321\274|=\\\205w?[\256\202>\200\004f?z\277\340>\277\254K?\305\026\033?@\201)?\f\330??-\322\000?\3729]?\211_\246>~\033r?\350k\t>,\257}?iv\177?\257\243\204=\276Qw?\0003\204>\367\253e?\204(\342>\2622K?\215\266\033?_\352(?\362\\@?E$\000?\343\236]?\t\343\244>\211\\r?\305N\006>\332\311}?\024i\177?\244\350\212=\210\035w?U\267\205>\341Re?\002\221\343>'\270J?\364U\034?\026S(?a\341@?\034\354\376>C\003^?#f\243>\377\234r?O1\003>\352\343}?\"[\177?C-\221=\271\350v?V;\207>=\371d?\365\370\344>\037=J?\373\364\034?e\273'?YeA?\021\217\375>\032g^?\330\350\241>\336\334r?\210\023\000>^\375}?\223L\177?\210q\227=R\263v?\004\277\210>\013\237d?Z`\346>\233\301I?\241\223\035?M#'?\332\350A?i1\374>h\312^?)k\240>(\034s?\345\352\371=6\026~?f=\177?p\265\235=S}v?^B\212>MDd?1\307\347>\232EI?\3461\036?\316\212&?\343kB?&\323\372>,-_?\030\355\236>\334Zs?\037\256\363=q.~?\234-\177?\367\370\243=\273Fv?c\305\213>\001\351c?x-\351>\035\311H?\311\317\036?\350\361%?t\356B?It\371>g\217_?\244n\235>\372\230s?\303p\355=\017F~?4\035\177?\031<\252=\214\017v?\021H\215>*\215c?0\223\352>$LH?Jm\037?\233X%?\215pC?\321\024\370>\030\361_?\317\357\233>\202\326s?\3242\347=\020]~?/\f\177?\322~\260=\305\327u?h\312\216>\3050c?X\370\353>\260\316G?i\n ?\351\276$?.\362C?\300\264\366>>R`?\232p\232>s\023t?W\364\340=ts~?\214\372~?\035\301\266=f\237u?gL\220>\325\323b?\356\\\355>\300PG?%\247 ?\321$$?VsD?\027T\365>\333\262`?\006\361\230>\316Ot?O\265\332=;\211~?L\350~?\370\002\275=pfu?\r\316\221>Yvb?\361\300\356>V\322F?~C!?T\212#?\004\364D?\327\362\363>\355\022a?\023q\227>\222\213t?\300u\324=e\236~?o\325~?_D\303=\343,u?YO\223>Q\030b?a$\360>pSF?t\337!?r\357\"?9tE?\000\221\362>tra?\303\360\225>\277\306t?\2565\316=\362\262~?\365\301~?M\205\311=\276\362t?K\320\224>\276\271a?=\207\361>\021\324E?\006{\"?+T\"?\364\363E?\224.\361>o\321a?\027p\224>U\001u?\035\365\307=\343\306~?\336\255~?\277\305\317=\002\270t?\340P\226>\237Za?\204\351\362>7TE?3\026#?\200\270!?5sF?\223\313\357>\340/b?\017\357\222>T;u?\020\264\301=5\332~?)\231~?\260\005\326=\257|t?\031\321\227>\365\372`?5K\364>\344\323D?\374\260#?q\034!?\374\361F?\376g\356>\305\215b?\254m\221>\274tu?\214r\273=\353\354~?\330\203~?\036E\334=\305@t?\364P\231>\301\232`?P\254\365>\027SD?`K$?\000\200 ?HpG?\326\003\355>\036\353b?\360\353\217>\214\255u?\2250\265=\004\377~?\352m~?\003\204\342=E\004t?p\320\232>\002:`?\323\f\367>\321\321C?_\345$?+\343\037?\030\356G?\034\237\353>\354Gc?\333i\216>\305\345u?-\356\256=\177\020\177?^W~?]\302\350=.\307s?\215O\234>\270\330_?\275l\370>\022PC?\370~%?\363E\037?nkH?\3209\352>-\244c?m\347\214>f\035v?Z\253\250=\\!\177?6@~?(\000\357=\201\211s?J\316\235>\345v_?\016\314\371>\333\315B?+\030&?Y\250\036?H\350H?\364\323\350>\341\377c?\252d\213>oTv?\037h\242=\2351\177?q(~?_=\365=>Ks?\245L\237>\210\024_?\306*\373>,KB?\367\260&?]\n\036?\246dI?\210m\347>\n[d?\220\341\211>\341\212v?\177$\234=@A\177?\017\020~?\376y\373=d\fs?\236\312\240>\241\261^?\342\210\374>\005\310A?]I'?\000l\035?\210\340I?\216\006\346>\245\265d?!^\210>\272\300v?\177\340\225=EP\177?\020\367}?\001\333\000>\365\314r?4H\242>1N^?b\346\375>fDA?[\341'?B\315\034?\355[J?\005\237\344>\263\017e?]\332\206>\373\365v?#\234\217=\256^\177?u\335}?\264\370\003>\357\214r?f\305\243>7\352]?FC\377>P\300@?\362x(?#.\034?\325\326J?\3606\343>4ie?GV\205>\244*w?nW\211=xl\177?=\303}?\026\026\007>TLr?3B\245>\265\205]?\306O\000?\304;@?!\020)?\244\216\033?AQK?N\316\341>'\302e?\337\321\203>\264^w?e\022\203=\245y\177?h\250}?$3\n>$\013r?\231\276\246>\252 ]?\232\375\000?\300\266??\350\246)?\304\356\032?/\313K?\"e\340>\215\032f?%M\202>,\222w?\025\232y=4\206\177?\370\214}?\334O\r>_\311q?\231:\250>\027\273\\?\037\253\001?G1??F=*?\206N\032?\237DL?j\373\336>drf?\033\310\200>\013\305w?\306\016m=&\222\177?\352p}?>l\020>\004\207q?1\266\251>\374T\\?SX\002?W\253>?;\323*?\347\255\031?\221\275L?*\221\335>\256\311f?\202\205~>Q\367w?\345\202`=z\235\177?AT}?G\210\023>\024Dq?a1\253>X\356[?7\005\003?\362$>?\306h+?\353\f\031?\0056M?`&\334>i g?1z{>\376(x?y\366S=1\250\177?\3736}?\364\243\026>\217\000q?'\254\254>-\207[?\313\261\003?\027\236=?\350\375+?\217k\030?\372\255M?\017\273\332>\225vg?Fnx>\022Zx?\213iG=J\262\177?\031\031}?E\277\031>v\274p?\202&\256>{\037[?\r^\004?\310\026=?\240\222,?\326\311\027?p%N?7O\331>3\314g?\301au>\215\212x?\"\334:=\305\273\177?\232\372|?6\332\034>\310wp?r\240\257>A\267Z?\375\t\005?\004\217<?\355&-?\277'\027?h\234N?\330\342\327>B!h?\245Tr>n\272x?EN.=\242\304\177?\200\333|?\310\364\037>\2062p?\365\031\261>\201NZ?\234\265\005?\313\006<?\320\272-?K\205\026?\337\022O?\365u\326>\302uh?\364Fo>\267\351x?\375\277!=\341\314\177?\312\273|?\366\016#>\260\354o?\f\223\262>:\345Y?\347`\006?\037~;?GN.?z\342\025?\327\210O?\215\b\325>\262\311h?\2578l>e\030y?Q1\025=\203\324\177?x\233|?\300(&>F\246o?\264\013\264>l{Y?\340\013\007?\377\364:?S\341.?M?\025?P\376O?\242\232\323>\022\035i?\330)i>zFy?I\242\b=\207\333\177?\212z|?#B)>H_o?\355\203\265>\030\021Y?\206\266\007?lk:?\363s/?\303\233\024?GsP?4,\322>\343oi?q\032f>\365sy?\332%\370<\355\341\177?\000Y|?\036[,>\266\027o?\266\373\266>?\246X?\330`\b?e\3419?&\0060?\336\367\023?\276\347P?E\275\320>$\302i?|\nc>\327\240y?\210\006\337<\265\347\177?\3336|?\256s/>\221\317n?\016s\270>\340:X?\326\n\t?\354V9?\356\2270?\235S\023?\265[Q?\325M\317>\325\023j?\374\371_>\036\315y?\255\346\305<\340\354\177?\032\024|?\323\2132>\330\206n?\365\351\271>\373\316W?\177\264\t?\001\3148?H)1?\002\257\022?*\317Q?\345\335\315>\365dj?\361\350\\>\313\370y?X\306\254<l\361\177?\275\360{?\211\2435>\215=n?i`\273>\221bW?\323]\n?\244@8?5\2721?\f\n\022?\036BR?vm\314>\205\265j?^\327Y>\336#z?\231\245\223<[\365\177?\305\314{?\317\2728>\256\363m?i\326\274>\243\365V?\322\006\013?\325\2647?\264J2?\274d\021?\220\264R?\211\374\312>\204\005k?D\305V>WNz?\374\bu<\254\370\177?2\250{?\243\321;>=\251m?\365K\276>/\210V?|\257\013?\224(7?\305\3322?\023\277\020?\200&S?\037\213\311>\361Tk?\246\262S>5xz?/\306B<^\373\177?\004\203{?\004\350>>9^m?\013\301\277>8\032V?\317W\f?\343\2336?hj3?\020\031\020?\356\227S?8\031\310>\316\243k?\206\237P>y\241z?\352\202\020<s\375\177?:]{?\356\375A>\242\022m?\2535\301>\274\253U?\313\377\f?\301\0166?\235\3713?\264r\017?\331\bT?\326\246\306>\032\362k?\344\213M>\"\312z?\231~\274;\352\376\177?\3266{?a\023E>z\306l?\324\251\302>\275<U?q\247\r?/\2015?b\2104?\000\314\016?AyT?\3723\305>\323?l?\304wJ>1\362z?\321\355/;\304\377\177?"
	.size	qconst_val_06feb3b276aa6ec2febfc13385057c43, 4096

	.type	qconst_val_1cbe3c6f36da1689e6f306c983ea7555,@object # @qconst_val_1cbe3c6f36da1689e6f306c983ea7555
	.p2align	2, 0x0
qconst_val_1cbe3c6f36da1689e6f306c983ea7555:
	.ascii	">\264\344;\t\221\363;\213\262\001<; \n<$\032\023<`\251\034<\246\327&<K\2571<P;=<o\207I<#\240V<\267\222d<Ums<\210\237\201<\374\013\212<\223\004\223<i\222\234<1\277\246<?\225\261<\223\037\275<\344i\311<\254\200\326<5q\344<\246I\363<\210\214\001=\277\367\t=\006\357\022=v{\034=\300\246&=7{1=\332\003==^LI=;aV=\271Od=\374%s=\212y\201=\206\343\211=|\331\222=\205d\234=R\216\246=3a\261=%\350\274=\333.\311=\316A\326=A.\344=W\002\363=\217f\001>O\317\t>\365\303\022>\230M\034>\347u&>2G1>s\314<>^\021I>e\"V>\316\fd>\267\336r>\227S\201>\034\273\211>q\256\222>\2576\234>\201]\246>5-\261>\306\260\274>\344\363\310>\001\003\326>`\353\343>\035\273\362>\242@\001?\353\246\t?\361\230\022?\310\037\034?\035E&?<\0231?\035\225<?o\326H?\242\343U?\366\311c?\210\227r?\257-\201?\275\222\211?s\203\222?\345\b\234?\276,\246?G\371\260?xy\274?\376\270\310?G\304\325?\222\250\343?\370s\362?\300\032\001@\222~\t@\371m\022@\006\362\033@b\024&@V\3370@\327]<@\221\233H@\361\244U@3\207c@nPr@\323\007\201@kj\211@\202X\222@*\333\233@\t\374\245@h\305\260@:B\274@)~\310@\240\205\325@\330e\343@\350,\362@\350\364\000AFV\tA\016C\022AQ\304\033A\264\343%A~\2530A\242&<A\305`HASfUA\202DcAh\trA\001\342\200A$B\211A\235-\222A{\255\233Ac\313\245A\231\221\260A\r\013\274AfC\310A\nG\325A2#\343A\355\345\361A\034\317\000B\005.\tB0\030\022B\251\226\033B\025\263%B\266w0B|\357;B\n&HB\307'UB\346\001cBw\302qB;\274\200B\351\031\211B\305\002\222B\332\177\233B\313\232\245B\330]\260B\357\323\273B\263\b\310B\210\b\325B\237\340\342B\007\237\361B[\251\000C\320\005\tC^\355\021C\017i\033C\204\202%C\375C0Cg\270;C`\353GCM\351TC]\277bC\233{qC\177\226\200C\272\361\210C\371\327\221CGR\233CAj\245C'*\260C\342\234\273C\022\316\307C\027\312\324C \236\342C5X\361C\246\203\000D\247\335\bD\230\302\021D\202;\033D\001R%DT\0200Da\201;D\310\260GD\346\252TD\347|bD\3244qD\317p\200D\227\311\210D:\255\221D\301$\233D\3059\245D\205\366\257D\345e\273D\202\223\307D\271\213\324D\264[\342Dx\021\361D\373]\000E\211\265\bE\340\227\021E\002\016\033E\215!%E\271\334/ElJ;EAvGE\221lTE\205:bE\"\356pE*K\200E\177\241\210E\210\202\221EH\367\232EX\t\245E\361\302\257E\370.\273E\003Y\307EmM\324E[\031\342E\320\312\360E[8\000Fx\215\bF3m\021F\220\340\032F&\361$F.\251/F\207\023;F\312;GFN.TF7\370aF\204\247pF\217%\200Fsy\210F\342W\221F\334\311\232F\371\330\244Fn\217\257F\033\370\272F\226\036\307F3\017\324F\026\327\341F=\204\360F\306\022\000Gre\bG\223B\021G+\263\032G\316\300$G\261u/G\262\334:Ge\001GG\035\360SG\373\265aG\373`pG\000\000\200G"
	.size	qconst_val_1cbe3c6f36da1689e6f306c983ea7555, 1024

	.type	qconst_val_4426e94de9b6cb704c7c77d490a49ef6,@object # @qconst_val_4426e94de9b6cb704c7c77d490a49ef6
	.p2align	2, 0x0
qconst_val_4426e94de9b6cb704c7c77d490a49ef6:
	.ascii	"\000\000\200?\000\000\000\000\000\000\200?\000\000\000\000\000\000\200?\000\000\000\000\000\000\200?\000\000\000\000\000\000\200?\000\000\000\000\000\000\200?\000\000\000\000\000\000\200?\000\000\000\000\021\373\177?\220\016I<C\354\177?\260\n\311<\227\323\177?,\303\026=\017\261\177?0\373H=\253\204\177?t+{=mN\177?\005\251\226=X\016\177?\200\266\257=C\354\177?\260\n\311<\017\261\177?0\373H=mN\177?\005\251\226=m\304~?6\275\310=$\023~?s\262\372=\254:}?\203@\026>(;|?\242\020/>\227\323\177?,\303\026=mN\177?\005\251\226=\260p~?.\274\341=\254:}?\203@\026>\315\254{?\317n;>\235\307y?\023\\`>\305\213w?\300}\202>\017\261\177?0\373H=m\304~?6\275\310=\254:}?\203@\026>\276\024{?\302\305G>\370Sx?\314\317x>\013\372t?1\240\224>\b\tq?\324|\254>\253\204\177?t+{=$\023~?s\262\372=\315\254{?\317n;>\370Sx?\314\317x>\335\013t?\206\240\232>\236\330n?*D\270><\277h?A6\325>mN\177?\005\251\226=\254:}?\203@\026>\235\307y?\023\\`>\013\372t?1\240\224>\236\330n?*D\270>\330kg?\200\350\332>\005\276^?']\374>X\016\177?\200\266\257=(;|?\242\020/>\305\213w?\300}\202>\b\tq?\324|\254><\277h?A6\325>\005\276^?']\374>I\030S?\315\323\020?m\304~?6\275\310=\276\024{?\302\305G>\013\372t?1\240\224>^\203l?\025\357\303>\230\305a?\352Z\361>1\333T?\3329\016?\003\344E?\231g\"?\260p~?.\274\341=\235\307y?\023\\`>R\023r?\022\217\246>\330kg?\200\350\332>j\362Y?\202K\006?\022\321I?\321\177\035?#:7?\311\3102?$\023~?s\262\372=\370Sx?\314\317x>\236\330n?*D\270>\230\305a?\352Z\361>=MQ?*h\023?\371\256=?J\353+?V6'?p\330A?\314\253}?\206\317\t>\007\272v?\223\216\210>\fKk?S\271\311>\032\224[?=\234\003?e\336G?\313\366\037?\273\2050?Bh9?\331\366\025?\037zO?\254:}?\203@\026>\013\372t?1\240\224>\330kg?\200\350\332>1\333T?\3329\016?\371\256=?J\353+?\231g\"?\003\344E?=\234\003?\032\224[?\311\277|?\266\253\">G\024s?\345\232\240>Z<c?\273\313\353>\002\237M?\300\177\030?\311\3102?#:7?*h\023?=MQ?O\222\340>\210\017f?(;|?\242\020/>\b\tq?\324|\254>\005\276^?']\374>\003\344E?\231g\"?V6'?p\330A?=\234\003?\032\224[?*D\270>\236\330n?\315\254{?\317n;>\236\330n?*D\270>j\362Y?\202K\006?\371\256=?J\353+?\306\002\033?\370\273K?u3\346>Y\252d?\"\232\216>\306\336u?\276\024{?\302\305G>^\203l?\025\357\303>1\333T?\3329\016?\363\0045?\363\0045?\3329\016?1\333T?\025\357\303>^\203l?\302\305G>\276\024{?\002sz?\001\025T>\247\tj?\312{\317>\037zO?\331\366\025?J\353+?\371\256=?\344\347\000?S-]?\345\232\240>G\024s?.\274\341=\260p~?\235\307y?\023\\`>\330kg?\200\350\332>\022\321I?\321\177\035?\231g\"?\003\344E?u3\346>Y\252d?\314\317x>\370Sx?\260\n\311<C\354\177?\230\022y?\177\232l>Y\252d?u3\346>\000\342C?%\322$?\300\177\030?\002\237M?S\271\311>\fKk?\242\020/>(;|?t+{\275\253\204\177?\370Sx?\314\317x>\230\305a?\352Z\361>\371\256=?J\353+?\3329\016?1\333T?\324|\254>\b\tq?6\275\310=m\304~?\203@\026\276\254:}?\305\213w?\300}\202>\005\276^?']\374>#:7?\311\3102?=\234\003?\032\224[?\"\232\216>\306\336u?\260\n\311<C\354\177?\177\232l\276\230\022y?\007\272v?\223\216\210>\032\224[?=\234\003?\273\2050?Bh9?\352Z\361>\230\305a?\023\\`>\235\307y?0\373H\275\017\261\177?\345\232\240\276G\024s?\306\336u?\"\232\216>SHX?\233\365\b?\025\224)?g\307??\200\350\332>\330kg?\266\253\">\311\277|?s\262\372\275$\023~?S\271\311\276\fKk?\013\372t?1\240\224>1\333T?\3329\016?\231g\"?\003\344E?\025\357\303>^\203l?6\275\310=m\304~?\302\305G\276\276\024{?\352Z\361\276\230\305a?\335\013t?\206\240\232>=MQ?*h\023?\306\002\033?\370\273K?\324|\254>\b\tq?,\303\026=\227\323\177?\223\216\210\276\007\272v?k\232\013\277\345\225V?G\024s?\345\232\240>\002\237M?\300\177\030?*h\023?=MQ?1\240\224>\013\372t?\260\n\311\274C\354\177?\324|\254\276\b\tq?\321\177\035\277\022\321I?R\023r?\022\217\246>\022\321I?\321\177\035?k\232\013?\345\225V?\314\317x>\370Sx?\200\266\257\275X\016\177?\312{\317\276\247\tj?\336;.\277;\217;?\b\tq?\324|\254>\003\344E?\231g\"?=\234\003?\032\224[?\302\305G>\276\024{?\203@\026\276\254:}?\352Z\361\276\230\305a?\371\256=\277J\353+?s\365o?\357c\262>p\330A?V6'?\313\340\366>!F`?\203@\026>\254:}?\001\025T\276\002sz?\233\365\b\277SHX?\370\273K\277\306\002\033?\236\330n?*D\270>\371\256=?J\353+?u3\346>Y\252d?6\275\310=m\304~?\223\216\210\276\007\272v?\300\177\030\277\002\237M?SHX\277\233\365\b?\223\262m?J\035\276>Bh9?\273\2050?A6\325><\277h?0\373H=\017\261\177?\022\217\246\276R\023r?V6'\277p\330A?Z<c\277\273\313\353>^\203l?\025\357\303>\363\0045?\363\0045?\025\357\303>^\203l?21\215$\000\000\200?\025\357\303\276^\203l?\363\0045\277\363\0045?^\203l\277\025\357\303>\fKk?S\271\311>\273\2050?Bh9?\357c\262>s\365o?0\373H\275\017\261\177?O\222\340\276\210\017f?p\330A\277V6'?\335\013t\277\206\240\232>\247\tj?\312{\317>J\353+?\371\256=?\345\232\240>G\024s?6\275\310\275m\304~?']\374\276\005\276^?\002\237M\277\300\177\030?\235\307y\277\023\\`><\277h?A6\325>V6'?p\330A?\"\232\216>\306\336u?\203@\026\276\254:}?k\232\013\277\345\225V?SHX\277\233\365\b?\314\253}\277\206\317\t>\330kg?\200\350\332>\231g\"?\003\344E?\314\317x>\370Sx?\302\305G\276\276\024{?\300\177\030\277\002\237M?\230\305a\277\352Z\361>\017\261\177\2770\373H=\210\017f?O\222\340>\321\177\035?\022\321I?\001\025T>\002sz?\314\317x\276\370Sx?%\322$\277\000\342C?\247\tj\277\312{\317>\227\323\177\277,\303\026\275Y\252d?u3\346>\300\177\030?\002\237M?\242\020/>(;|?1\240\224\276\013\372t?\273\2050\277Bh9?\b\tq\277\324|\254>$\023~\277s\262\372\275Z<c?\273\313\353>*h\023?=MQ?\206\317\t>\314\253}?\324|\254\276\b\tq?;\217;\277\336;.?\007\272v\277\223\216\210>\002sz\277\001\025T\276\230\305a?\352Z\361>\3329\016?1\333T?6\275\310=m\304~?\025\357\303\276^\203l?\003\344E\277\231g\"?\276\024{\277\302\305G>\013\372t\2771\240\224\276!F`?\313\340\366>\233\365\b?SHX?t+{=\253\204\177?\200\350\332\276\330kg?\037zO\277\331\366\025?$\023~\277s\262\372=\223\262m\277J\035\276\276\005\276^?']\374>=\234\003?\032\224[?\260\n\311<C\354\177?\352Z\361\276\230\305a?SHX\277\233\365\b?\017\261\177\2770\373H=Y\252d\277u3\346\276S-]?\344\347\000?']\374>\005\276^?\220\016I\274\021\373\177?=\234\003\277\032\224[?!F`\277\313\340\366>C\354\177\277\260\n\311\274j\362Y\277\202K\006\277\032\224[?=\234\003?\352Z\361>\230\305a?0\373H\275\017\261\177?\3329\016\2771\333T?\330kg\277\200\350\332>m\304~\2776\275\310\275\002\237M\277\300\177\030\277j\362Y?\202K\006?u3\346>Y\252d?\200\266\257\275X\016\177?\300\177\030\277\002\237M?\223\262m\277J\035\276>(;|\277\242\020/\276g\307?\277\025\224)\277SHX?\233\365\b?\200\350\332>\330kg?s\262\372\275$\023~?\231g\"\277\003\344E?G\024s\277\345\232\240>\370Sx\277\314\317x\276\273\2050\277Bh9\277\345\225V?k\232\013?\312{\317>\247\tj?\266\253\"\276\311\277|?J\353+\277\371\256=?\305\213w\277\300}\202>G\024s\277\345\232\240\276\313\366\037\277e\336G\2771\333T?\3329\016?\025\357\303>^\203l?\302\305G\276\276\024{?\363\0045\277\363\0045?\276\024{\277\302\305G>^\203l\277\025\357\303\276\3329\016\2771\333T\277I\030S?\315\323\020?*D\270>\236\330n?\177\232l\276\230\022y?\371\256=\277J\353+?\314\253}\277\206\317\t>Y\252d\277u3\346\276\313\340\366\276!F`\277=MQ?*h\023?\324|\254>\b\tq?\223\216\210\276\007\272v?\003\344E\277\231g\"?mN\177\277\005\251\226=\032\224[\277=\234\003\277\312{\317\276\247\tj\277\037zO?\331\366\025?\345\232\240>G\024s?\206\240\232\276\335\013t?\002\237M\277\300\177\030?\021\373\177\277\220\016I<=MQ\277*h\023\277\022\217\246\276R\023r\277\002\237M?\300\177\030?1\240\224>\013\372t?\324|\254\276\b\tq?1\333T\277\3329\016?\017\261\177\2770\373H\275\003\344E\277\231g\"\277\314\317x\276\370Sx\277\370\273K?\306\002\033?\223\216\210>\007\272v?J\035\276\276\223\262m?\032\224[\277=\234\003?\260p~\277.\274\341\275Bh9\277\273\2050\277\266\253\"\276\311\277|\277\022\321I?\321\177\035?\314\317x>\370Sx?\312{\317\276\247\tj?\230\305a\277\352Z\361>(;|\277\242\020/\276J\353+\277\371\256=\277\005\251\226\275mN\177\277e\336G?\313\366\037?\023\\`>\235\307y?O\222\340\276\210\017f?\330kg\277\200\350\332>\230\022y\277\177\232l\276\321\177\035\277\022\321I\277\220\016I<\021\373\177\277\003\344E?\231g\"?\302\305G>\276\024{?\352Z\361\276\230\305a?^\203l\277\025\357\303>\013\372t\2771\240\224\276\3329\016\2771\333T\2776\275\310=m\304~\277\000\342C?%\322$?\242\020/>(;|?\344\347\000\277S-]?\b\tq\277\324|\254>s\365o\277\357c\262\276']\374\276\005\276^\277\317n;>\315\254{\277p\330A?V6'?\203@\026>\254:}?\233\365\b\277SHX?\013\372t\2771\240\224>\247\tj\277\312{\317\276\200\350\332\276\330kg\277\223\216\210>\007\272v\277g\307??\025\224)?s\262\372=$\023~?\315\323\020\277I\030S?\370Sx\277\314\317x>Z<c\277\273\313\353\276*D\270\276\236\330n\277\357c\262>s\365o\277\371\256=?J\353+?6\275\310=m\304~?\300\177\030\277\002\237M?\276\024{\277\302\305G>\032\224[\277=\234\003\2771\240\224\276\013\372t\277\200\350\332>\330kg\277;\217;?\336;.?\005\251\226=mN\177?\313\366\037\277e\336G?\254:}\277\203@\026>I\030S\277\315\323\020\277\023\\`\276\235\307y\277\344\347\000?S-]\277Bh9?\273\2050?0\373H=\017\261\177?V6'\277p\330A?m\304~\2776\275\310=\022\321I\277\321\177\035\277\203@\026\276\254:}\277*h\023?=MQ\277#:7?\311\3102?\260\n\311<C\354\177?\336;.\277;\217;?\017\261\177\2770\373H=g\307?\277\025\224)\277\005\251\226\275mN\177\277%\322$?\000\342C\277"
	.size	qconst_val_4426e94de9b6cb704c7c77d490a49ef6, 3584

	.type	qconst_val_4508d82b016da9edab0dc19b3e9b358e,@object # @qconst_val_4508d82b016da9edab0dc19b3e9b358e
	.p2align	2, 0x0
qconst_val_4508d82b016da9edab0dc19b3e9b358e:
	.ascii	"\017\f\37032\203\2135v\272A6\342\313\2756&\317\0347\213 j7\365f\2437?d\3317\270\177\0138;\027.8\357rT8`\214~8-.\2268r\355\2568\233\177\3118\334\337\3458{\004\0029\237\372\0219G\317\"9&\17749\255\006G9\020bZ9?\215n9\364\301\2019\271\240\2149\200\340\2279\266~\2439\246x\2579t\313\2739\"t\3109\215o\3259k\272\3429SQ\3609\2640\3769n*\006:\374\\\r:\t\256\024:\212\033\034:d\243#:pC+:w\3712:6\303::]\236B:\223\210J:v\177R:\232\200Z:\216\211b:\331\227j:\002\251r:\213\272z:\373d\201:cj\205:Al\211:Yi\215:t`\221:^P\225:\3477\231:\347\025\235::\351\240:\305\260\244:tk\250:>\030\254:#\266\257:+D\263:m\301\266:\n-\272:0\206\275:\032\314\300:\021\376\303:k\033\307:\216#\312:\356\025\315:\017\362\317:\204\267\322:\357e\325:\003\375\327:\201|\332:<\344\334:\0254\337:\376k\341:\366\213\343:\016\224\345:b\204\347:!]\351:\205\036\353:\325\310\354:g\\\356:\233\331\357:\340@\361:\254\222\362:\203\317\363:\361\367\364:\213\f\366:\357\r\367:\301\374\367:\254\331\370:c\245\371:\233`\372:\017\f\373:|\250\373:\2436\374:G\267\374:)+\375:\r\223\375:\267\357\375:\345A\376:Y\212\376:\315\311\376:\373\000\377:\2260\377:NY\377:\315{\377:\266\230\377:\247\260\377:5\304\377:\357\323\377:[\340\377:\365\351\377:3\361\377:\177\366\377:;\372\377:\276\374\377:T\376\377:@\377\377:\272\377\377:\356\377\377:\376\377\377:\000\000\000;"
	.size	qconst_val_4508d82b016da9edab0dc19b3e9b358e, 512

	.type	qconst_val_721f1a510e58fc84ad411140de49cd6a,@object # @qconst_val_721f1a510e58fc84ad411140de49cd6a
	.p2align	2, 0x0
qconst_val_721f1a510e58fc84ad411140de49cd6a:
	.ascii	"\261\377\177?\306\017I;7\355z?O\332J>$6l?\\b\305>;kT?\333\340\016?\217v4?\347\2225?\201\222\r?\244JU?U{\302>\007\320l?\271\260D>\253;{?\005\347\177?z*\342<C\233y?\203lc>\344\267i?*\353\320>7\331P?_\f\024?\346\363/?\254\3629?\222K\b?\241\263X?\303\314\266>\260 o?\004\370+>:]|?\343\246\177?\016\210U=\321\"x?\244\333{>\231\025g?\301S\334>\375&M?\017!\031?\033V+?\3055>?\237\357\002?4\373[?\001\002\253>zLq?\312$\023>\336W}?T?\177?\371\354\234=\033\204v?\367\021\212>\254Od?]\232\347>!UI?\"\036\036?\343\235&?\211[B?\367\376\372>\333 _?\337\034\237>\016Ss?\300u\364=r+~?i\260~?\267\375\316=b\277t?\322 \226>\212fa?C\275\362>9dE?\323\002#?\373\313!?TcF?\373\367\357>\032$b?5\037\223>\0354u?9|\302=\324\327~?8\372}?Ew\000>\353\324r?\207\030\242>\246Z^?\273\272\375>\341TA?a\316'?\037\341\034?\207LJ?\376\313\344>y\004e?\332\n\207>[\357v?\264d\220=\351\\\177?\335\034}?\340[\031>\001\305p?<\367\255>y,[?\211H\004?\270'=?\017\200,?\022\336\027?\211\026N?\271|\331>\207\301g?Z\303u>\206\204x?\325m<=\236\272\177?z\030|?\324(2>\370\217n?\036\273\271>\177\334W?N\237\t?e\3358?\"\0271?\232\303\022?\302\300Q?\352\013\316>\331Zj?\032K]>^\363y?i\352\257<\343\360\177?"
	.size	qconst_val_721f1a510e58fc84ad411140de49cd6a, 512

	.type	__blood_rt_tls.0,@object        # @__blood_rt_tls.0
	.local	__blood_rt_tls.0
	.comm	__blood_rt_tls.0,8,16
	.section	".note.GNU-stack","",@progbits
	.text
