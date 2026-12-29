// The frames of functions with __try, and _chkstk, which makes room on the stack; written by hand. Begin with _SEH_prolog, which
// opens such a frame, and _except_handler3, its exception handler. The words are explained in crt_eh.h.
// @flags /O1
#include "crt_eh.h"

// @symbol __NLG_Notify 0x320cda
// @symbol _handler_signature 0x320630
// @symbol _abnormal_termination 0x320cae

// The blocks of a function are its __try statements, numbered from 0. The scope table has three entries of 4 bytes for each: the
// number of the block around it (-1: none), the filter (0: this is a __finally), and the handler or the __finally block.
//
// The frame, by its distance from ebp and from the handler frame inside of it:
//   ebp - 4    + 12   the current block, -1: none
//   ebp - 8    + 8    the scope table
//   ebp - 12   + 4    the handler
//   ebp - 16   0      the next handler frame
//   ebp - 20   - 4    what GetExceptionInformation() returns: the address of two pointers, to the exception record and the context
//   ebp - 24   - 8    esp
//
// _local_unwind2 pushes a handler frame of its own, with these offsets: + 4 _unwind_handler, + 8 the number of the block around the
// one whose __finally runs (-2 before the first), + 12 the frame that it works on. By these abnormal_termination knows it.

extern "C"
{
	void __cdecl _global_unwind2(void *frame);
	void __cdecl _local_unwind2(void *frame, int level);
	void __cdecl _NLG_Notify();
	int __cdecl _except_handler3();
	int __cdecl _unwind_handler();
	extern long g_unwind_notice[];     // for a debugger: signature, address, code (_notice_..), frame
}

// Opens the frame of a function with __try. The function calls it at its start, after it has pushed the size of its locals in bytes and
// then the address of its scope table. Saves ebx, esi and edi.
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

// Closes the frame that _SEH_prolog has opened, at the end of the function.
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

// Marks the exception handler, which comes right after it, with the letters "VC20XC00". The instructions that spell them never run.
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

// The exception handler of every function with __try. Its parameters are the exception record, the handler frame and the context. It asks
// the filters from the current block outward. A filter that returns more than 0 takes the exception: everything inside of its block is
// unwound, the block's handler runs, and nothing returns here. With less than 0 the program goes on where the exception happened
// (returns _continue_execution), with 0 the next block is asked. Returns _continue_search if no filter wants the exception. During an
// unwind it runs the __finally blocks and returns _continue_search.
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
		mov ebx, [ebp + 12]            // the handler frame
		mov eax, [ebp + 8]             // exception record
		test dword ptr [eax + 4], EXCEPTION_UNWINDING + EXCEPTION_EXIT_UNWIND     // its flags
		jne unwinding
		mov [ebp - 8], eax             // the pointers GetExceptionInformation() hands out
		mov eax, [ebp + 16]
		mov [ebp - 4], eax
		lea eax, [ebp - 8]
		mov [ebx - 4], eax
		mov esi, [ebx + 12]            // current block
		mov edi, [ebx + 8]             // the scope table
	next_block:
		cmp esi, -1
		je not_handled
		lea ecx, [esi + esi*2]
		mov eax, [edi + ecx*4 + 4]     // the filter
		or eax, eax
		je outer_block                 // a __finally
		push esi
		push ebp
		lea ebp, [ebx + 16]            // the filter runs with the ebp of its function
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
		push _notice_except            // is not used: see _NLG_Notify
		mov eax, [edi + ecx*4 + 8]
		call _NLG_Notify
		mov eax, [edi + ecx*4]         // the current block is the one around it now
		mov [ebx + 12], eax
		mov eax, [edi + ecx*4 + 8]     // the handler; it does not return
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
		mov eax, _continue_execution
		jmp finish
	not_handled:
		mov eax, _continue_search
		jmp finish
	unwinding:
		push ebp
		lea ebp, [ebx + 16]
		push -1
		push ebx
		call _local_unwind2
		add esp, 8
		pop ebp
		mov eax, _continue_search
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

// Runs the __finally blocks of the function that longjmp jumps back into, from its current block outward, up to the block where setjmp
// was called. Nothing in this program calls it.
// @asm 0x32070a
extern "C" __declspec(naked) void __stdcall _seh_longjmp_unwind(void *jump_buffer)
{
	__asm
	{
		push ebp
		mov ecx, [esp + 8]
		mov ebp, [ecx]                 // the jump buffer: at 0 ebp, at 24 the handler frame, at 28 the current block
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

// Unwinds every frame inside of the given handler frame.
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

// The exception handler of _local_unwind2's own frame. Its parameters are the exception record, the handler frame, the context and the
// dispatcher context. If a second unwind arrives while __finally blocks run, it stores this frame in the dispatcher context and
// returns _collided_unwind. For any other exception it returns _continue_search.
// @asm 0x320c24
extern "C" __declspec(naked) int __cdecl _unwind_handler()
{
	__asm
	{
		mov ecx, [esp + 4]
		test dword ptr [ecx + 4], EXCEPTION_UNWINDING + EXCEPTION_EXIT_UNWIND     // its flags
		mov eax, _continue_search
		je finish
		mov eax, [esp + 8]
		mov edx, [esp + 16]
		mov [edx], eax
		mov eax, _collided_unwind
	finish:
		ret
	}
}

// Runs the __finally blocks of a frame from the current block outward, up to block `level`, which is not run. -1: all of them. The caller
// sets ebp to that of the function whose blocks these are, because they use its variables.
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
		push -2                        // no number of a block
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
		mov ecx, [ebx + esi*4]         // the block around it becomes the current one, in both frames
		mov [esp + 8], ecx
		mov [eax + 12], ecx
		cmp dword ptr [ebx + esi*4 + 4], 0
		jne has_filter
		push _notice_finally           // is not used: see _NLG_Notify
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

// Returns 1 if the __finally block that calls it runs because of an unwind, else 0. Its real name begins with an underscore; the
// compiler reserves that for itself.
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
		mov edx, [edx + 12]            // its current block
		cmp [ecx + 8], edx
		jne finish
		mov eax, 1
	finish:
		ret
	}
}

// Notes for a debugger where a jump out of a block goes. The address is in eax, the frame in ebp and the code (_notice_..) in ecx. The
// code lies on the stack too and is taken off. There is a second entry, _NLG_Notify, for calls without a code in ecx. As in the
// original _NLG_Notify does not note the code, which is on the stack, but the first argument of the function that the frame belongs
// to, [ebp + 8]: a debugger would be told a wrong code.
// @asm 0x320cd1
extern "C" __declspec(naked) void __stdcall notify_unwind(long)
{
	__asm
	{
		push ebx
		push ecx
		mov ebx, offset g_unwind_notice
		jmp store
		push ebx                       // _NLG_Notify begins here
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

// Makes room for eax bytes on the stack: returns with esp lowered by that much. It touches every page on the way down, so that a stack
// that is too small is noticed at the page below it. The compiler calls it for functions with a page of locals or more, and for
// _alloca.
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
		// a page at a time, and each one is touched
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
		mov ecx, [eax]                 // ecx as it was, and the return address
		mov eax, [eax + 4]
		push eax
		ret
	}
}
