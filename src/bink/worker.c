// Helper threads: each one runs its jobs once every period, the most urgent one first. A job has a mutex, so that others can
// keep the thread away from its data (job_lock, job_unlock). Begin with worker_create, worker_add_job and worker_main. Some
// functions take two threads or two jobs at a time: movie_close needs that, and either may be null there.
// @flags /O2
#include "bink_lib.h"

u32 __stdcall WaitForSingleObject(void *handle, u32 time);
u32 __stdcall WaitForMultipleObjects(u32 count, void *const *handles, s32 all, u32 time);
s32 __stdcall CloseHandle(void *handle);
void *__stdcall CreateThread(void *security, u32 stack, u32 (__stdcall *start)(void *), void *parameter, u32 flags, u32 *id);
s32 __stdcall SetThreadPriority(void *worker, s32 priority);
u32 __stdcall ResumeThread(void *worker);
void *__stdcall CreateMutexA(void *security, s32 owned, const char *name);
void *__stdcall CreateEventA(void *security, s32 manual, s32 set, const char *name);
s32 __stdcall SetEvent(void *event);
s32 __stdcall ReleaseMutex(void *mutex);
void __stdcall Sleep(u32 time);

#define INFINITE 0xffffffff
#define WAIT_OBJECT_0 0
#define CREATE_SUSPENDED 4
#define THREAD_PRIORITY_BELOW_NORMAL (-1)
#define THREAD_PRIORITY_TIME_CRITICAL 15

#define k_most_jobs 16                       // the least urgent ones beyond that have to wait

// Waits until both handles were signaled, in whichever order. Either may be null.
// @retail 0x3e3d30
static void wait_for_both(void *a, void *b)
{
	void *handles[2];

	if (a == 0)
	{
		if (b != 0)
			WaitForSingleObject(b, INFINITE);
	}
	else if (b == 0)
		WaitForSingleObject(a, INFINITE);
	else
	{
		handles[0] = a;
		handles[1] = b;
		switch (WaitForMultipleObjects(2, handles, 0, INFINITE))
		{
		case WAIT_OBJECT_0:
			WaitForSingleObject(b, INFINITE);
			break;
		case WAIT_OBJECT_0 + 1:
			WaitForSingleObject(a, INFINITE);
			break;
		}
	}
}

// Runs jobs, the most urgent one that is free first, until none of the jobs wants to run or the thread is to stop. If all of
// them are taken it looks again at once.
// @retail 0x3e3d80
static void worker_run_jobs(s_worker *worker)
{
	void *mutexes[k_most_jobs];
	s_job *order[k_most_jobs];
	s_job *sorted, *job, *before;
	u32 count, urgency, index;

	worker->round++;
	for (;;)
	{
		sorted = 0;
		for (job = worker->jobs; job != 0; job = job->next)
		{
			if (worker->state != k_worker_runs)
				return;
			urgency = job->get_urgency(job, worker->round);
			job->urgency = urgency;
			if (urgency != 0)
			{
				if (sorted == 0)
				{
					job->next_sorted = 0;
					sorted = job;
				}
				else if (urgency >= sorted->urgency)
				{
					job->next_sorted = sorted;
					sorted = job;
				}
				else
				{
					before = sorted;
					while (before->next_sorted != 0)
					{
						if (urgency >= before->next_sorted->urgency)
						{
							job->next_sorted = before->next_sorted;
							goto link;
						}
						before = before->next_sorted;
					}
					job->next_sorted = 0;
link:
					before->next_sorted = job;
				}
			}
		}
		count = 0;
		for (job = sorted; job != 0; job = job->next_sorted)
		{
			if (count >= k_most_jobs)
				break;
			mutexes[count] = job->mutex;
			order[count] = job;
			count++;
		}
		if (count == 0)
			return;
		index = WaitForMultipleObjects(count, mutexes, 0, 0);
		if (index < count)
		{
			order[index]->run(order[index], worker->round);
			ReleaseMutex(mutexes[index]);
		}
	}
}

// The helper thread: runs its jobs once every period, until it is told to end.
// @retail 0x3e3e80
static u32 __stdcall worker_main(void *parameter)
{
	s_worker *worker = (s_worker *)parameter;

	while (WaitForSingleObject(worker->wake, worker->period) != 0)
	{
		WaitForSingleObject(worker->mutex, INFINITE);
		switch (worker->state)
		{
		case k_worker_ends:
			ReleaseMutex(worker->mutex);
			return 0;
		case k_worker_runs:
			if (worker->jobs != 0)
				worker_run_jobs(worker);
			break;
		}
		ReleaseMutex(worker->mutex);
	}
	return 0;
}

// Makes a helper thread that runs its jobs `rate` times a second, 1 to 1000; it does not run before worker_resume. A negative
// rate gives it a priority below normal. worker_end ends and frees it. Returns 0 if there is no memory or no thread.
// @retail 0x3e3ef0
s_worker *__stdcall worker_create(s32 rate)
{
	s32 low;
	s_worker *worker = (s_worker *)movie_memory_allocate(sizeof(s_worker));

	if (worker != 0)
	{
		if (rate < 0)
		{
			rate = -rate;
			low = 1;
		}
		else
			low = 0;
		worker->state = k_worker_not_started;
		worker->jobs = 0;
		worker->round = 1;
		worker->job_count = 0;
		worker->period = 1000 / rate;
		worker->handle = CreateThread(0, 0x3000, worker_main, worker, CREATE_SUSPENDED, &worker->id);
		if (low)
			SetThreadPriority(worker->handle, THREAD_PRIORITY_BELOW_NORMAL);
		if (worker->handle == 0)
		{
			movie_memory_free(worker);
			return 0;
		}
		worker->mutex = CreateMutexA(0, 0, 0);
		worker->wake = CreateEventA(0, 0, 0, 0);
		return worker;
	}
	return 0;
}

// Gives a helper thread one more job, with a mutex of its own. The memory of the job stays the caller's.
// @retail 0x3e3fa0
void __stdcall worker_add_job(s_worker *worker, s_job *job, job_get_urgency get_urgency, job_run run)
{
	job->get_urgency = get_urgency;
	job->run = run;
	job->mutex = CreateMutexA(0, 0, 0);
	job->next = worker->jobs;
	worker->jobs = job;
	worker->job_count++;
}

// Tells a thread to end, wakes it and gives it the highest priority, so that it ends soon. Does not wait for it.
// @retail 0x3e3fe0
static void worker_tell_to_end(s_worker *worker)
{
	u32 state = worker->state;

	SetEvent(worker->wake);
	worker->state = k_worker_ends;
	SetThreadPriority(worker->handle, THREAD_PRIORITY_TIME_CRITICAL);
	switch (state)
	{
	case k_worker_not_started:
		ResumeThread(worker->handle);
		break;
	case k_worker_paused:
		ReleaseMutex(worker->mutex);
		break;
	}
}

// Closes the handles of a thread that has ended, and frees its memory.
// @retail 0x3e4020
static void worker_free(s_worker *worker)
{
	CloseHandle(worker->mutex);
	CloseHandle(worker->handle);
	CloseHandle(worker->wake);
	movie_memory_free(worker);
}

// Pauses up to two threads, and waits until they do nothing any more. Either may be null.
// @retail 0x3e4050
void __stdcall worker_pause_two(s_worker *a, s_worker *b)
{
	if (a != 0)
	{
		if (b != 0)
		{
			a->state = k_worker_pause_wanted;
			b->state = k_worker_pause_wanted;
			wait_for_both(a->mutex, b->mutex);
			a->state = k_worker_paused;
			b->state = k_worker_paused;
		}
		else
		{
			a->state = k_worker_pause_wanted;
			WaitForSingleObject(a->mutex, INFINITE);
			a->state = k_worker_paused;
		}
	}
	else if (b != 0)
	{
		b->state = k_worker_pause_wanted;
		WaitForSingleObject(b->mutex, INFINITE);
		b->state = k_worker_paused;
	}
}

// Lets a thread run that was not started yet or was paused.
static __inline void resume(s_worker *worker)
{
	if (worker->state == k_worker_not_started)
	{
		worker->state = k_worker_runs;
		ResumeThread(worker->handle);
	}
	else
	{
		worker->state = k_worker_runs;
		ReleaseMutex(worker->mutex);
	}
}

// Starts a thread, or lets it go on after a pause.
// @retail 0x3e40d0
void __stdcall worker_resume(s_worker *worker)
{
	resume(worker);
}

// Ends a thread, waits for that, and frees it.
// @retail 0x3e4100
void __stdcall worker_end(s_worker *worker)
{
	worker_tell_to_end(worker);
	WaitForSingleObject(worker->handle, INFINITE);
	worker_free(worker);
}

// Takes a job if nobody else has it. Returns 1 if that went well, or if the job has no mutex; else 0.
// @retail 0x3e4180
s32 __stdcall job_try_lock(s_worker *worker, s_job *job)
{
	if (job != 0 && job->mutex != 0)
		return WaitForSingleObject(job->mutex, 0) == 0;
	return 1;
}

// Waits until nobody has the job, and takes it. Does nothing if the job has no mutex.
// @retail 0x3e41b0
void __stdcall job_lock(s_worker *worker, s_job *job)
{
	if (job != 0 && job->mutex != 0)
		WaitForSingleObject(job->mutex, INFINITE);
}

// Waits until nobody has the two jobs, and takes them. Neither may be null, but one may have no mutex.
// @retail 0x3e41e0
void __stdcall job_lock_two(s_worker *worker_a, s_job *a, s_worker *worker_b, s_job *b)
{
	wait_for_both(a->mutex, b->mutex);
}

// Gives a job back.
// @retail 0x3e4240
void __stdcall job_unlock(s_worker *worker, s_job *job)
{
	if (job != 0 && job->mutex != 0)
		ReleaseMutex(job->mutex);
}

// Ends up to two threads, waits for that, and frees them. Either may be null.
// @retail 0x3e4260
void __stdcall worker_end_two(s_worker *a, s_worker *b)
{
	if (a == 0)
	{
		if (b != 0)
			worker_end(b);
	}
	else if (b == 0)
		worker_end(a);
	else
	{
		worker_tell_to_end(a);
		worker_tell_to_end(b);
		wait_for_both(a->handle, b->handle);
		worker_free(a);
		worker_free(b);
	}
}

// Lets other threads run.
// @retail 0x3e4300
void __stdcall worker_yield(void)
{
	Sleep(0);
}

// Takes a job out of the list of its thread. Returns 0 if it is not there, or if `worker` is null. As in the original it
// needs a thread that has at least one job.
static __inline s32 unlink_job(s_worker *worker, s_job *job)
{
	s_job *before;

	if (worker != 0)
	{
		before = worker->jobs;
		if (before == job)
		{
			worker->jobs = before->next;
			return 1;
		}
		while (before->next != 0)
		{
			if (before->next == job)
			{
				before->next = job->next;
				return 1;
			}
			before = before->next;
		}
	}
	return 0;
}

// Closes a job that was taken out of the list of its thread. Ends the thread if that was its last job and `end` is set
// (returns 1); else waits until the thread has let go of the job (returns 0).
// @retail 0x3e4310
static s32 worker_remove_job(s_worker *worker, s_job *job, s32 end)
{
	s32 ended;

	worker->job_count--;
	if ((end & 1) && worker->jobs == 0)
	{
		worker_end(worker);
		ended = 1;
	}
	else
	{
		worker->state = k_worker_pause_wanted;
		WaitForSingleObject(worker->mutex, INFINITE);
		worker->state = k_worker_runs;
		ReleaseMutex(worker->mutex);
		ended = 0;
	}
	CloseHandle(job->mutex);
	job->mutex = 0;
	return ended;
}

// Takes a job from each of up to two threads, whichever are not null. With `end` a thread without jobs ends. Returns which
// threads ended: 1 for the first, 2 for the second, 3 for both, 0 for none.
// @retail 0x3e4380
s32 __stdcall worker_remove_two_jobs(s_worker *worker_a, s_job *a, s_worker *worker_b, s_job *b, s32 end)
{
	s32 found = 0;
	s32 result;

	if (unlink_job(worker_a, a))
		found |= 1;
	if (unlink_job(worker_b, b))
		found |= 2;
	switch (found)
	{
	case 1:
		return worker_remove_job(worker_a, a, end);
	case 2:
		return worker_remove_job(worker_b, b, end) << 1;
	case 3:
		worker_a->job_count--;
		worker_b->job_count--;
		if (end & 1)
		{
			if (worker_a->jobs == 0)
			{
				if (worker_b->jobs == 0)
				{
					worker_end_two(worker_a, worker_b);
					result = 3;
				}
				else
				{
					worker_tell_to_end(worker_a);
					worker_b->state = k_worker_pause_wanted;
					wait_for_both(worker_a->handle, worker_b->mutex);
					worker_free(worker_a);
					worker_b->state = k_worker_paused;
					worker_resume(worker_b);
					result = 1;
				}
				goto removed;
			}
			if (worker_b->jobs == 0)
			{
				worker_tell_to_end(worker_b);
				worker_a->state = k_worker_pause_wanted;
				wait_for_both(worker_b->handle, worker_a->mutex);
				worker_free(worker_b);
				worker_a->state = k_worker_paused;
				worker_resume(worker_a);
				result = 2;
				goto removed;
			}
		}
		worker_pause_two(worker_a, worker_b);
		resume(worker_a);
		resume(worker_b);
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
