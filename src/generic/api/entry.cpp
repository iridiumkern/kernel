#include <abstractions.hpp>
#include <sec/memory.hpp>
#include <sec/random.hpp>
#include <scheduler.hpp>
#include <panic.hpp>
#include <stdint.h>
#include <vfs.hpp>

using namespace security::memory;

#ifdef __x86_64__
#define CPUID_7_EBX_SMAP (1U << 20)

static inline bool cpu_has_smap(void) {
	uint32_t eax, ebx, ecx, edx;

	__asm("cpuid" : "=a"(eax), "=b"(ebx), "=c"(ecx), "=d"(edx) : "a"(7), "c"(0));

	return (ebx & CPUID_7_EBX_SMAP) != 0;
}
#endif

static inline void usermemoryacc(void) {
	#ifdef __x86_64__
	if (cpu_has_smap()) __asm("stac" ::: "memory");
	#endif
}

static inline void usermemorylock(void) {
	#ifdef __x86_64__
	if (cpu_has_smap()) __asm("clac" ::: "memory");
	#endif
}

static uint64_t spawn_proc_from_fs(uint64_t fsid, uint64_t path_addr) {
	static const size_t SPAWN_PATH_MAX = 512;

	if (path_addr == 0 || path_addr > UINTPTR_MAX - SPAWN_PATH_MAX)
		return (uint64_t)-1;

	if (!range_is_mapped(path_addr, SPAWN_PATH_MAX) || !range_is_user(path_addr, SPAWN_PATH_MAX))
		return (uint64_t)-1;

	usermemoryacc();

	const char *uptr = (const char *)(uintptr_t)path_addr;
	bool has_nul = false;
	char kpath[512];

	for (size_t i = 0; i < SPAWN_PATH_MAX; i++) {
		char ch = uptr[i];
		kpath[i] = ch;
		if (ch == '\0') {
			has_nul = true;
			break;
		}
	}

	usermemorylock();

	if (!has_nul)
		return (uint64_t)-1;

	process_t *proc = addproc();
	if (proc == NULL)
		return (uint64_t)-1;

	thread_t *thrd = addthrd(proc->pid);
	if (thrd == NULL) {
		delproc(proc->pid);
		return (uint64_t)-1;
	}

	// Hook loader using (fsid, kpath, proc, thrd) here.
	(void)fsid;
	(void)kpath;

	return proc->pid;
}

extern "C" uint64_t apisyscall(uint64_t arg1, uint64_t arg2, uint64_t arg3, uint64_t arg4, uint64_t arg5, uint64_t arg6) {
	uint64_t ret = 0;
	(void)arg5;
	(void)arg6;
	// VFS stuff
	if (arg1 == 0) {
		if (arg2 == 0) {
			// Open File
			// Arg3 is the string to open
			// Arg4 is the Filesystem ID
			usermemoryacc();
			uint64_t fd = 0;

			if (vfs::open(&fd, (const char*)arg3, arg4))
				ret = fd;
			else
				ret = 0;
			usermemorylock();
		} else if (arg2 == 1) {
			// Read File
			// Arg3 is the file descriptor
			// Arg4 is the buffer
			// Arg5 is the buffer length
			usermemoryacc();
			ret = vfs::read(arg3, (void*)arg4, arg5);
			usermemorylock();
		} else if (arg2 == 2) {
			// Write file
			// Arg3 is the file descriptor
			// Arg4 is the buffer
			// Arg5 is the buffer length
			usermemoryacc();
			ret = vfs::write(arg3, (void*)arg4, arg5, true);
			usermemorylock();
		} else if (arg2 == 3) {
			// Closes a file descriptor
			ret = vfs::close(arg3);
		} else if (arg2 == 4) {
			// Arg3 is the path
			// Arg4 is the fsid
			usermemoryacc();
			ret = vfs::makefile((const char*)arg3, arg4);
			usermemorylock();
		} else if (arg2 == 5) {
			// Arg3 is the path
			// Arg4 is the fsid
			usermemoryacc();
			ret = vfs::makefolder((const char*)arg3, arg4);
			usermemorylock();
		} else if (arg2 == 6) {
			// Arg3 is the path
			// Arg4 is the fsid
			usermemoryacc();
			ret = vfs::destroyfile((const char*)arg3, arg4);
			usermemorylock();
		} else if (arg2 == 7) {
			// Arg3 is the path
			// Arg4 is the fsid
			usermemoryacc();
			ret = vfs::destroyfolder((const char*)arg3, arg4);
			usermemorylock();
		}
	} else if (arg1 == 1) {
		// Input/Output
		if (arg2 == 0) {
			// Fetch keyboard input, non blocking, returns \0 if no key is inputted.
			ret = arch_abstractors::getchar();
		}
	} else if (arg1 == 2) {
		/*
		This is INTENDED for general cryptography
		I might add in more stuff later I guess but its just CSPRNG rn
		-- APixelDev 2026-11-28
		*/

		if (arg2 == 0) {
			// CSPRNG call.
			// Arg3 is 64 bytes of RWU memory.
			uint8_t *buffer = (uint8_t*)arg3;
			if (!range_is_mapped(arg3, 64) || !range_is_write(arg3, 64) || !range_is_user(arg3, 64)) {
				ret = false;
				goto endfunc;
			}
			usermemoryacc();
			ret = security::crypto::csprng_getrand(buffer);
			usermemorylock();
		}
	} else if (arg1 == 3) {
		// Process Management
		// Spawn(PID)
		// Spawn(Thread)
		// Going to add in code to exit threads but thats for later.
		// It would also need a middle man between this function and the api.S code.
		// Though the middle man would be intentionally small.
		
		if (arg2 == 0) {
			// Spawns a new process, pass it the FSID and the file path to launch.
			// Arg3 is the FSID
			// Arg4 is a 512byte (max) string.
			// Arg4 should be NULL terminated, however its checked if the 512bytes are allocated first.
			usermemoryacc();
			ret = spawn_proc_from_fs(arg3, arg4);
			usermemorylock();
		} else if (arg2 == 1) {
			// Spawns a thread.
			// Pass it the Instruction Pointer and the Stack Pointer
			// Arg3 Instruction Pointer
			// Arg4 Stack Pointer
			// Returns True/False value.

			usermemoryacc();
			// Gets current PID to add the new thread to.
			thread_t* curthrd = get_current_thread();
			if (curthrd == NULL) {
				usermemorylock();
				kpanic("Userland is running, but there is no current thread ??");
			}
			thread_t* newthrd = addthrd(curthrd->owner->pid);
			if (newthrd == NULL) {
				ret = false;
				usermemorylock();
				goto endfunc;
			}

			// Sets up the actual thread data
			newthrd->instruction_ptr = arg3;
			newthrd->stack_ptr = arg4;
			newthrd->state = THREAD_READY;
			ret = true;
			usermemorylock();
		}
	}

	endfunc:
	return ret;
}