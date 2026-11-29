#include <string.h>
#include <stdint.h>

// This is expected to be provided by every architectures libc impl
extern uint64_t syscall(uint64_t arg1, uint64_t arg2, uint64_t arg3, uint64_t arg4, uint64_t arg5, uint64_t arg6);

void putchar(const char c) {
	syscall(0, 2, 0, (uint64_t)&c, 1, 0);
}

void puts(const char* str) {
	syscall(0, 2, 0, (uint64_t)str, (uint64_t)strlen(str), 0);
}

char getchar(void) {
	char c = '\0';
	while (c == '\0') {
		c = syscall(1, 0, 0, 0, 0, 0);
	}

	return c;
}

// Threading test!
void printa() {
	while (1) {
		putchar('A');
		__asm("int $0x71");
	}
}

void printb() {
	while (1) {
		putchar('B');
		__asm("int $0x71");
	}
}

__attribute__((noreturn)) void _start(void) {
	puts("Hello from PID0!\n");
	// Open file
	uint64_t fd = syscall(0, 0, (uint64_t)"kernelinfo/test.log", 0, 0, 0);
	char buf[512] = {'\0'};

	// Read file into buffer
	syscall(0, 1, fd, (uint64_t)buf, 512, 0);

	// Print out buffer
	puts(buf);

	// Zero the buffer
	memset(buf, 0, 512);

	// Write a new string into the buffer
	memcpy(buf, "Hello, this file is being written to!\n", 39);

	// Write the buffer to the VFS
	syscall(0, 2, fd, (uint64_t)buf, 512, 0);

	// Zero the buffer
	memset(buf, 0, 512);

	// Read the file into the buffer
	syscall(0, 1, fd, (uint64_t)buf, 512, 0);

	if (buf[0] == '\0') {
		puts("BUF filled with nothing, file read or write must have failed!\n");
	}

	// Print out the buffer
	puts(buf);

	// Close the file
	syscall(0, 3, fd, 0, 0, 0);

	// Allocate a small stack for both.
	// Stack is only 512 bytes large.
	// Big enough for ts tho lol.
	uint8_t stacka[512] = {0};
	uint8_t stackb[512] = {0};

	syscall(3, 1, (uint64_t)printa, (uint64_t)(stacka + sizeof(stacka)), 0, 0);
	syscall(3, 1, (uint64_t)printb, (uint64_t)(stackb + sizeof(stackb)), 0, 0);

	for (;;)
		__asm__ volatile ("pause");
}