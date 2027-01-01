// Handles, and the objects that they stand for: events, semaphores, mutexes, and for other files threads, files and links. Begin with object_make.
#include "parts.h"

const dword k_most_handles = 1024;

struct s_object                   // in front of what others get to see of it
{
	e_kind kind;
	long holders;                 // handles, and whoever else needs it to stay
	void (*end)(void *object);
	LIST_ENTRY all;               // its place in g_objects
	char name[64];                // empty if it has none
	byte body[] __attribute__((aligned(8)));
};

static LIST_ENTRY g_objects = { &g_objects, &g_objects };
static void *g_handles[k_most_handles];                 // the objects
static dword g_next_handle;                             // the search for a free one begins here, so that a closed handle is not used again soon
size_t g_first_handle;

static s_object *head_of(void *object) { return (s_object *)((byte *)object - offsetof(s_object, body)); }

void *object_make(e_kind kind, byte type, long state, dword size, void (*end)(void *object))
{
	s_object *head = (s_object *)calloc(1, sizeof(s_object) + size);
	DISPATCHER_HEADER *object = (DISPATCHER_HEADER *)head->body;

	head->kind = kind;
	head->holders = 1;
	head->end = end;
	InsertTailList(&g_objects, &head->all)
	object->Type = type;
	object->Size = (byte)(size / sizeof(LONG));
	object->SignalState = state;
	InitializeListHead(&object->WaitListHead);
	return object;
}

void object_hold(void *object) { head_of(object)->holders++; }

void object_release(void *object)
{
	s_object *head = head_of(object);

	if (--head->holders > 0)
		return;
	RemoveEntryList(&head->all)
	if (head->end != 0)
		head->end(object);
	free(head);
}

void objects_count(dword *handles, dword *objects)
{
	*handles = *objects = 0;
	for (dword i = 0; i < k_most_handles; i++)
		*handles += g_handles[i] != 0;
	for (LIST_ENTRY *entry = g_objects.Flink; entry != &g_objects; entry = entry->Flink)
		++*objects;
}

// ---- handles: multiples of 4. The lowest two bits are the caller's, and do not count

NTSTATUS give_handle(void *object, HANDLE *handle)
{
	for (dword i = 0; i < k_most_handles; i++)
	{
		dword place = (g_next_handle + i) % k_most_handles;
		if (g_handles[place] != 0)
			continue;
		g_handles[place] = object;
		g_next_handle = place + 1;
		*handle = (HANDLE)(g_first_handle + 4 * (place + 1));
		return STATUS_SUCCESS;
	}
	object_release(object);
	return STATUS_INSUFFICIENT_RESOURCES;
}

// Where g_handles has the object of a handle, or 0 if the handle stands for none.
static void **place_of(HANDLE handle)
{
	const size_t place = ((size_t)handle - g_first_handle) / 4 - 1;
	return place < k_most_handles && g_handles[place] != 0 ? &g_handles[place] : 0;
}

void *object_behind(HANDLE handle, e_kind kind)
{
	void **place = place_of(handle);
	return place != 0 && head_of(*place)->kind == kind ? *place : 0;
}

extern "C"
{
	OBJECT_TYPE ExEventObjectType;                      // only the address counts, as with that for threads (threads.cpp)

	// Gives the object behind a handle to somebody who then holds it. Fails if the handle is none, or stands for something of another kind.
	NTSTATUS NTAPI ObReferenceObjectByHandle(HANDLE handle, POBJECT_TYPE type, PVOID *object)
	{
		const HANDLE k_running_thread = (HANDLE)-2;
		void *found = handle == k_running_thread && type == &PsThreadObjectType ? g_running_thread
			: object_behind(handle, type == &PsThreadObjectType ? _kind_thread : _kind_event);

		*object = found;
		if (found == 0)
			return STATUS_INVALID_HANDLE;
		object_hold(found);
		return STATUS_SUCCESS;
	}

	// Gives such a hold back.
	VOID FASTCALL ObfDereferenceObject(PVOID object) { object_release(object); }

	// Gives a handle back. What it stood for ends if nobody else holds it.
	NTSTATUS NTAPI NtClose(HANDLE handle)
	{
		void **place = place_of(handle);
		if (place == 0)
			return STATUS_INVALID_HANDLE;
		void *object = *place;
		*place = 0;
		object_release(object);
		return STATUS_SUCCESS;
	}

	// Makes a second handle for an object, and closes the first one if the option says so.
	NTSTATUS NTAPI NtDuplicateObject(HANDLE handle, PHANDLE second, ULONG options)
	{
		void **place = place_of(handle);
		if (place == 0)
			return STATUS_INVALID_HANDLE;
		object_hold(*place);
		NTSTATUS status = give_handle(*place, second);
		if (options & DUPLICATE_CLOSE_SOURCE)
			NtClose(handle);
		return status;
	}
}

// ---- events, semaphores, mutexes

// Makes an object that may have a name, and gives a handle for it. `made` gets the object. If there is one of this kind with the name already, a handle for
// that is given, which counts as a success, and `made` gets 0.
static NTSTATUS make_with_name(HANDLE *handle, const OBJECT_ATTRIBUTES *attributes, e_kind kind, byte type, long state, dword size, void **made)
{
	const ANSI_STRING *name = attributes != 0 ? attributes->ObjectName : 0;

	*made = 0;
	if (name != 0 && name->Length >= sizeof(((s_object *)0)->name))
		return STATUS_OBJECT_NAME_INVALID;
	for (LIST_ENTRY *entry = g_objects.Flink; name != 0 && entry != &g_objects; entry = entry->Flink)
	{
		s_object *other = CONTAINING_RECORD(entry, s_object, all);
		if (name->Length == 0 || strlen(other->name) != name->Length || memcmp(other->name, name->Buffer, name->Length) != 0)
			continue;
		if (other->kind != kind)
			return STATUS_OBJECT_TYPE_MISMATCH;
		object_hold(other->body);
		const NTSTATUS status = give_handle(other->body, handle);
		return NT_SUCCESS(status) ? (NTSTATUS)STATUS_OBJECT_NAME_EXISTS : status;
	}
	void *object = object_make(kind, type, state, size);
	if (name != 0)
		memcpy(head_of(object)->name, name->Buffer, name->Length);
	const NTSTATUS status = give_handle(object, handle);
	*made = NT_SUCCESS(status) ? object : 0;
	return status;
}

void mutexes_abandon(s_thread *owner)
{
	for (LIST_ENTRY *entry = g_objects.Flink; entry != &g_objects; entry = entry->Flink)
	{
		s_object *head = CONTAINING_RECORD(entry, s_object, all);
		s_mutex *mutex = (s_mutex *)head->body;
		if (head->kind != _kind_mutex || mutex->owner != owner)
			continue;
		mutex->owner = 0;
		mutex->abandoned = true;
		mutex->header.SignalState = 1;
	}
}

// Whether this is a mutex whose owner has ended without giving it back. That is told only once.
static bool is_told_as_abandoned(void *object)
{
	s_mutex *mutex = (s_mutex *)object;

	if (head_of(object)->kind != _kind_mutex || !mutex->abandoned)
		return false;
	mutex->abandoned = false;
	return true;
}

extern "C"
{
	// Makes an event. `type` says whether it lets all threads go on that wait for it, or only one, and is not signaled anymore then.
	NTSTATUS NTAPI NtCreateEvent(PHANDLE handle, POBJECT_ATTRIBUTES attributes, EVENT_TYPE type, BOOLEAN signaled)
	{
		void *made;
		return make_with_name(handle, attributes, _kind_event, (byte)type, signaled != 0, sizeof(KEVENT), &made);
	}

	// Signals an event. `before` gets 1 if it was signaled already; it may be 0, as in the next functions.
	NTSTATUS NTAPI NtSetEvent(HANDLE handle, PLONG before)
	{
		KEVENT *event = (KEVENT *)object_behind(handle, _kind_event);
		if (event == 0)
			return STATUS_INVALID_HANDLE;
		LONG old = KeSetEvent(event, 0, FALSE);
		if (before != 0)
			*before = old;
		return STATUS_SUCCESS;
	}

	// Makes a semaphore: so many threads can go on before the next one has to wait, now `count` and never more than `most`.
	NTSTATUS NTAPI NtCreateSemaphore(PHANDLE handle, POBJECT_ATTRIBUTES attributes, LONG count, LONG most)
	{
		void *made;
		if (most <= 0 || count < 0 || count > most)
			return STATUS_INVALID_PARAMETER;
		NTSTATUS status = make_with_name(handle, attributes, _kind_semaphore, SemaphoreObject, count, sizeof(KSEMAPHORE), &made);
		if (made != 0)
			((KSEMAPHORE *)made)->Limit = most;
		return status;
	}

	// Lets `count` threads more go on. Fails if that would be more than the semaphore allows. `before` gets how many could.
	NTSTATUS NTAPI NtReleaseSemaphore(HANDLE handle, LONG count, PLONG before)
	{
		KSEMAPHORE *semaphore = (KSEMAPHORE *)object_behind(handle, _kind_semaphore);
		if (semaphore == 0)
			return STATUS_INVALID_HANDLE;
		LONG old = semaphore->Header.SignalState;
		if (count <= 0 || count > semaphore->Limit - old)
			return STATUS_SEMAPHORE_LIMIT_EXCEEDED;
		if (before != 0)
			*before = old;
		semaphore->Header.SignalState = old + count;
		more_important_first();
		return STATUS_SUCCESS;
	}

	// Makes a mutex, which only one thread can have at a time, but that one several times. `owned`: the caller has it from the start.
	NTSTATUS NTAPI NtCreateMutant(PHANDLE handle, POBJECT_ATTRIBUTES attributes, BOOLEAN owned)
	{
		void *made;
		NTSTATUS status = make_with_name(handle, attributes, _kind_mutex, MutantObject, owned ? 0 : 1, sizeof(s_mutex), &made);
		if (made != 0 && owned)
			((s_mutex *)made)->owner = (s_thread *)g_running_thread;
		return status;
	}

	// Gives a mutex back, once. Fails if the caller does not have it. `before` gets the state, as in s_mutex.
	NTSTATUS NTAPI NtReleaseMutant(HANDLE handle, PLONG before)
	{
		s_mutex *mutex = (s_mutex *)object_behind(handle, _kind_mutex);
		if (mutex == 0)
			return STATUS_INVALID_HANDLE;
		if (mutex->owner != (s_thread *)g_running_thread)
			return STATUS_MUTANT_NOT_OWNED;
		if (before != 0)
			*before = mutex->header.SignalState;
		if (++mutex->header.SignalState == 1)
			mutex->owner = 0;
		more_important_first();
		return STATUS_SUCCESS;
	}

	// ---- waiting for what a handle stands for

	// Waits for one of several objects, or for all. Returns which one it was, counted from 0, and 0 for all; that and STATUS_ABANDONED_WAIT_0 if it was a mutex
	// whose owner has ended, or if one of all was; or STATUS_TIMEOUT when the time is over.
	NTSTATUS NTAPI NtWaitForMultipleObjectsEx(ULONG count, const HANDLE handles[], WAIT_TYPE type, KPROCESSOR_MODE, BOOLEAN, PLARGE_INTEGER limit)
	{
		void *objects[k_most_waited_for];

		if (count == 0 || count > k_most_waited_for)
			return STATUS_INVALID_PARAMETER;
		for (dword i = 0; i < count; i++)
		{
			void **place = place_of(handles[i]);
			if (place == 0)
				return STATUS_INVALID_HANDLE;
			objects[i] = *place;
		}
		for (dword i = 0; i < count; i++)
			object_hold(objects[i]);                    // somebody may close the handle meanwhile
		NTSTATUS status = wait_for(count, objects, type == WaitAll, limit);
		const dword first = status, end = type == WaitAll ? count : first + 1;
		bool is_abandoned = false;
		for (dword i = first; first < count && i < end; i++)
			is_abandoned |= is_told_as_abandoned(objects[i]);
		for (dword i = 0; i < count; i++)
			object_release(objects[i]);
		return is_abandoned ? status + (NTSTATUS)STATUS_ABANDONED_WAIT_0 : status;
	}

	// Both wait for one object, as the function above does.
	NTSTATUS NTAPI NtWaitForSingleObjectEx(HANDLE handle, KPROCESSOR_MODE mode, BOOLEAN alertable, PLARGE_INTEGER limit)
	{
		return NtWaitForMultipleObjectsEx(1, &handle, WaitAny, mode, alertable, limit);
	}

	NTSTATUS NTAPI NtWaitForSingleObject(HANDLE handle, BOOLEAN alertable, PLARGE_INTEGER limit)
	{
		return NtWaitForMultipleObjectsEx(1, &handle, WaitAny, UserMode, alertable, limit);
	}
}
