#pragma once

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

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

#ifdef __cplusplus
}
#endif