// C runtime: helpers of the C++ frame handler that change frames: entering a catch block, going on behind it,
// unwinding nested frames, and calling the translator of structured exceptions.
// @flags /O1
#include "crt_lib.h"
#include "crt_eh.h"

int __cdecl function_3220c9(EHExceptionRecord *, s_catch_guard *, void *, void *);
int __cdecl function_3221cb(EHExceptionRecord *, s_translator_guard *, void *, void *);

#pragma optimize("g", off)

// drops the current handler frame and goes on at target in the frame of node
void __stdcall _JumpToContinuation(void *target, EHRegistrationNode *node)
{
	long frame = (long)node + 12;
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

// calls a member function without arguments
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
	function_36d1dc(node, resume, record, 0);
unwound:
	record->flags &= ~2;
	__asm
	{
		mov edi, fs:[0]
		mov ebx, current
		mov [ebx], edi
		mov fs:[0], ebx
	}
}

// handler of a function with C++ states; eax points to its _s_FuncInfo (exception record, frame, context, dispatcher)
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

int __cdecl function_3220c9(EHExceptionRecord *record, s_catch_guard *guard, void *context, void *)
{
	__asm cld
	if (guard->cookie != data_46270c)
	{
		record->flags |= 8;
		return 1;
	}
	return __InternalCxxFrameHandler(record, guard->node, context, 0, guard->info, guard->depth, (EHRegistrationNode *)guard, 0);
}

#pragma optimize("g", off)

// Calls the translator of the thread, which may throw a C++ exception. With record 0x123 it only stores, through node,
// the address where it goes on when the translator did not return.
int __cdecl _CallSETranslator(EHExceptionRecord *record, EHRegistrationNode *node, void *context, void *,
	const _s_FuncInfo *info, int depth, EHRegistrationNode *marker)
{
	if (record == (EHExceptionRecord *)0x123)
	{
		__asm
		{
			mov eax, offset go_on
			mov ecx, node
			mov [ecx], eax
		}
		return 1;
	}
	s_translator_guard guard = { 0, function_3221cb, data_46270c, info, node, depth, marker, 0, 0, 0 };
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

int __cdecl function_3221cb(EHExceptionRecord *record, s_translator_guard *guard, void *context, void *)
{
	void *go_on;
	__asm cld
	if (guard->cookie != data_46270c)
	{
		record->flags |= 8;
		return 1;
	}
	if (record->flags & 0x66)
	{
		guard->unwound = 1;
		return 1;
	}
	__InternalCxxFrameHandler(record, guard->node, context, 0, guard->info, guard->depth, guard->marker, 1);
	if (!guard->unwound)
		_UnwindNestedFrames((EHRegistrationNode *)guard, record);
	_CallSETranslator((EHExceptionRecord *)0x123, (EHRegistrationNode *)&go_on, 0, 0, 0, 0, 0);
	__asm
	{
		mov eax, go_on
		mov ebx, guard
		mov esp, [ebx]s_translator_guard.esp_value
		mov ebp, [ebx]s_translator_guard.ebp_value
		jmp eax
	}
	return 1;
}

#pragma optimize("", on)

// the try blocks around a state, from the given depth of catch blocks on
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

FrameInfo *__cdecl _CreateFrameInfo(FrameInfo *frame, void *object)
{
	frame->object = object;
	frame->next = _getptd()->frame_chain;
	_getptd()->frame_chain = frame;
	return frame;
}

int __cdecl IsExceptionObjectToBeDestroyed(void *object)
{
	for (FrameInfo *frame = _getptd()->frame_chain; frame != 0; frame = frame->next)
		if (frame->object == object)
			return 0;
	return 1;
}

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

void *__cdecl _CallCatchBlock2(EHRegistrationNode *node, const _s_FuncInfo *info, void *handler, int depth, unsigned long code)
{
	s_catch_guard guard = { 0, function_3220c9, data_46270c, info, node, depth + 1 };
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
