#include <x86_64/schedarch.hpp>
#include <x86_64/apic.hpp>
#include "x86_64/vmm.hpp"
#include <scheduler.hpp>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

static uint64_t ticks = 0;

extern "C" void lapic_timer_drv(regs_frame_t *frame, fxsave_area_t* fxsave) {
	ticks++;
	sched_on_tick();
	if ((ticks % 5) == 0) {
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
	lapic_eoi();
}

extern "C" void schedyield(regs_frame_t *frame, fxsave_area_t* fxsave) {
	sched_on_tick();
	if ((ticks % 5) == 0) {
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
}