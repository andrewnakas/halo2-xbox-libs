// C++ exceptions: the functions that change registers and handler frames, to enter a catch block and go on after it, to unwind, and to
// call a translator; the search for the try blocks around a state (_GetRangeOfTrysToCheck); and the thread's list of the exceptions that
// are being handled (_CreateFrameInfo). Begin with __CxxFrameHandler, the exception handler of every function with C++ states. The
// words are explained in crt_eh.h.
// @flags /O1
#include "crt_eh.h"

int __cdecl catch_guard_handler(EHExceptionRecord *, s_catch_guard *, void *, void *);
int __cdecl translator_guard_handler(EHExceptionRecord *, s_translator_guard *, void *, void *);
extern "C" void __stdcall notify_unwind(long code);     // unwind_notice.asm

#define k_only_tell_address ((EHExceptionRecord *)0x123)  // in place of a record, for _CallSETranslator

// Without the global optimizer: the original loads every parameter again before each use.
#pragma optimize("g", off)

// Goes on after a catch block: takes the newest handler frame off and jumps to `target` in the function that `node` belongs to, with
// that function's esp and ebp. Does not return.
// @retail 0x32200a
void __stdcall _JumpToContinuation(void *target, EHRegistrationNode *node)
{
	long frame = (long)node + k_frame_offset;
	__asm
	{
		mov ebx, fs:[0]                // take the newest handler frame off
		mov eax, [ebx]
		mov fs:[0], eax
		mov eax, target
		mov ebx, node
		mov esp, [ebx - 4]
		mov ebp, frame
		jmp eax
	}
}

// Calls a member function: puts the object into ecx, and the return address where the function's address was. Arguments that are
// after these two stay where they are.
#define CALL_MEMBER_FUNCTION \
	__asm pop eax                        /* the return address */ \
	__asm pop ecx                        /* object */ \
	__asm xchg [esp], eax                /* function */ \
	__asm jmp eax

// The three functions for no argument, one and two. Their code is the same, and the linker of the original has made one function of them.
// @asm 0x32203a
__declspec(naked) void __stdcall _CallMemberFunction0(void *object, void *function)
{
	CALL_MEMBER_FUNCTION
}

__declspec(naked) void __stdcall _CallMemberFunction1(void *object, void *function, void *)
{
	CALL_MEMBER_FUNCTION
}

__declspec(naked) void __stdcall _CallMemberFunction2(void *object, void *function, void *, int)
{
	CALL_MEMBER_FUNCTION
}

// Unwinds every frame inside of `node`. RtlUnwind takes their handler frames off, the newest one too, which belongs to the handler
// that runs now: it is put back in front of `node`.
// @retail 0x322041
void __stdcall _UnwindNestedFrames(EHRegistrationNode *node, EHExceptionRecord *record)
{
	void *resume;
	void *current;
	__asm
	{
		mov esi, fs:[0]
		mov current, esi
		mov resume, offset unwound
	}
	RtlUnwind(node, resume, record, 0);
	__asm unwound:
	record->flags &= ~EXCEPTION_UNWINDING;              // set by RtlUnwind; the exception itself is not over
	__asm
	{
		mov edi, fs:[0]
		mov ebx, current
		mov [ebx], edi
		mov fs:[0], ebx
	}
}

// The exception handler of every function with C++ states: hands over to __InternalCxxFrameHandler and returns its result. The
// function's own handler jumps here with the address of its _s_FuncInfo in eax. The parameters are the exception record, the handler
// frame, the context and the dispatcher context.
// @asm 0x322093
extern "C" __declspec(naked) int __cdecl __CxxFrameHandler(EHExceptionRecord *, EHRegistrationNode *, void *, void *)
{
	__asm
	{
		push ebp
		mov ebp, esp
		sub esp, 4
		push ebx
		push esi
		push edi
		cld
		mov [ebp - 4], eax
		xor eax, eax
		push eax                       // recursive: no
		push eax                       // marker: none
		push eax                       // depth: outside of all catch blocks
		push dword ptr [ebp - 4]       // info
		push dword ptr [ebp + 20]      // dispatcher context
		push dword ptr [ebp + 16]      // context
		push dword ptr [ebp + 12]      // handler frame
		push dword ptr [ebp + 8]       // exception record
		call __InternalCxxFrameHandler
		add esp, 32
		mov [ebp - 4], eax
		pop edi
		pop esi
		pop ebx
		mov eax, [ebp - 4]
		mov esp, ebp
		pop ebp
		ret
	}
}

#pragma optimize("", on)

// The exception handler of the guard of a catch block: looks for a catch block in the same function, inside of the one that runs, and
// returns what __InternalCxxFrameHandler returns. If the guard's cookie is not g_security_cookie anymore, something has written over the
// stack: then it sets EXCEPTION_STACK_INVALID and returns _continue_search.
// @retail 0x3220c9
int __cdecl catch_guard_handler(EHExceptionRecord *record, s_catch_guard *guard, void *context, void *)
{
	__asm cld
	if (guard->cookie != g_security_cookie)
	{
		record->flags |= EXCEPTION_STACK_INVALID;
		return _continue_search;
	}
	return __InternalCxxFrameHandler(record, guard->node, context, 0, guard->info, guard->depth, (EHRegistrationNode *)guard, 0);
}

#pragma optimize("g", off)

// Calls the thread's translator, with a guard around it. Returns 0 if the translator just returns; the caller tries catch (...) then.
// If the translator throws a C++ exception, translator_guard_handler looks for a catch block in the function that `node` belongs to. If
// one takes it, nothing returns here. If not, the handler jumps to `go_on`, and this function returns 1. How does the handler know that
// address? With k_only_tell_address for the record this function only stores it through `node`.
// @retail 0x322104
int __cdecl _CallSETranslator(EHExceptionRecord *record, EHRegistrationNode *node, void *context, void *,
	const _s_FuncInfo *info, int depth, EHRegistrationNode *marker)
{
	if (record == k_only_tell_address)
	{
		__asm
		{
			mov eax, offset go_on
			mov ecx, node
			mov [ecx], eax
		}
		return 1;
	}
	s_translator_guard guard = { 0, translator_guard_handler, g_security_cookie, info, node, depth, marker, 0, 0, 0 };
	_EXCEPTION_POINTERS pointers;
	int result;
	__asm
	{
		mov guard.esp_value, esp
		mov guard.ebp_value, ebp
		mov eax, fs:[0]
		mov guard.next, eax
		lea eax, guard
		mov fs:[0], eax
	}
	result = 1;                   // stays so if the translator throws
	pointers.record = record;
	pointers.context = context;
	_getptd()->translator(record->code, &pointers);
	result = 0;
	__asm go_on:
	if (guard.unwound)            // the frame after the guard is the newest again, and after it comes what the unwind has left
	{
		__asm
		{
			mov ebx, fs:[0]
			mov eax, [ebx]
			mov ebx, guard.next
			mov [ebx], eax
			mov fs:[0], ebx
		}
	}
	else
	{
		__asm
		{
			mov eax, guard.next
			mov fs:[0], eax
		}
	}
	return result;
}

// The exception handler of the guard of a translator: looks for a catch block in the function in which the first exception was met. If
// there is none it unwinds and goes on in _CallSETranslator, which returns 1. During an unwind it only notes that there was one, and
// returns _continue_search. If the cookie of the guard is wrong it only notes EXCEPTION_STACK_INVALID and returns the same.
// @retail 0x3221cb
int __cdecl translator_guard_handler(EHExceptionRecord *record, s_translator_guard *guard, void *context, void *)
{
	void *go_on;
	__asm cld
	if (guard->cookie != g_security_cookie)
	{
		record->flags |= EXCEPTION_STACK_INVALID;
		return _continue_search;
	}
	if (record->flags & k_exception_any_unwind)
	{
		guard->unwound = 1;
		return _continue_search;
	}
	__InternalCxxFrameHandler(record, guard->node, context, 0, guard->info, guard->depth, guard->marker, 1);
	if (!guard->unwound)
		_UnwindNestedFrames((EHRegistrationNode *)guard, record);
	_CallSETranslator(k_only_tell_address, (EHRegistrationNode *)&go_on, 0, 0, 0, 0, 0);
	__asm
	{
		mov eax, go_on
		mov ebx, guard
		mov esp, [ebx]s_translator_guard.esp_value
		mov ebp, [ebx]s_translator_guard.ebp_value
		jmp eax
	}
	return 1;                     // not reached
}

#pragma optimize("", on)

// Finds the try blocks to search for an exception in `state`: those at one depth of nested catch blocks. At depth 0 these are the try
// blocks outside of all catch blocks that `state` lies in, at depth 1 those inside of the outermost one, and so on. They are in
// one piece in the table, from *first up to but not including *after_last. Returns the address of the first one. The caller still
// has to test which of them are around `state`.
// @retail 0x32227d
const _s_TryBlockMapEntry *__cdecl _GetRangeOfTrysToCheck(const _s_FuncInfo *info, int depth, int state,
	unsigned int *first, unsigned int *after_last)
{
	const _s_TryBlockMapEntry *tries = info->tries;
	unsigned int start = info->try_count;
	unsigned int end = start;
	unsigned int next_end = start;
	while (depth >= 0)
	{
		if (start == -1)
			_inconsistency();
		start--;
		// the borders are the try blocks one of whose catch blocks `state` lies in, and the start of the table. As in the
		// original the memory in front of the table of try blocks is read before the test for the table's start; the outcome is
		// the same whatever is there
		if ((tries[start].try_high < state && state <= tries[start].catch_high) || start == -1)
		{
			depth--;
			end = next_end;
			next_end = start;
		}
	}
	*first = ++start;
	*after_last = end;
	if (end > info->try_count || start > end)
		_inconsistency();
	return &tries[start];
}

// Puts the object of an exception that is being handled at the start of the thread's list of them. `frame` is memory for the entry;
// returns it.
// @retail 0x3222f7
FrameInfo *__cdecl _CreateFrameInfo(FrameInfo *frame, void *object)
{
	frame->object = object;
	frame->next = _getptd()->frame_chain;
	_getptd()->frame_chain = frame;
	return frame;
}

// Returns 1 if no catch block that still runs uses the object, else 0.
// @retail 0x32231f
int __cdecl IsExceptionObjectToBeDestroyed(void *object)
{
	for (FrameInfo *frame = _getptd()->frame_chain; frame != 0; frame = frame->next)
		if (frame->object == object)
			return 0;
	return 1;
}

// Takes an entry out of the thread's list of exceptions that are being handled. If it is not there, the program ends.
// @retail 0x322340
void __cdecl _FindAndUnlinkFrame(FrameInfo *frame)
{
	if (frame == _getptd()->frame_chain)
	{
		_getptd()->frame_chain = frame->next;
		return;
	}
	for (FrameInfo *before = _getptd()->frame_chain; before->next != 0; before = before->next)
		if (frame == before->next)
		{
			before->next = frame->next;
			return;
		}
	_inconsistency();
}

// Runs the catch block at `address` with a guard around it. Returns what the block returns: the address where the function goes on.
// @retail 0x32238c
void *__cdecl _CallCatchBlock2(EHRegistrationNode *node, const _s_FuncInfo *info, void *address, int depth, unsigned long code)
{
	s_catch_guard guard = { 0, catch_guard_handler, g_security_cookie, info, node, depth + 1 };
	void *go_on;
	__asm
	{
		mov eax, fs:[0]
		mov guard.next, eax
		lea eax, guard
		mov fs:[0], eax
	}
	go_on = _CallSettingFrame(address, node, code);
	__asm
	{
		mov eax, guard.next
		mov fs:[0], eax
	}
	return go_on;
}

// Calls a block of a function, a catch block or the call of a destructor, with the ebp of that function. The parameters are the address
// of the block, the handler frame of the function and a number for the debugger (_notice_..), which is told before and after the
// call. Returns what the block returns: a catch block gives the address where the function goes on.
// @asm 0x3274c0
extern "C" __declspec(naked) void *__stdcall _CallSettingFrame(void *, EHRegistrationNode *, unsigned long)
{
	__asm
	{
		push ebp
		mov ebp, esp
		sub esp, 4
		push ebx
		push ecx
		mov eax, [ebp + 12]            // node
		add eax, k_frame_offset
		mov [ebp - 4], eax             // the frame of its function
		mov eax, [ebp + 8]             // block
		push ebp
		push dword ptr [ebp + 16]      // code
		mov ecx, [ebp + 16]
		mov ebp, [ebp - 4]
		call notify_unwind
		push esi
		push edi
		call eax
		pop edi
		pop esi
		mov ebx, ebp
		pop ebp
		mov ecx, [ebp + 16]
		push ebp
		mov ebp, ebx
		cmp ecx, _notice_catch
		jne not_a_catch
		mov ecx, _notice_after_catch
	not_a_catch:
		push ecx
		call notify_unwind
		pop ebp
		pop ecx
		pop ebx
		leave
		ret 12
	}
}
