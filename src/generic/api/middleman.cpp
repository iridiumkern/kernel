#include <stdint.h>

extern "C" uint64_t apisyscall(uint64_t arg1, uint64_t arg2, uint64_t arg3, uint64_t arg4, uint64_t arg5, uint64_t arg6);

#ifdef __x86_64__
/**
 * @brief Saved register frame on kernel stack across an interrupt gate (x86-64).
 */
typedef struct regs_frame_t {
	uint64_t r15;
	uint64_t r14;
	uint64_t r13;
	uint64_t r12;
	uint64_t r11;
	uint64_t r10;
	uint64_t r9;     // arg6
	uint64_t r8;     // arg5
	uint64_t rbp;
	uint64_t rdi;    // arg1
	uint64_t rsi;    // arg2
	uint64_t rdx;    // arg3
	uint64_t rcx;    // arg4
	uint64_t rbx;
	uint64_t rax;    // return

	uint64_t rip;
	uint64_t cs;
	uint64_t rflags;

	uint64_t rsp;
	uint64_t ss;
} regs_frame_t;
#endif

extern "C" void apisyscallmitm(void *frameptr) {
    #ifdef __x86_64__
    regs_frame_t *frame = (regs_frame_t*)frameptr;
    frame->rax = apisyscall(frame->rdi, frame->rsi, frame->rdx, frame->rcx, frame->r8, frame->r9);
    #endif
    return;
}