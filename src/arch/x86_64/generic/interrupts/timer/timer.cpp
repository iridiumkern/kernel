#include <x86_64/schedarch.hpp>
#include <x86_64/apic.hpp>
#include "x86_64/vmm.hpp"
#include <scheduler.hpp>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

static uint64_t ticks = 0;
static uint8_t slice_ticks = 0;
static bool need_resched = false;

uint64_t get_ticks(void) {
	return ticks;
}

extern "C" void lapic_timer_drv(regs_frame_t *frame, fxsave_area_t *fxsave) {
	ticks++;
	slice_ticks++;
	sched_on_tick();

	if (slice_ticks >= 5) {
		need_resched = true;
		slice_ticks = 0;
	}

	if (need_resched && (frame->cs & 0x03)) {
		need_resched = false;

		thread_t *prev = get_current_thread();
		if (prev && prev->archdata) {
			regs_thread_state_t *prev_state = (regs_thread_state_t *)prev->archdata;
			memcpy(&prev_state->frame, frame, sizeof(regs_frame_t));
			memcpy(&prev_state->fxsave, fxsave, sizeof(fxsave_area_t));
		}

		thread_t *next = schedule();
		if (next && next->archdata) {
			regs_thread_state_t *next_state = (regs_thread_state_t *)next->archdata;
			if (next_state->frame.rip == 0 && next->instruction_ptr != 0) {
				next_state->frame.rip = next->instruction_ptr;
				next_state->frame.rsp = next->stack_ptr;
				next_state->frame.cs = frame->cs;
				next_state->frame.ss = frame->ss;
				next_state->frame.rflags = 0x202;
				memset(&next_state->fxsave, 0, sizeof(fxsave_area_t));
				uint8_t *raw = (uint8_t *)&next_state->fxsave;
				raw[0] = 0x7F;
				raw[1] = 0x03;
				raw[24] = 0x80;
				raw[25] = 0x1F;
			}

			memcpy(frame, &next_state->frame, sizeof(regs_frame_t));
			memcpy(fxsave, &next_state->fxsave, sizeof(fxsave_area_t));

			if (next->owner && next->owner->process_paging_struct) {
				write_cr3(next->owner->process_paging_struct);
			}
		}
	}

	lapic_eoi();
}

extern "C" void schedyield(regs_frame_t *frame, fxsave_area_t* fxsave) {
	sched_on_tick();
	if (frame->cs & 0x03) {
		thread_t *current = get_current_thread();
		if (current) {
			// Save current thread state
			regs_thread_state_t *state = (regs_thread_state_t *)current->archdata;
			memcpy(&state->frame, frame, sizeof(regs_frame_t));
			memcpy(&state->fxsave, fxsave, sizeof(fxsave_area_t));
		}
		// Run the next task
		thread_t *next = schedule();
		if (next) {
			regs_thread_state_t *state = (regs_thread_state_t *)next->archdata;
			if (state->frame.rip == 0 && next->instruction_ptr != 0) {
				state->frame.rip = next->instruction_ptr;
				state->frame.rsp = next->stack_ptr;
				state->frame.cs = frame->cs;
				state->frame.ss = frame->ss;
				state->frame.rflags = 0x202;
			}
			memcpy(frame, &state->frame, sizeof(regs_frame_t));
			memcpy(fxsave, &state->fxsave, sizeof(fxsave_area_t));
			write_cr3(next->owner->process_paging_struct);
		}
	}
}