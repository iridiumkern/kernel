#include <scheduler.hpp>
#include <stdlib.hpp>
#include <stdbool.h>
#include <panic.hpp>
#include <string.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __x86_64__
#include <x86_64/schedarch.hpp>
#endif

static const uint64_t REAP_INTERVAL_TICKS = 500;

static process_t *rootproc = NULL;
static process_t *nextproc = NULL;
static thread_t *current_thread = NULL;

static uint64_t pid_counter = 0;
static uint64_t tid_counter = 0;
static uint64_t taskcount = 0;
static uint64_t ticks_since_reap = 0;

bool setcurthrd(thread_t *thrd) {
	if (thrd == NULL)
		return false;

	current_thread = thrd;
	return true;
}

static uint64_t getpid(void) {
	return pid_counter++;
}

static uint64_t gettid(void) {
	return tid_counter++;
}

process_t *findproc(uint64_t pid) {
	process_t *proc = rootproc;

	while (proc != NULL) {
		if (proc->pid == pid)
			return proc;

		proc = proc->next;
	}

	return NULL;
}

thread_t *findthrd(process_t *proc, uint64_t tid) {
	if (proc == NULL)
		return NULL;

	thread_t *thread = proc->threads;

	while (thread != NULL) {
		if (thread->tid == tid)
			return thread;

		thread = thread->next;
	}

	return NULL;
}

static bool proc_has_live_threads(process_t *proc) {
	if (proc == NULL)
		return false;

	thread_t *thread = proc->threads;
	while (thread != NULL) {
		if (thread->state != THREAD_DEAD && thread->enabled)
			return true;
		thread = thread->next;
	}

	return false;
}

static void free_thread_struct(thread_t *thread) {
	if (thread == NULL)
		return;

	if (thread->archdata != NULL) {
		free(thread->archdata);
		thread->archdata = NULL;
	}

	free(thread);
}

static void unlink_and_free_proc(process_t *proc) {
	if (proc == NULL)
		return;

	process_t *cur = rootproc;
	process_t *prev = NULL;

	while (cur != NULL) {
		if (cur == proc) {
			if (prev == NULL)
				rootproc = cur->next;
			else
				prev->next = cur->next;

			if (nextproc == cur) {
				nextproc = cur->next;
				if (nextproc == NULL)
					nextproc = rootproc;
			}

			thread_t *thread = cur->threads;
			while (thread != NULL) {
				thread_t *next = thread->next;
				free_thread_struct(thread);
				thread = next;
			}

			free(cur);

			if (taskcount > 0)
				taskcount--;

			if (taskcount == 0)
				nextproc = NULL;

			return;
		}

		prev = cur;
		cur = cur->next;
	}
}

static void sched_reap_dead_tasks(void) {
	process_t *proc = rootproc;
	process_t *prev_proc = NULL;

	while (proc != NULL) {
		process_t *next_proc = proc->next;

		thread_t *thread = proc->threads;
		thread_t *prev_thrd = NULL;

		while (thread != NULL) {
			thread_t *next_thrd = thread->next;

			if (thread->state == THREAD_DEAD && thread != current_thread) {
				if (proc->nexthread == thread->tid) {
					if (next_thrd != NULL)
						proc->nexthread = next_thrd->tid;
					else if (prev_thrd != NULL)
						proc->nexthread = prev_thrd->tid;
					else
						proc->nexthread = 0;
				}

				if (prev_thrd == NULL)
					proc->threads = next_thrd;
				else
					prev_thrd->next = next_thrd;

				free_thread_struct(thread);
			} else {
				prev_thrd = thread;
			}

			thread = next_thrd;
		}

		bool current_in_proc = (current_thread != NULL && current_thread->owner == proc);
		if (proc->threads == NULL && !current_in_proc) {
			if (prev_proc == NULL)
				rootproc = next_proc;
			else
				prev_proc->next = next_proc;

			if (nextproc == proc) {
				nextproc = next_proc;
				if (nextproc == NULL)
					nextproc = rootproc;
			}

			free(proc);

			if (taskcount > 0)
				taskcount--;

			if (taskcount == 0)
				nextproc = NULL;
		} else {
			prev_proc = proc;
		}

		proc = next_proc;
	}
}

void sched_on_tick(void) {
	ticks_since_reap++;
	if (ticks_since_reap >= REAP_INTERVAL_TICKS) {
		ticks_since_reap = 0;
		sched_reap_dead_tasks();
	}
}

thread_t *schedule(void) {
	if (rootproc == NULL || taskcount == 0) {
		current_thread = NULL;
		kpanic("scheduler: no tasks or processes remaining");
	}

	if (current_thread != NULL &&
		current_thread->state == THREAD_RUNNING) {
		current_thread->state = THREAD_READY;
	}

	process_t *proc = nextproc;
	if (proc == NULL)
		proc = rootproc;

	process_t *start = proc;

	while (proc != NULL) {
		if (proc->threads != NULL) {
			thread_t *thread = findthrd(proc, proc->nexthread);
			if (thread == NULL)
				thread = proc->threads;

			thread_t *startthread = thread;

			while (thread != NULL) {
				if (thread->enabled &&
					thread->state == THREAD_READY) {

					if (thread->next != NULL)
						proc->nexthread = thread->next->tid;
					else
						proc->nexthread = proc->threads->tid;

					nextproc = proc->next;
					if (nextproc == NULL)
						nextproc = rootproc;

					thread->state = THREAD_RUNNING;
					current_thread = thread;

					return thread;
				}

				thread = thread->next;
				if (thread == NULL)
					thread = proc->threads;

				if (thread == startthread)
					break;
			}
		}

		proc = proc->next;
		if (proc == NULL)
			proc = rootproc;

		if (proc == start)
			break;
	}

	current_thread = NULL;
	kpanic("scheduler: no runnable thread available");
	return NULL;
}

thread_t *get_current_thread(void) {
	return current_thread;
}

process_t *addproc(void) {
	process_t *proc = (process_t*)malloc(sizeof(process_t));

	if (proc == NULL)
		return NULL;

	proc->pid = getpid();
	proc->nexthread = 0;
	proc->threads = NULL;
	proc->next = NULL;

	if (rootproc == NULL) {
		rootproc = proc;
		nextproc = proc;
		taskcount++;
		return proc;
	}

	process_t *last = rootproc;
	while (last->next != NULL)
		last = last->next;

	last->next = proc;
	taskcount++;

	return proc;
}

bool delproc(uint64_t pid) {
	process_t *proc = findproc(pid);
	if (proc == NULL)
		return false;

	bool current_in_proc = (current_thread != NULL && current_thread->owner == proc);
	if (current_in_proc) {
		thread_t *t = proc->threads;
		while (t != NULL) {
			t->state = THREAD_DEAD;
			t->enabled = false;
			t = t->next;
		}
		return true;
	}

	unlink_and_free_proc(proc);
	return true;
}

thread_t *addthrd(uint64_t pid) {
	process_t *proc = findproc(pid);

	if (proc == NULL)
		return NULL;

	thread_t *thread = (thread_t*)malloc(sizeof(thread_t));

	if (thread == NULL)
		return NULL;

	thread->state = THREAD_BLOCKED;
	thread->tid = gettid();
	thread->instruction_ptr = 0;
	thread->stack_ptr = 0;
	thread->enabled = true;
	#ifdef __x86_64__
	thread->archdata = malloc(sizeof(regs_thread_state_t));
	if (thread->archdata == NULL) {
		free(thread);
		kpanic("OOM!");
	}
	memset(thread->archdata, 0, sizeof(regs_thread_state_t));
	#else
	#error SET THIS UP FOR YOUR ARCHITECTURE!
	#endif
	thread->next = NULL;
	thread->owner = proc;

	if (proc->threads == NULL) {
		proc->threads = thread;
		proc->nexthread = thread->tid;
		return thread;
	}

	thread_t *last = proc->threads;
	while (last->next != NULL)
		last = last->next;

	last->next = thread;

	return thread;
}

bool delthrd(uint64_t pid, uint64_t tid) {
	process_t *proc = findproc(pid);
	if (proc == NULL)
		return false;

	thread_t *thread = findthrd(proc, tid);
	if (thread == NULL)
		return false;

	thread->state = THREAD_DEAD;
	thread->enabled = false;

	if (!proc_has_live_threads(proc)) {
		bool current_in_proc = (current_thread != NULL && current_thread->owner == proc);
		if (!current_in_proc) {
			unlink_and_free_proc(proc);
		}
	}

	return true;
}