// Helper threads of the movie player: each thread runs the most urgent of its registered items once per period;
// items and threads can be locked, paused and removed, also two at a time.
// @flags /O2
#include "bink_lib.h"

u32 __stdcall WaitForSingleObject(void *handle, u32 time);
u32 __stdcall WaitForMultipleObjects(u32 count, void *const *handles, s32 all, u32 time);
s32 __stdcall CloseHandle(void *handle);
void *__stdcall CreateThread(void *security, u32 stack, u32 (__stdcall *start)(void *), void *parameter, u32 flags, u32 *id);
s32 __stdcall SetThreadPriority(void *thread, s32 priority);
u32 __stdcall SuspendThread(void *thread);
void *__stdcall CreateMutexA(void *security, s32 owned, const char *name);
void *__stdcall CreateEventA(void *security, s32 manual, s32 set, const char *name);
s32 __stdcall function_2d61cb(void *event);
s32 __stdcall function_2d62c4(void *mutex);
void __stdcall function_2d6426(u32 time);

#define WAIT_FOREVER 0xffffffff

// waits until both handles were signaled, in whichever order
static void wait_for_two_3e3d30(void *a, void *b)
{
	void *handles[2];

	if (a == 0)
	{
		if (b != 0)
			WaitForSingleObject(b, WAIT_FOREVER);
	}
	else if (b == 0)
		WaitForSingleObject(a, WAIT_FOREVER);
	else
	{
		handles[0] = a;
		handles[1] = b;
		switch (WaitForMultipleObjects(2, handles, 0, WAIT_FOREVER))
		{
		case 0:
			WaitForSingleObject(b, WAIT_FOREVER);
			break;
		case 1:
			WaitForSingleObject(a, WAIT_FOREVER);
			break;
		}
	}
}

// runs items in the order of their urgency until none wants to run
static void run_items_3e3d80(s_thread *thread)
{
	void *mutexes[16];
	s_thread_item *order[16];
	s_thread_item *sorted, *item, *before;
	u32 count, urgency, index;

	thread->round++;
	for (;;)
	{
		sorted = 0;
		for (item = thread->items; item != 0; item = item->next)
		{
			if (thread->state != 1)
				return;
			urgency = item->get_urgency(item, thread->round);
			item->urgency = urgency;
			if (urgency != 0)
			{
				if (sorted == 0)
				{
					item->next_sorted = 0;
					sorted = item;
				}
				else if (urgency >= sorted->urgency)
				{
					item->next_sorted = sorted;
					sorted = item;
				}
				else
				{
					before = sorted;
					while (before->next_sorted != 0)
					{
						if (urgency >= before->next_sorted->urgency)
						{
							item->next_sorted = before->next_sorted;
							goto link;
						}
						before = before->next_sorted;
					}
					item->next_sorted = 0;
link:
					before->next_sorted = item;
				}
			}
		}
		count = 0;
		for (item = sorted; item != 0; item = item->next_sorted)
		{
			if (count >= 16)
				break;
			mutexes[count] = item->mutex;
			order[count] = item;
			count++;
		}
		if (count == 0)
			return;
		index = WaitForMultipleObjects(count, mutexes, 0, 0);
		if (index < count)
		{
			order[index]->run(order[index], thread->round);
			function_2d62c4(mutexes[index]);
		}
	}
}

static u32 __stdcall thread_main_3e3e80(void *parameter)
{
	s_thread *thread = (s_thread *)parameter;

	while (WaitForSingleObject(thread->wake, thread->period) != 0)
	{
		WaitForSingleObject(thread->mutex, WAIT_FOREVER);
		switch (thread->state)
		{
		case 3:
			function_2d62c4(thread->mutex);
			return 0;
		case 1:
			if (thread->items != 0)
				run_items_3e3d80(thread);
			break;
		}
		function_2d62c4(thread->mutex);
	}
	return 0;
}

s_thread *__stdcall function_3e3ef0(s32 rate)
{
	s32 fast;
	s_thread *thread = (s_thread *)function_36d3b0(sizeof(s_thread));

	if (thread != 0)
	{
		if (rate < 0)
		{
			rate = -rate;
			fast = 1;
		}
		else
			fast = 0;
		thread->state = 0;
		thread->items = 0;
		thread->round = 1;
		thread->item_count = 0;
		thread->period = 1000 / rate;
		thread->handle = CreateThread(0, 0x3000, thread_main_3e3e80, thread, 4, &thread->id);
		if (fast)
			SetThreadPriority(thread->handle, WAIT_FOREVER);
		if (thread->handle == 0)
		{
			function_36d420(thread);
			return 0;
		}
		thread->mutex = CreateMutexA(0, 0, 0);
		thread->wake = CreateEventA(0, 0, 0, 0);
		return thread;
	}
	return 0;
}

void __stdcall function_3e3fa0(s_thread *thread, s_thread_item *item, void *get_urgency, void *run)
{
	item->get_urgency = (u32 (__stdcall *)(s_thread_item *, u32))get_urgency;
	item->run = (void (__stdcall *)(s_thread_item *, u32))run;
	item->mutex = CreateMutexA(0, 0, 0);
	item->next = thread->items;
	thread->items = item;
	thread->item_count++;
}

// tells a thread to end and makes sure that it can see it
static void end_thread_3e3fe0(s_thread *thread)
{
	u32 state = thread->state;

	function_2d61cb(thread->wake);
	thread->state = 3;
	SetThreadPriority(thread->handle, 15);
	switch (state)
	{
	case 0:
		SuspendThread(thread->handle);
		break;
	case 2:
		function_2d62c4(thread->mutex);
		break;
	}
}

static void free_thread_3e4020(s_thread *thread)
{
	CloseHandle(thread->mutex);
	CloseHandle(thread->handle);
	CloseHandle(thread->wake);
	function_36d420(thread);
}

// pauses one or two threads
void __stdcall function_3e4050(s_thread *a, s_thread *b)
{
	if (a != 0)
	{
		if (b != 0)
		{
			a->state = 4;
			b->state = 4;
			wait_for_two_3e3d30(a->mutex, b->mutex);
			a->state = 2;
			b->state = 2;
		}
		else
		{
			a->state = 4;
			WaitForSingleObject(a->mutex, WAIT_FOREVER);
			a->state = 2;
		}
	}
	else if (b != 0)
	{
		b->state = 4;
		WaitForSingleObject(b->mutex, WAIT_FOREVER);
		b->state = 2;
	}
}

static __inline void resume_thread(s_thread *thread)
{
	if (thread->state == 0)
	{
		thread->state = 1;
		SuspendThread(thread->handle);
	}
	else
	{
		thread->state = 1;
		function_2d62c4(thread->mutex);
	}
}

void __stdcall function_3e40d0(s_thread *thread)
{
	resume_thread(thread);
}

void __stdcall function_3e4100(s_thread *thread)
{
	end_thread_3e3fe0(thread);
	WaitForSingleObject(thread->handle, WAIT_FOREVER);
	free_thread_3e4020(thread);
}

// takes an item if it is free
s32 __stdcall function_3e4180(s_thread *thread, s_thread_item *item)
{
	if (item != 0 && item->mutex != 0)
		return WaitForSingleObject(item->mutex, 0) == 0;
	return 1;
}

void __stdcall function_3e41b0(s_thread *thread, s_thread_item *item)
{
	if (item != 0 && item->mutex != 0)
		WaitForSingleObject(item->mutex, WAIT_FOREVER);
}

void __stdcall function_3e41e0(s_thread *thread_a, s_thread_item *a, s_thread *thread_b, s_thread_item *b)
{
	wait_for_two_3e3d30(a->mutex, b->mutex);
}

void __stdcall function_3e4240(s_thread *thread, s_thread_item *item)
{
	if (item != 0 && item->mutex != 0)
		function_2d62c4(item->mutex);
}

void __stdcall function_3e4260(s_thread *a, s_thread *b)
{
	if (a == 0)
	{
		if (b != 0)
			function_3e4100(b);
	}
	else if (b == 0)
		function_3e4100(a);
	else
	{
		end_thread_3e3fe0(a);
		end_thread_3e3fe0(b);
		wait_for_two_3e3d30(a->handle, b->handle);
		free_thread_3e4020(a);
		free_thread_3e4020(b);
	}
}

void __stdcall function_3e4300(void)
{
	function_2d6426(0);
}

// takes an item out of the list of its thread
static __inline s32 unlink_item(s_thread *thread, s_thread_item *item)
{
	s_thread_item *before;

	if (thread != 0)
	{
		before = thread->items;
		if (before == item)
		{
			thread->items = before->next;
			return 1;
		}
		while (before->next != 0)
		{
			if (before->next == item)
			{
				before->next = item->next;
				return 1;
			}
			before = before->next;
		}
	}
	return 0;
}

// removes an item; ends its thread if it was the last one and end is set
static s32 remove_one_3e4310(s_thread *thread, s_thread_item *item, s32 end)
{
	s32 ended;

	thread->item_count--;
	if ((end & 1) && thread->items == 0)
	{
		function_3e4100(thread);
		ended = 1;
	}
	else
	{
		thread->state = 4;
		WaitForSingleObject(thread->mutex, WAIT_FOREVER);
		thread->state = 1;
		function_2d62c4(thread->mutex);
		ended = 0;
	}
	CloseHandle(item->mutex);
	item->mutex = 0;
	return ended;
}

// removes up to two items; returns which of the two threads (1, 2) ended
s32 __stdcall function_3e4380(s_thread *thread_a, s_thread_item *a, s_thread *thread_b, s_thread_item *b, s32 end)
{
	s32 found = 0;
	s32 result;

	if (unlink_item(thread_a, a))
		found |= 1;
	if (unlink_item(thread_b, b))
		found |= 2;
	switch (found)
	{
	case 1:
		return remove_one_3e4310(thread_a, a, end);
	case 2:
		return remove_one_3e4310(thread_b, b, end) << 1;
	case 3:
		thread_a->item_count--;
		thread_b->item_count--;
		if (end & 1)
		{
			if (thread_a->items == 0)
			{
				if (thread_b->items == 0)
				{
					function_3e4260(thread_a, thread_b);
					result = 3;
				}
				else
				{
					end_thread_3e3fe0(thread_a);
					thread_b->state = 4;
					wait_for_two_3e3d30(thread_a->handle, thread_b->mutex);
					free_thread_3e4020(thread_a);
					thread_b->state = 2;
					function_3e40d0(thread_b);
					result = 1;
				}
				goto removed;
			}
			if (thread_b->items == 0)
			{
				end_thread_3e3fe0(thread_b);
				thread_a->state = 4;
				wait_for_two_3e3d30(thread_b->handle, thread_a->mutex);
				free_thread_3e4020(thread_b);
				thread_a->state = 2;
				function_3e40d0(thread_a);
				result = 2;
				goto removed;
			}
		}
		function_3e4050(thread_a, thread_b);
		resume_thread(thread_a);
		resume_thread(thread_b);
		result = 0;
removed:
		CloseHandle(a->mutex);
		CloseHandle(b->mutex);
		a->mutex = 0;
		b->mutex = 0;
		return result;
	}
	return 0;
}
