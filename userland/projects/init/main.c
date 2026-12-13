#include <stdbool.h>
#include <string.h>
#include <stdint.h>
#include <sched.h>
#include <stdio.h>

// This is expected to be provided by every architectures libc impl
extern uint64_t syscall(uint64_t arg1, uint64_t arg2, uint64_t arg3, uint64_t arg4, uint64_t arg5, uint64_t arg6);

void hexdump(const void *data, size_t len) {
	const uint8_t *p = (const uint8_t *)data;

	for (size_t i = 0; i < len; i += 16) {
		printf("%08X  ", (unsigned int)i);
		
		for (size_t j = 0; j < 16; j++) {
			if (i + j < len) {
				printf("%02X ", p[i + j]);
			} else {
				printf("   ");
			}
			if (j == 7) printf(" ");
		}
		
		printf(" |");
		
		for (size_t j = 0; j < 16 && i + j < len; j++) {
			uint8_t c = p[i + j];
			printf("%c", (c >= 0x20 && c <= 0x7e) ? c : '.');
		}

		printf("|\n");
	}
}

// Threading test!
void printa() {
	while (1) {
		putchar('A');
		yield();
	}
}

void printb() {
	while (1) {
		putchar('B');
		yield();
	}
}

uint64_t open(uint64_t fsid, const char* path) {
	return syscall(0, 0, (uint64_t)path, fsid, 0, 0);
}

bool read(uint64_t fd, uint8_t* buf, uint64_t bufsize) {
	return (bool)syscall(0, 1, fd, (uint64_t)buf, bufsize, 0);
}

bool write(uint64_t fd, uint8_t* buf, uint64_t bufsize) {
	return (bool)syscall(0, 2, fd, (uint64_t)buf, bufsize, 0);
}

bool close(uint64_t fd) {
	return (bool)syscall(0, 3, fd, 0, 0, 0);
}

bool makefile(const char* path, uint64_t fsid) {
	return (bool)syscall(0, 4, (uint64_t)path, fsid, 0, 0);
}

bool makefolder(const char* path, uint64_t fsid) {
	return (bool)syscall(0, 5, (uint64_t)path, fsid, 0, 0);
}

bool destroyfile(const char* path, uint64_t fsid) {
	return (bool)syscall(0, 6, (uint64_t)path, fsid, 0, 0);
}

bool destroyfolder(const char* path, uint64_t fsid) {
	return (bool)syscall(0, 7, (uint64_t)path, fsid, 0, 0);
}

// Buffer must be 64 bytes
bool secure_rand(uint8_t *buffer) {
	return (bool)syscall(2, 0, (uint64_t)buffer, 0, 0, 0);
}

__attribute__((noreturn)) void _start(void) {
	puts("Hello from PID0!\n");

	// Create kernelinfo/test2.log
	if (!makefolder("kernelinfo", 0)) {
		puts("Could not create folder!\n");
		while(1);
	}
	if (!makefile("kernelinfo/test2.log", 0)) {
		puts("Could not create file!\n");
		while(1);
	}

	// Open file
	uint64_t fd = open(0, "kernelinfo/test2.log");
	char buf[512] = {0};

	// Zero the buffer
	memset(buf, 0, 512);

	// Write a new string into the buffer
	memcpy(buf, "This is a new file! And a test log!\n", 37);

	// Write the buffer to the VFS
	write(fd, (uint8_t*)buf, 512);

	// Zero the buffer
	memset(buf, 0, 512);

	// Read the file into the buffer
	read(fd, (uint8_t*)buf, 512);

	if (buf[0] == '\0') {
		puts("BUF filled with nothing, file read or write must have failed!\n");
	}

	// Print out the buffer
	puts(buf);

	// Close the file
	close(fd);

	// Test the CSPRNG system call
	uint8_t randomdata[64] = {0};
	if (!secure_rand((uint8_t*)&randomdata)) {
		puts("Failed to get random data!\n");
		while(1);
	}
	printf("This is some random data from the kernel CSPRNG!\n");
	hexdump(randomdata, 64);

	// Allocate a small stack for both.
	// Stack is only 4096 bytes large.
	// Big enough for ts tho lol.
	uint8_t stacka[4096] = {0};
	uint8_t stackb[4096] = {0};

	syscall(3, 1, (uint64_t)printa, (uint64_t)(stacka + sizeof(stacka)), 0, 0);
	syscall(3, 1, (uint64_t)printb, (uint64_t)(stackb + sizeof(stackb)), 0, 0);

	yield();

	for (;;) {
		putchar('C');
		yield();
	}
}