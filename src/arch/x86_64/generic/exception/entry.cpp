#include "../../src/generic/lib/flanterm/src/flanterm.h"
#include <x86_64/exception.h>
#include <sec/memory.hpp>
#include <kernel.hpp>
#include <debug.hpp>
#include <stdio.h>

extern struct flanterm_context *flantermctx;
extern void TraceStackTrace(unsigned int MaxFrames);

static inline uint64_t read_cr2(void) {
	uint64_t value;
	__asm__ volatile ("mov %0, cr2" : "=r"(value));
	return value;
}

// SMAP helper
#define PF_PRESENT  (1ULL << 0)
#define PF_WRITE    (1ULL << 1)
#define PF_USER     (1ULL << 2)
#define PF_RSVD     (1ULL << 3)
#define PF_INSTR    (1ULL << 4)
#define PF_PK       (1ULL << 5)

#define RFLAGS_AC   (1ULL << 18)
#define CR4_SMAP    (1ULL << 21)

static bool is_smap_violation(struct interrupt_frame* frame) {
    uint64_t cr2 = read_cr2();
    uint64_t error = frame->errorcode;
    uint64_t cr4;

    asm volatile("mov %0, cr4" : "=r"(cr4));

    // Protection violation, not a non-present page.
    if (!(error & PF_PRESENT))
        return false;

    // Must originate from supervisor mode.
    if (error & PF_USER)
        return false;

    // SMAP must be enabled.
    if (!(cr4 & CR4_SMAP))
        return false;

    // AC must be clear.
    if (frame->rflags & RFLAGS_AC)
        return false;

    // Must be a canonical lower-half address.
    if (cr2 > 0x00007FFFFFFFFFFFULL)
        return false;

    // Must be a user-accessible mapping.
    if (!security::memory::range_is_user(cr2, 1))
        return false;

    return true;
}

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

extern "C" void debug_shell_enter(struct interrupt_frame *frame);
extern void print_logo(void);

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
	if (frame->exception_code == 14) {
		printf("CR2:	 0x%lx\n", read_cr2());
		if (is_smap_violation(frame)) {
			printf("SMAP Violation!\n");
		}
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

	debug::hexdump(fxsave, 512);

	TraceStackTrace(10);

	// Print some advice based on the issue
	if (frame->exception_code == 2) {
		printf("An issue occurred with hardware! Please reboot, if this issue persists please bring it to the device manufacturer or troubleshoot the harding causing the NMI.\n");
	}

	debug_shell_enter(frame);

	printf("\nSystem halted.\n");

	for (;;) {
		__asm("hlt");
	}

	__builtin_unreachable();
}