// What comes to the processor from outside: its interrupt, and the timers and events of the voices. Begin with
// c_processor::handle_interrupt and c_processor::start_timer.
// @flags /O1 /Oi /Ob1
#include "dsound_lib.h"

extern dword *g_encoder_guard;                 // a word in the encoder's memory that has this value until something overwrites it
enum { encoder_guard_value = 0xcccccc };

BOOLEAN __stdcall processor_take_interrupts(void *context);

extern KINTERRUPT g_processor_interrupt;

// Handles an interrupt for the kernel. True if it was the processor's; the kernel asks because devices may share an interrupt.
// @retail 0x37f28c
BOOLEAN __stdcall processor_interrupt(PKINTERRUPT, void *context)
{
	return (BOOLEAN)((c_processor *)context)->handle_interrupt();
}

// Does what cannot wait: lets the front end go on, and starts the encoder again after an error. What concerns the voices is left
// to the deferred procedure. Returns 1 if the interrupt was the processor's, else 0.
// @retail 0x37f1f0
dword c_processor::handle_interrupt()
{
	dword state = APU(INTERRUPTS);
	dword ours = state & INTERRUPT_ANY;
	if (ours)
	{
		APU(INTERRUPTS) = state;
		interrupts |= state;
		if (state & INTERRUPT_FRONT_END)
			handle_front_end();
		if (state & INTERRUPT_ENCODER)
			restart_encoder();
		if (state & INTERRUPT_VOICES)
			KeInsertQueueDpc(&dpc, 0, 0);
		APU(INTERRUPTS);          // the value is not used; probably read so that the write above has reached the processor
	}
	return ours;
}

// Does for the kernel what the interrupt has left for later: the deferred procedure of the processor.
// @retail 0x37f0ac
void __stdcall processor_dpc(PKDPC, void *context, void *, void *)
{
	((c_processor *)context)->finish_interrupts();
}

// Moves the bits of the interrupts to where the deferred procedure looks. Runs with the interrupt held off. The result 1 means
// nothing here.
// @retail 0x37e911
BOOLEAN __stdcall processor_take_interrupts(void *context)
{
	c_processor *processor = (c_processor *)context;
	processor->taken_interrupts |= take_bits(&processor->interrupts);
	return 1;
}

// Lets the voices look at what they have played if an interrupt was about voices, and begins again until no more interrupts have
// come.
// @retail 0x37f010
void c_processor::finish_interrupts()
{
	for (;;)
	{
		KeSynchronizeExecution(&g_processor_interrupt, processor_take_interrupts, this);
		if (!(taken_interrupts & INTERRUPT_ANY))
			break;
		if (taken_interrupts & INTERRUPT_VOICES)
			poll_voices();
		taken_interrupts = 0;
	}
}

// Handles the method at which the front end has stopped, and lets the front end go on.
// @retail 0x37f0d3
void c_processor::handle_front_end()
{
	dword state = APU(FRONT_END);
	dword method = APU(TRAPPED_METHOD);
	dword value = APU(TRAPPED_VALUE);
	if ((state & FRONT_END_TRAPPED) == FRONT_END_TRAPPED)
		handle_trap(method & 0xffff, value);
	set_front_end(FRONT_END_STOP);
	set_front_end(FRONT_END_GO);
}

// Carries out a method, a command that the processor leaves to the library. There is one that counts, METHOD_VOICE_ENDED: the
// processor voice `value` has come to its end. All others are ignored.
// @retail 0x37f052
void c_processor::handle_trap(dword method, dword value)
{
	if (method == METHOD_VOICE_ENDED)
		voice_ended(value);
}

// Stops the processor when the console shuts down or restarts. From now on the methods that take the library's lock do nothing
// and fail.
// @retail 0x37ef49
void __stdcall processor_shut_down(PHAL_SHUTDOWN_REGISTRATION registration)
{
	c_processor *processor = CONTAINING_RECORD(registration, c_processor, shutdown);
	g_sound_shut_down = 1;
	processor->stop();
}

// Calls the voices whose time has come: what the kernel does when its timer has run out.
// @retail 0x37ef3d
void __stdcall processor_timer_dpc(PKDPC, void *context, void *, void *)
{
	((c_processor *)context)->run_timers();
}

// Calls the voices whose time has come, and sets the kernel's timer for the next one if there is one.
// @retail 0x37eb69
void c_processor::run_timers()
{
	c_irql_lock lock;
	s_voice_timer *next;
	while ((next = (s_voice_timer *)timers.next) != (s_voice_timer *)&timers)
	{
		LARGE_INTEGER now;
		KeQuerySystemTime(&now);
		if ((int64)next->time > now.QuadPart)
		{
			KeSetTimer(&timer, *(LARGE_INTEGER *)&next->time, &timer_dpc);
			break;
		}
		next->flags &= ~TIMER_WAITS;
		list_unlink(&next->entry);
		next->voice->handle(next->index, next->value);
	}
}

// Starts a timer, or puts one without a time, an event, into the list of events. True if it waits now, false if the time of a
// timer is 0 or has passed.
// @retail 0x37f245
long c_processor::start_timer(s_voice_timer *added)
{
	c_irql_lock lock;
	long waits;
	if (added->flags & TIMER_EVENT)
		waits = add_event(added);
	else
		waits = add_timer(added);
	if (waits)
		added->flags |= TIMER_WAITS;
	return waits;
}

// Puts a timer into the list, which is in the order of time. The time is a system time in units of 100 ns; a negative one counts
// from now. A timer that waits already gets the new time. False if the time is 0 or has passed.
// @retail 0x37f11a
long c_processor::add_timer(s_voice_timer *added)
{
	LARGE_INTEGER now;
	long waits;
	if (added->time)
	{
		KeQuerySystemTime(&now);
		if ((int64)added->time <= 0)
			added->time = now.QuadPart - added->time;
		if ((int64)added->time > now.QuadPart)
		{
			waits = 1;
			if (added->flags & TIMER_WAITS)
				cancel_timer(added);
			s_list *entry = timers.next;
			while (entry != &timers && (int64)((s_voice_timer *)entry)->time <= (int64)added->time)
				entry = entry->next;
			list_insert_before(entry, &added->entry);
			if (&added->entry == timers.next)
				KeSetTimer(&timer, *(LARGE_INTEGER *)&added->time, &timer_dpc);
		}
		else
			waits = 0;
	}
	else
		waits = 0;
	return waits;
}

// Puts an event into the list that run_events works off, if it does not stand there yet. Always true.
// @retail 0x37eae2
long c_processor::add_event(s_voice_timer *timer)
{
	if (!(timer->flags & TIMER_WAITS))
		list_insert_before(&events, &timer->entry);
	return 1;
}

// Cancels a timer or an event. Does nothing if it does not wait.
// @retail 0x37f068
void c_processor::cancel_timer(s_voice_timer *old)
{
	c_irql_lock lock;
	if (old->flags & TIMER_WAITS)
	{
		if (old->flags & TIMER_EVENT)
			list_unlink(&old->entry);
		else
			remove_timer(old);
	}
	old->flags &= ~TIMER_WAITS;
}

// Takes a timer out of the list. If it was the first one the kernel's timer is set for the next; if no timer is left it is stopped.
// @retail 0x37eb07
void c_processor::remove_timer(s_voice_timer *old)
{
	long first = &old->entry == timers.next;
	list_unlink(&old->entry);
	s_voice_timer *next = (s_voice_timer *)timers.next;
	if (&next->entry == &timers)
	{
		KeCancelTimer(&timer);
		KeRemoveQueueDpc(&timer_dpc);
	}
	else if (first)
		KeSetTimer(&timer, *(LARGE_INTEGER *)&next->time, &timer_dpc);
}

// Handles the events that wait. An event that repeats stays in the list and is handled again at the next call. Then checks
// whether the encoder's memory was overwritten, and if so starts both signal processors again.
// @retail 0x37ebeb
void c_processor::run_events()
{
	s_list due;
	LIST_INIT(due);
	{
		c_irql_lock lock;
		while (events.next != &events)
			list_move_to_tail(&due, events.next);
		s_voice_timer *event;
		while ((event = (s_voice_timer *)list_unlink(due.next)) != (s_voice_timer *)&due)
		{
			if (event->flags & TIMER_REPEATS)
				list_insert_before(&events, &event->entry);
			else
				event->flags &= ~TIMER_WAITS;
			lock.lower();
			event->voice->handle(event->index, event->value);
			lock.raise();
		}
	}
	if (*g_encoder_guard != encoder_guard_value)
		restart_signal_processors();
}
