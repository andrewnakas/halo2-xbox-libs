// The helper threads of the movie player: one reads the files ahead, the other moves decoded sound into the sound buffers. All
// movies share them; a movie gives a job to each one that it needs. A job has a mutex: whoever locks the job (job_lock,
// job_unlock) keeps the thread from running it, though the thread still asks how urgent it is. Begin with worker_create and
// worker_add_job; worker_main is what the thread does. The functions for two threads or two jobs serve movie_close and
// movie_next_frame, which stop both kinds of work at once.
// @flags /O2
#include "bink_lib.h"
#include "win32_functions.h"

u32 __stdcall WaitForMultipleObjects(u32 count, void *const *objects, s32 all, u32 milliseconds);    // src/xapilib/kernel_objects.cpp
void *__stdcall CreateThread(void *security, u32 stack, u32 (__stdcall *start)(void *), void *parameter, u32 flags, u32 *id);    // src/xapilib/threads.cpp
s32 __stdcall SetThreadPriority(void *thread, s32 priority);                                         // src/xapilib/threads.cpp
u32 __stdcall ResumeThread(void *thread);                                                            // src/xapilib/threads.cpp
void *__stdcall CreateMutexA(void *security, s32 owned, const char *name);                           // src/xapilib/kernel_objects.cpp
s32 __stdcall ReleaseMutex(void *mutex);                                                             // src/xapilib/kernel_objects.cpp

#define THREAD_PRIORITY_BELOW_NORMAL (-1)

#define k_most_jobs 16                       // the thread chooses from this many of the most urgent jobs; the others wait
#define k_worker_stack 0x3000                // bytes

// Waits until both objects were signaled, in whichever order. Of two mutexes the caller has both then; while it waits for the
// second it already has the first. Either may be null.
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

// Works for one round: asks all jobs how urgent they are, runs the most urgent one that no other thread has locked, asks again, and
// so on, until no job wants to run or the thread is to pause or end. So a job can run more than once in a round. Only the 16
// most urgent jobs are tried; if all of them are locked it asks again at once, without sleeping.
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
		// the jobs that want to run, the most urgent one first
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
		// takes the mutex of the first of them that is free, and runs that job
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

// Runs a helper thread: sleeps for a period, works for a round, and so on, until `end_event` is signaled or its state is
// k_worker_ends. While it is paused it waits for its mutex. `parameter` is the s_worker. Returns 0.
// @retail 0x3e3e80
static u32 __stdcall worker_main(void *parameter)
{
	s_worker *worker = (s_worker *)parameter;

	while (WaitForSingleObject(worker->end_event, worker->period) != WAIT_OBJECT_0)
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

// Makes a helper thread that works in rounds, about `rate` times a second: it sleeps 1000 / rate milliseconds, rounded down, before
// each. `rate` is 1 to 1000; with a minus in front the period is the same and the priority of the thread is below normal. The thread
// does not run before worker_resume; worker_end ends and frees it. Returns 0 if there is no memory or no thread.
// @retail 0x3e3ef0
s_worker *__stdcall worker_create(s32 rate)
{
	s32 below_normal;
	s_worker *worker = (s_worker *)movie_memory_allocate(sizeof(s_worker));

	if (worker != 0)
	{
		if (rate < 0)
		{
			rate = -rate;
			below_normal = 1;
		}
		else
			below_normal = 0;
		worker->state = k_worker_not_started;
		worker->jobs = 0;
		worker->round = 1;
		worker->job_count = 0;
		worker->period = 1000 / rate;
		worker->handle = CreateThread(0, k_worker_stack, worker_main, worker, CREATE_SUSPENDED, &worker->id);
		if (below_normal)
			SetThreadPriority(worker->handle, THREAD_PRIORITY_BELOW_NORMAL);
		if (worker->handle == 0)
		{
			movie_memory_free(worker);
			return 0;
		}
		worker->mutex = CreateMutexA(0, 0, 0);
		worker->end_event = CreateEventA(0, 0, 0, 0);
		return worker;
	}
	return 0;
}

// Gives a helper thread one more job, with a mutex of its own. The memory of `job` stays the caller's; worker_remove_two_jobs
// takes the job away again.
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

// Tells a thread to end, wakes it and gives it the highest priority, so that it ends soon. Does not wait for it. If the thread is
// paused, the caller must be the one who paused it.
// @retail 0x3e3fe0
static void worker_tell_to_end(s_worker *worker)
{
	u32 state = worker->state;

	SetEvent(worker->end_event);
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
	CloseHandle(worker->end_event);
	movie_memory_free(worker);
}

// Pauses up to two threads: waits until each has finished the job that it runs, and takes its mutex. The caller keeps the mutexes
// until it lets the threads go on (worker_resume) or ends them. Either may be null.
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

// Starts a thread that has not run yet, or gives a paused one its mutex back. The body of worker_resume, which
// worker_remove_two_jobs has inside, too.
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

// Starts a thread that has not run yet, or lets a paused one go on. Only the thread that paused it can do that, because it has
// the mutex.
// @retail 0x3e40d0
void __stdcall worker_resume(s_worker *worker)
{
	resume(worker);
}

// Ends a thread, waits for that, and frees it. If the thread is paused, the caller must be the one who paused it.
// @retail 0x3e4100
void __stdcall worker_end(s_worker *worker)
{
	worker_tell_to_end(worker);
	WaitForSingleObject(worker->handle, INFINITE);
	worker_free(worker);
}

// The four functions that lock or unlock a job do not use the thread that is given with it.

// Locks a job if no other thread has locked it: then the helper thread does not run it. Returns 1 if that went well, or if `job` is
// null or has no mutex, because then no thread runs it; else 0. As with any mutex of the system, the thread that has locked it
// can lock it again, and must unlock it as often.
// @retail 0x3e4180
s32 __stdcall job_try_lock(s_worker *worker, s_job *job)
{
	if (job != 0 && job->mutex != 0)
		return WaitForSingleObject(job->mutex, 0) == WAIT_OBJECT_0;
	return 1;
}

// Waits until no other thread has locked a job, and locks it. Does nothing if `job` is null or has no mutex.
// @retail 0x3e41b0
void __stdcall job_lock(s_worker *worker, s_job *job)
{
	if (job != 0 && job->mutex != 0)
		WaitForSingleObject(job->mutex, INFINITE);
}

// Locks two jobs, `a` and `b`, in the order in which they become free. Neither may be null, but a job may have no mutex. The other two
// parameters are not used.
// @retail 0x3e41e0
void __stdcall job_lock_two(s_worker *worker_a, s_job *a, s_worker *worker_b, s_job *b)
{
	wait_for_both(a->mutex, b->mutex);
}

// Unlocks a job. Does nothing if `job` is null or has no mutex.
// @retail 0x3e4240
void __stdcall job_unlock(s_worker *worker, s_job *job)
{
	if (job != 0 && job->mutex != 0)
		ReleaseMutex(job->mutex);
}

// Ends up to two threads, waits for that, and frees them. Either may be null. If one is paused, the caller must be the one who
// paused it.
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

// Lets other threads run that wait for the processor.
// @retail 0x3e4300
void __stdcall worker_yield(void)
{
	Sleep(0);
}

// Takes a job out of the list of its thread. Returns 1, or 0 if it is not in the list or `worker` is null. The thread must have
// at least one job: the first one is read without a test.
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

// Finishes the removal of a job that was just taken out of the list of its thread, and closes its mutex. If the list is empty now
// and `end` is 1, ends the thread and returns 1; else only waits until the thread cannot be at work with the job anymore, and
// returns 0.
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

// Ends one thread and frees it, and pauses the other one for a moment, so that it has finished the job that it runs. Waits for
// both at the same time.
#define END_AND_PAUSE(ending, other) \
	worker_tell_to_end(ending); \
	(other)->state = k_worker_pause_wanted; \
	wait_for_both((ending)->handle, (other)->mutex); \
	worker_free(ending); \
	(other)->state = k_worker_paused; \
	worker_resume(other);

// Takes job `a` from `worker_a` and job `b` from `worker_b`. Does nothing for a worker that is null; any other must have a job, see
// unlink_job. When it returns, no thread works with the jobs anymore. If `end` is 1, a thread that has lost its last job ends.
// Returns which threads have ended: k_first_worker_ended, k_second_worker_ended, both, or 0.
// @retail 0x3e4380
s32 __stdcall worker_remove_two_jobs(s_worker *worker_a, s_job *a, s_worker *worker_b, s_job *b, s32 end)
{
	s32 found = 0;          // bit 0: `a` was in the list of its thread, bit 1: `b` was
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
		return worker_remove_job(worker_b, b, end) << 1;          // 1 becomes k_second_worker_ended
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
					result = k_first_worker_ended | k_second_worker_ended;
				}
				else
				{
					END_AND_PAUSE(worker_a, worker_b)
					result = k_first_worker_ended;
				}
				goto removed;
			}
			if (worker_b->jobs == 0)
			{
				END_AND_PAUSE(worker_b, worker_a)
				result = k_second_worker_ended;
				goto removed;
			}
		}
		// both go on, but not with these jobs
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
