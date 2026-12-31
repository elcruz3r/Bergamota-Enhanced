// turnip-oom-guard.s: runs each time tu_cs_begin_sub_stream has to hand out its stand-in stream (GPU memory ran out). Failures no more than 2 s apart that go on for over 3 s
// mean memory is not coming back: end the process, so that it starts again with none held, as the old crash did. A short shortage only loses its frames.
// In: w0 the error, kept. x8-x12 and v0 are free there. State: two words in __bss's unused tail (0xec7000), start and time of the last failure.
	.text
	.globl jaga
jaga:	mrs x8, cntvct_el0
	mrs x9, cntfrq_el0
	adrp x10, keadaan
	ldp x11, x12, [x10]
	sub x12, x8, x12
	cmp x12, x9, lsl #1
	csel x11, x8, x11, gt
	stp x11, x8, [x10]
	sub x11, x8, x11
	add x9, x9, x9, lsl #1
	cmp x11, x9
	b.gt 1f
	movi v0.2d, #0
	b kembali
1:	brk #0x3e3
