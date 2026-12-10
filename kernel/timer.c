// Timer Interrupt handler

#ifndef __DEBUG_timer
#undef DEBUG
#endif 

#include "types.h"
#include "param.h"
#include "hal/riscv.h"
#include "sbi.h"
#include "sync/spinlock.h"
#include "timer.h"
#include "printf.h"
#include "sched/proc.h"

#include "utils/debug.h"

struct spinlock tickslock;
uint64 ticks;

void timerinit() {
	initlock(&tickslock, "time");
	ticks = 0;

	#ifdef DEBUG
	printf("timerinit\n");
	#endif
}

void
set_next_timeout() {
	// NOTE: do not use sbi_xv6_get_timer() here.  It is a psicasbi
	// extension: under OpenSBI the call fails, and feeding its garbage
	// return value into sbi_set_timer() programs the timer in the past,
	// causing an endless storm of timer interrupts that freezes the
	// kernel right after the interrupts are enabled.  Read the time
	// directly and arm the timer relative to it instead.
	uint64 now = readtime();
	sbi_set_timer(now + INTERVAL);
}

void timer_tick() {
	if (cpuid() == 0) {
		ticks++;
		wakeup(&ticks);
	}
	set_next_timeout();
}
