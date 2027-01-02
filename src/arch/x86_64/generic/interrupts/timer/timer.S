.globl lapic_stub
.extern timer_tick

lapic_stub:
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

	call timer_tick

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

	iretq