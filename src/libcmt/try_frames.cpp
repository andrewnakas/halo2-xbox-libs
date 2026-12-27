// The frames of functions with __try, and the stack probe; written by hand. Begin with _SEH_prolog, which opens such a frame,
// and _except_handler3, its exception handler.
// @flags /O1
#include "crt_eh.h"

// @symbol __NLG_Notify 0x320cda
// @symbol _handler_signature 0x320630
// @symbol _abnormal_termination 0x320cae

// The frame, from ebp down: -4 current block (-1: none), -8 scope table, -12 handler, -16 next handler frame, -20 what
// GetExceptionInformation() gives, -24 esp. While _local_unwind2 works, -2 stands for a block in its
// own frame. A block has three entries in the scope table: the block around it, the filter
// (0: this is a __finally), the handler.

extern "C"
{
	void __cdecl _global_unwind2(void *frame);
	void __cdecl _local_unwind2(void *frame, int level);
	void __cdecl _NLG_Notify();
	int __cdecl _except_handler3();
	int __cdecl _unwind_handler();
	extern long g_unwind_notice[];     // for a debugger: signature, address, code, frame
}

// Opens the frame of a function with __try. Pushed are the scope table and the size of the locals.
// @asm 0x3205e4
extern "C" __declspec(naked) void __cdecl _SEH_prolog()
{
	__asm
	{
		push offset _except_handler3
		mov eax, fs:[0]
		push eax
		mov eax, [esp + 16]            // size of the locals; ebp takes its place
		mov [esp + 16], ebp
		lea ebp, [esp + 16]
		sub esp, eax
		push ebx
		push esi
		push edi
		mov eax, [ebp - 8]             // return address
		mov [ebp - 24], esp
		push eax
		mov eax, [ebp - 4]             // scope table
		mov dword ptr [ebp - 4], 0ffffffffh
		mov [ebp - 8], eax
		lea eax, [ebp - 16]
		mov fs:[0], eax
		ret
	}
}

// Closes such a frame.
// @asm 0x32061f
extern "C" __declspec(naked) void __cdecl _SEH_epilog()
{
	__asm
	{
		mov ecx, [ebp - 16]
		mov fs:[0], ecx
		pop ecx
		pop edi
		pop esi
		pop ebx
		leave
		push ecx
		ret
	}
}

// The letters "VC20XC00" in front of the handler, spelled in instructions. They are never run.
// @asm 0x320630
extern "C" __declspec(naked) void __cdecl handler_signature()
{
	__asm
	{
		push esi
		inc ebx
		xor dh, [eax]
		pop eax
		inc ebx
		xor [eax], dh
	}
}

// The exception handler of every frame with __try (exception record, frame, context). Asks the filters from the inner to the
// outer block. A filter's 1 enters its handler and does not return here, -1 lets the program go on (result 0); if nobody wants
// the exception the search goes on (result 1). During an unwind it runs the __finally blocks.
// @asm 0x320638
extern "C" __declspec(naked) int __cdecl _except_handler3()
{
	__asm
	{
		push ebp
		mov ebp, esp
		sub esp, 8
		push ebx
		push esi
		push edi
		push ebp
		cld
		mov ebx, [ebp + 12]            // frame
		mov eax, [ebp + 8]             // exception record
		test dword ptr [eax + 4], 6    // EXCEPTION_UNWINDING, EXCEPTION_EXIT_UNWIND
		jne unwinding
		mov [ebp - 8], eax             // the pointers GetExceptionInformation() hands out
		mov eax, [ebp + 16]
		mov [ebp - 4], eax
		lea eax, [ebp - 8]
		mov [ebx - 4], eax
		mov esi, [ebx + 12]            // current block
		mov edi, [ebx + 8]             // scope table: outer block, filter, handler
	next_block:
		cmp esi, -1
		je not_handled
		lea ecx, [esi + esi*2]
		mov eax, [edi + ecx*4 + 4]
		or eax, eax
		je outer_block                 // a __finally
		push esi
		push ebp
		lea ebp, [ebx + 16]
		xor ebx, ebx
		xor ecx, ecx
		xor edx, edx
		xor esi, esi
		xor edi, edi
		call eax
		pop ebp
		pop esi
		mov ebx, [ebp + 12]
		or eax, eax
		je outer_block
		js go_on
		mov edi, [ebx + 8]             // the filter took it: unwind, then enter the handler for good
		push ebx
		call _global_unwind2
		add esp, 4
		lea ebp, [ebx + 16]
		push esi
		push ebx
		call _local_unwind2
		add esp, 8
		lea ecx, [esi + esi*2]
		push 1                         // code for the debugger: a handler
		mov eax, [edi + ecx*4 + 8]
		call _NLG_Notify
		mov eax, [edi + ecx*4]
		mov [ebx + 12], eax
		mov eax, [edi + ecx*4 + 8]
		xor ebx, ebx
		xor ecx, ecx
		xor edx, edx
		xor esi, esi
		xor edi, edi
		call eax
	outer_block:
		mov edi, [ebx + 8]
		lea ecx, [esi + esi*2]
		mov esi, [edi + ecx*4]
		jmp next_block
	go_on:
		mov eax, 0                     // continue execution
		jmp finish
	not_handled:
		mov eax, 1                     // continue the search
		jmp finish
	unwinding:
		push ebp
		lea ebp, [ebx + 16]
		push -1
		push ebx
		call _local_unwind2
		add esp, 8
		pop ebp
		mov eax, 1
	finish:
		pop ebp
		pop edi
		pop esi
		pop ebx
		mov esp, ebp
		pop ebp
		ret
	}
}

// For longjmp: runs the __finally blocks of the frame that is jumped into, down to the block that the jump buffer names.
// @asm 0x32070a
extern "C" __declspec(naked) void __stdcall _seh_longjmp_unwind(void *jump_buffer)
{
	__asm
	{
		push ebp
		mov ecx, [esp + 8]
		mov ebp, [ecx]                 // jump buffer: ebp, ..., 24 handler frame, 28 current block
		mov eax, [ecx + 28]
		push eax
		mov eax, [ecx + 24]
		push eax
		call _local_unwind2
		add esp, 8
		pop ebp
		ret 4
	}
}

// Unwinds every frame inside of the given one.
// @asm 0x320c04
extern "C" __declspec(naked) void __cdecl _global_unwind2(void *frame)
{
	__asm
	{
		push ebp
		mov ebp, esp
		push ebx
		push esi
		push edi
		push ebp
		push 0
		push 0
		push offset resume
		push dword ptr [ebp + 8]
		call RtlUnwind
	resume:
		pop ebp
		pop edi
		pop esi
		pop ebx
		mov esp, ebp
		pop ebp
		ret
	}
}

// Stands guard while the blocks of a frame are unwound (exception record, frame, context, dispatcher context): a second unwind
// that arrives here is reported as a collision (3), with this frame; any other exception goes on (1).
// @asm 0x320c24
extern "C" __declspec(naked) int __cdecl _unwind_handler()
{
	__asm
	{
		mov ecx, [esp + 4]
		test dword ptr [ecx + 4], 6
		mov eax, 1
		je finish
		mov eax, [esp + 8]
		mov edx, [esp + 16]
		mov [edx], eax
		mov eax, 3
	finish:
		ret
	}
}

// Runs the __finally blocks of a frame from the current block outwards, up to `level`, which is not run. -1: all of them.
// @asm 0x320c46
extern "C" __declspec(naked) void __cdecl _local_unwind2(void *frame, int level)
{
	__asm
	{
		push ebx
		push esi
		push edi
		mov eax, [esp + 16]            // frame
		push eax
		push -2
		push offset _unwind_handler
		push dword ptr fs:[0]
		mov fs:[0], esp
	next_block:
		mov eax, [esp + 32]            // frame
		mov ebx, [eax + 8]             // scope table
		mov esi, [eax + 12]            // current block
		cmp esi, -1
		je finish
		cmp esi, [esp + 36]            // level
		je finish
		lea esi, [esi + esi*2]
		mov ecx, [ebx + esi*4]
		mov [esp + 8], ecx
		mov [eax + 12], ecx
		cmp dword ptr [ebx + esi*4 + 4], 0
		jne has_filter
		push 101h                      // ... a __finally block
		mov eax, [ebx + esi*4 + 8]
		call _NLG_Notify
		call dword ptr [ebx + esi*4 + 8]
	has_filter:
		jmp next_block
	finish:
		pop dword ptr fs:[0]
		add esp, 12
		pop edi
		pop esi
		pop ebx
		ret
	}
}

// 1 if the __finally block that calls it runs because of an unwind, else 0. Its real name begins with an underscore; the compiler
// reserves that for itself.
// @asm 0x320cae
extern "C" __declspec(naked) int __cdecl abnormal_termination()
{
	__asm
	{
		xor eax, eax
		mov ecx, fs:[0]
		cmp dword ptr [ecx + 4], offset _unwind_handler
		jne finish
		mov edx, [ecx + 12]            // the frame that _local_unwind2 works on
		mov edx, [edx + 12]
		cmp [ecx + 8], edx
		jne finish
		mov eax, 1
	finish:
		ret
	}
}

// Notes for a debugger where a jump out of a block goes: address in eax, frame in ebp, code in ecx. The code also lies on the
// stack and is taken off.
// @asm 0x320cd1
extern "C" __declspec(naked) void __stdcall notify_unwind(long)
{
	__asm
	{
		push ebx
		push ecx
		mov ebx, offset g_unwind_notice
		jmp store
		push ebx                       // _NLG_Notify
		push ecx
		mov ebx, offset g_unwind_notice
		mov ecx, [ebp + 8]
	store:
		mov [ebx + 8], ecx
		mov [ebx + 4], eax
		mov [ebx + 12], ebp
		pop ecx
		pop ebx
		ret 4
	}
}

// Makes room for eax bytes on the stack and touches every page on the way down, so that the guard page is never jumped over.
// @asm 0x320560
extern "C" __declspec(naked) void __cdecl _chkstk()
{
	__asm
	{
		test eax, eax
		je nothing
		cmp eax, 1000h                 // a page
		jae pages
		neg eax
		add eax, esp
		add eax, 4
		test [eax], eax
		xchg esp, eax
		mov eax, [eax]                 // the return address moves along
		push eax
	nothing:
		ret
	pages:
		push ecx
		lea ecx, [esp + 8]
	next_page:
		sub ecx, 1000h
		sub eax, 1000h
		test [ecx], eax
		cmp eax, 1000h
		jae next_page
		sub ecx, eax
		mov eax, esp
		test [ecx], eax
		mov esp, ecx
		mov ecx, [eax]
		mov eax, [eax + 4]
		push eax
		ret
	}
}
