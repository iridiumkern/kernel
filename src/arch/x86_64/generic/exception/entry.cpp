#include "../../src/generic/lib/flanterm/src/flanterm.h"
#include <libdebug/hexdump.hpp>
#include <kernel.hpp>
#include <stdint.h>
#include <stdio.h>

struct interrupt_frame {
	uint64_t exception_code;
	uint64_t errorcode;
	uint64_t rip;
	uint64_t cs;
	uint64_t rflags;

	// Priv change
	uint64_t rsp;
	uint64_t ss;
};

struct gpr_state {
    uint64_t r15;
    uint64_t r14;
    uint64_t r13;
    uint64_t r12;
    uint64_t r11;
    uint64_t r10;
    uint64_t r9;
    uint64_t r8;
    uint64_t rdi;
    uint64_t rsi;
    uint64_t rbp;
    uint64_t rdx;
    uint64_t rcx;
    uint64_t rbx;
    uint64_t rax;
};

// Borrowed from the x86_64 schedarch.h shit lmao
typedef struct fxsave_area_t {
	uint16_t fcw;
	uint16_t fsw;
	uint8_t ftw;
	uint8_t reserved0;
	uint16_t fop;
	uint64_t fip;
	uint64_t fdp;
	uint32_t mxcsr;
	uint32_t mxcsr_mask;
	uint8_t st[8][16];
	uint8_t xmm[16][16];
	uint8_t reserved1[96];
} __attribute__((packed, aligned(16))) fxsave_area_t;

extern struct flanterm_context *flantermctx;

static const char* decode_exception(uint64_t exception) {
	switch (exception) {
	    case 0: return "DIVERR"; // Division error
	    case 1: return "DBG"; // Debug
	    case 2: return "NMI"; // NMI
	    case 3: return "BRKPNT"; // Breakpoint
	    case 4: return "OVRFLW"; // Overflow
	    case 5: return "BNDRGEEXC"; // Bound Range Exceeded
	    case 6: return "OPCODE"; // Invalid Opcode
	    case 7: return "DEVNAVAIL"; // Device not available
	    case 8: return "DBLFLT"; // Double Fault
	    case 9: return "CPSGOV"; // Coprocessor Segment Overrun
	    case 10: return "TSS"; // Invalid TSS
	    case 11: return "SEGNP"; // Segment not present
	    case 12: return "SSF"; // Stack Segment Fault
	    case 13: return "GPF"; // General Protection fault
	    case 14: return "PGF"; // Page Fault
	    case 16: return "FPE"; // Floating Point Exception
	    case 17: return "ALGCHK"; // Alignment Check
	    case 18: return "MACHK"; // Machine Check
	    case 19: return "SIMDFPE"; // SIMD Floating Point Exception
	    case 20: return "VRTEXC"; // Virtualization Exception
	    case 21: return "CTRLPE"; // Control Protection Exception
	    case 28: return "HYPINJ"; // Hypervisor Injection
	    case 29: return "VMMCOM"; // VMM Communication Exception
	    case 30: return "SECURE"; // Security Exception
	    default: return "RSRVD"; // Reserved
	}
}

extern "C" void exception_handler(struct interrupt_frame *frame, struct gpr_state *gprs, struct fxsave_state *fxsave) {
	__asm("cli");
	if (frame->exception_code == 1) {
		// Debug, returns for now
		__asm("sti");
		return;
	}

	flanterm_set_text_bg(flantermctx, 4, false);
	flanterm_clear(flantermctx, true);

	print_logo();

	printf("Iridium %s\n", MAJORVER "." MINORVER "-" GIT_HASH " (" GIT_BRANCH ")");
	printf("Exception:  %s (%lu)\n", decode_exception(frame->exception_code), frame->exception_code);
	printf("Error code: %lu\n", frame->errorcode);
	printf("RIP:	 0x%lx\n", frame->rip);
	printf("CS:	 0x%lx\n", frame->cs);
	printf("RFLAGS:	 0x%lx\n", frame->rflags);
	if (frame->cs & 0x03) {
		printf("RSP:	 0x%lx\n", frame->rsp);
		printf("SS:	 0x%lx\n", frame->ss);
	}

	// Dump the GPRs & the raw hex of the FXSave state (cant be bothered to setup its decoding rn)
	printf("GPRs:");
	printf("  RAX: 0x%016lx\n", gprs->rax);
	printf("  RBX: 0x%016lx\n", gprs->rbx);
	printf("  RCX: 0x%016lx\n", gprs->rcx);
	printf("  RDX: 0x%016lx\n", gprs->rdx);
	printf("  RBP: 0x%016lx\n", gprs->rbp);
	printf("  RSI: 0x%016lx\n", gprs->rsi);
	printf("  RDI: 0x%016lx\n", gprs->rdi);
	printf("  R8:  0x%016lx\n", gprs->r8);
	printf("  R9:  0x%016lx\n", gprs->r9);
	printf("  R10: 0x%016lx\n", gprs->r10);
	printf("  R11: 0x%016lx\n", gprs->r11);
	printf("  R12: 0x%016lx\n", gprs->r12);
	printf("  R13: 0x%016lx\n", gprs->r13);
	printf("  R14: 0x%016lx\n", gprs->r14);
	printf("  R15: 0x%016lx\n", gprs->r15);
	printf("Hex dump of fxsave state:\n");
	debug::hexdump(fxsave, 512);

	// Print some advice based on the issue
	if (frame->exception_code == 2) {
		printf("An issue occurred with hardware! Please reboot, if this issue persists please bring it to the device manufacturer or troubleshoot the harding causing the NMI.\n");
	}

	printf("\nSystem halted.\n");

	for (;;) {
		__asm("hlt");
	}

	__builtin_unreachable();
}