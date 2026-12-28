.macro isr_common
	# Save all 15 general-purpose registers.
	push rax
	push rbx
	push rcx
	push rdx
	push rbp
	push rsi
	push rdi
	push r8
	push r9
	push r10
	push r11
	push r12
	push r13
	push r14
	push r15

	# Preserve the GPR save area.
	mov rbx, rsp

	# Align stack to 16 bytes.
	and rsp, -16

	# Allocate 512-byte, 16-byte-aligned FXSAVE area.
	sub rsp, 512

	# Zero the 512-byte FXSAVE area before saving.
	push rdi
	push rcx
	xor eax, eax
	lea rdi, [rsp + 16]     # account for the 2 pushes above (or zero before pushing)
	mov ecx, 64             # 64 * 8 = 512 bytes
	rep stosq
	pop rcx
	pop rdi

	# Save x87, MMX, SSE state.
	fxsave64 [rsp]

	# Move in the interrupt frame, GPRs, and the FXSave area
	lea rdi, [rbx + 120]
	mov rsi, rbx
	mov rdx, rsp

	# Clear direction flag for C ABI.
	cld

	call exception_handler

	# Restore floating-point/SSE state.
	fxrstor64 [rsp]

	# Restore original GPR save area pointer.
	mov rsp, rbx

	# Restore all GPRs.
	pop r15
	pop r14
	pop r13
	pop r12
	pop r11
	pop r10
	pop r9
	pop r8
	pop rdi
	pop rsi
	pop rbp
	pop rdx
	pop rcx
	pop rbx
	pop rax
.endm

.macro isr_err_stub num
isr_stub_\num:
	push \num
	isr_common
	add rsp, 16
	iretq
.endm

.macro isr_no_err_stub num
isr_stub_\num:
	push 8675309
	push \num
	isr_common
	add rsp, 16
	iretq
.endm

.extern exception_handler

isr_no_err_stub 0
isr_no_err_stub 1
isr_no_err_stub 2
isr_no_err_stub 3
isr_no_err_stub 4
isr_no_err_stub 5
isr_no_err_stub 6
isr_no_err_stub 7
isr_err_stub	8
isr_no_err_stub 9
isr_err_stub	10
isr_err_stub	11
isr_err_stub	12
isr_err_stub	13
isr_err_stub	14
isr_no_err_stub 15
isr_no_err_stub 16
isr_err_stub	17
isr_no_err_stub 18
isr_no_err_stub 19
isr_no_err_stub 20
isr_no_err_stub 21
isr_no_err_stub 22
isr_no_err_stub 23
isr_no_err_stub 24
isr_no_err_stub 25
isr_no_err_stub 26
isr_no_err_stub 27
isr_no_err_stub 28
isr_no_err_stub 29
isr_err_stub	30
isr_no_err_stub 31

.section .data.rel.ro, "aw", @progbits
.align 8
.global isr_stub_table
isr_stub_table:
.irp n,0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31
	.quad isr_stub_\n
.endr