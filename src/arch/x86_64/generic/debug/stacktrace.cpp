#include <x86_64/udis86.h>
#include <stdint.h>
#include <stdio.h>

struct stackframe {
	struct stackframe* rbp;
	uint64_t rip;
};

static void dump_code(uint64_t addr, uint64_t length) {
	if (length == 0) {
		printf("Length must be greater than 0!\n");
		return;
	}
	if (addr + length < addr) {
		printf("Range wraps around the address space!\n");
		return;
	}
	
	struct ud udinfo;
	ud_init(&udinfo);
	ud_set_mode(&udinfo, 64);
	ud_set_syntax(&udinfo, UD_SYN_INTEL);
	ud_set_pc(&udinfo, addr);
	ud_set_input_buffer(&udinfo, (const uint8_t *)addr, (size_t)length);
	
	while (ud_disassemble(&udinfo)) {
		if (ud_insn_mnemonic(&udinfo) == UD_Iinvalid) {
			printf("%016lx  %-30s  (bad)\n", (unsigned long)ud_insn_off(&udinfo), ud_insn_hex(&udinfo));
			continue;
		}
		printf("%016lx  %-30s  %s\n", (unsigned long)ud_insn_off(&udinfo), ud_insn_hex(&udinfo), ud_insn_asm(&udinfo));
	}
}

namespace debug {
	void StackTrace(unsigned int MaxFrames) {
		struct stackframe *stk;
		asm ("mov %0, rbp" : "=r"(stk) ::);
		printf("Stack trace:\n");
		for(unsigned int frame = 0; stk && frame < MaxFrames; ++frame) {
			// Unwind to previous stack frame
			printf("  0x%llx\n", stk->rip);
			dump_code(stk->rip, 16);
			stk = stk->rbp;
		}
	}
}