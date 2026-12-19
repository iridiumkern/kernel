#include <stdint.h>
#include <stdio.h>

struct stackframe {
	struct stackframe* rbp;
	uint64_t rip;
};

namespace debug {
	void StackTrace(unsigned int MaxFrames) {
		struct stackframe *stk;
		asm ("mov %0, rbp" : "=r"(stk) ::);
		printf("Stack trace:\n");
		for(unsigned int frame = 0; stk && frame < MaxFrames; ++frame) {
			// Unwind to previous stack frame
			printf("  0x%llx\n", stk->rip);
			stk = stk->rbp;
		}
	}
}