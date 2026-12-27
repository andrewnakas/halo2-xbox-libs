// C++ exceptions: the helpers that change frames: entering a catch block and going on behind it, unwinding nested frames, and
// calling the translator that turns exceptions of the system into C++ ones. Begin with __CxxFrameHandler, the handler in the
// frame of every function with C++ states. The chain of handler frames starts at fs:[0].
// @flags /O1
#include "crt_eh.h"

int __cdecl catch_guard_handler(EHExceptionRecord *, s_catch_guard *, void *, void *);
int __cdecl translator_guard_handler(EHExceptionRecord *, s_translator_guard *, void *, void *);
extern "C" void __stdcall notify_unwind(long code);     // try_frames.cpp

#define k_only_tell_address ((EHExceptionRecord *)0x123)  // for _CallSETranslator

// The settings of this part decide how the compiler loads parameters.
#pragma optimize("g", off)

// Leaves a catch block: takes the current handler frame off and goes on at `target` in the function that `node` belongs to.
// Does not return.
// @retail 0x32200a
void __stdcall _JumpToContinuation(void *target, EHRegistrationNode *node)
{
	long frame = (long)node + k_frame_offset;
	__asm
	{
		mov ebx, fs:[0]
		mov eax, [ebx]
		mov fs:[0], eax
		mov eax, target
		mov ebx, node
		mov esp, [ebx - 4]
		mov ebp, frame
		jmp eax
	}
}

// Calls a member function without arguments.
// @asm 0x32203a
__declspec(naked) void __stdcall _CallMemberFunction0(void *object, void *function)
{
	__asm
	{
		pop eax
		pop ecx
		xchg [esp], eax
		jmp eax
	}
}

// Unwinds every frame inside of `node`, and comes back here with the handler frame that was current before.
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
unwound:
	record->flags &= ~EXCEPTION_UNWINDING;
	__asm
	{
		mov edi, fs:[0]
		mov ebx, current
		mov [ebx], edi
		mov fs:[0], ebx
	}
}

// The exception handler of every function with C++ states (exception record, frame, context, dispatcher context); eax points to
// its _s_FuncInfo. Returns 1 (the search goes on) or does not return because a catch block has taken over.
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
		push eax
		push eax
		push eax
		push dword ptr [ebp - 4]
		push dword ptr [ebp + 20]
		push dword ptr [ebp + 16]
		push dword ptr [ebp + 12]
		push dword ptr [ebp + 8]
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

// The exception handler while a catch block runs: hands over to the function's own handler, one level of catch blocks deeper.
// Damaged guard frames cannot be continued (EXCEPTION_STACK_INVALID).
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

// Calls the translator of the thread, which may turn an exception of the system into a C++ exception by throwing one. Returns 1
// if it threw one and nobody around here caught it, 0 if it just returned. With k_only_tell_address as the record it only stores,
// through `node`, the address where it goes on.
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
	struct { EHExceptionRecord *record; void *context; } pointers;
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
	result = 1;
	pointers.record = record;
	pointers.context = context;
	_getptd()->translator(record->code, &pointers);
	result = 0;
go_on:
	if (guard.unwound)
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

// The exception handler while a translator runs: looks for a catch block in the function that the first exception came from. If
// there is none, _CallSETranslator goes on and returns 1.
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

// The try blocks that may catch an exception in `state`, counted from `depth` nested catch blocks outwards: from *first up to,
// but not including, *last. Returns the address of the first.
// @retail 0x32227d
const _s_TryBlockMapEntry *__cdecl _GetRangeOfTrysToCheck(const _s_FuncInfo *info, int depth, int state,
	unsigned int *first, unsigned int *last)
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
		if ((tries[start].try_high < state && state <= tries[start].catch_high) || start == -1)
		{
			depth--;
			end = next_end;
			next_end = start;
		}
	}
	*first = ++start;
	*last = end;
	if (end > info->try_count || start > end)
		_inconsistency();
	return &tries[start];
}

// Puts the object of an exception that is being handled in front of the thread's chain. Returns `frame`.
// @retail 0x3222f7
FrameInfo *__cdecl _CreateFrameInfo(FrameInfo *frame, void *object)
{
	frame->object = object;
	frame->next = _getptd()->frame_chain;
	_getptd()->frame_chain = frame;
	return frame;
}

// 1 if no catch block that still runs uses the object, else 0.
// @retail 0x32231f
int __cdecl IsExceptionObjectToBeDestroyed(void *object)
{
	for (FrameInfo *frame = _getptd()->frame_chain; frame != 0; frame = frame->next)
		if (frame->object == object)
			return 0;
	return 1;
}

// Takes an entry out of the thread's chain; if it is not there, the program ends.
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

// Runs a catch block with a guard frame around it. Returns the address where the function goes on, as the block itself does.
// @retail 0x32238c
void *__cdecl _CallCatchBlock2(EHRegistrationNode *node, const _s_FuncInfo *info, void *handler, int depth, unsigned long code)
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
	go_on = _CallSettingFrame(handler, node, code);
	__asm
	{
		mov eax, guard.next
		mov fs:[0], eax
	}
	return go_on;
}

// Calls a block of a function (a handler or a destructor call) in the frame of that function. `code` is for the debugger.
// Returns what the block returns: for a handler the address to go on at.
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
		add eax, 12                    // k_frame_offset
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
		cmp ecx, 100h                  // _code_catch
		jne not_a_handler
		mov ecx, 2                     // the debugger is told of the end of a catch block with another code
	not_a_handler:
		push ecx
		call notify_unwind
		pop ebp
		pop ecx
		pop ebx
		leave
		ret 12
	}
}
