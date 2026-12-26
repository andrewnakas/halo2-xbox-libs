// C runtime: the structures of C++ exception handling, shared by the frame handler and its helpers.
#pragma once

struct _s_TryBlockMapEntry        // 0x14 bytes
{
	int try_low;                  // states of the guarded block
	int try_high;
	int catch_high;               // highest state inside its handlers
	int catch_count;
	const void *catches;
};

struct _s_FuncInfo                // what the compiler writes for each function with states to unwind
{
	unsigned long magic;          // 0x0
	int state_count;              // 0x4
	const void *unwind_map;       // 0x8
	unsigned int try_count;       // 0xc
	const _s_TryBlockMapEntry *tries;   // 0x10
	unsigned int ip_count;
	const void *ip_map;
};

struct EHRegistrationNode         // the frame of such a function: its ebp is 12 above
{
	EHRegistrationNode *next;
	void *handler;
	int state;
};

struct EHExceptionRecord
{
	unsigned long code;           // 0x0
	unsigned long flags;          // 0x4
	EHExceptionRecord *nested;    // 0x8
	void *address;                // 0xc
	unsigned long count;          // 0x10
	unsigned long magic;          // 0x14
	void *object;                 // 0x18
	const void *throw_info;       // 0x1c
};

struct s_catch_guard              // handler frame around a catch block
{
	void *next;                   // 0x0
	void *handler;                // 0x4
	unsigned long cookie;         // 0x8
	const _s_FuncInfo *info;      // 0xc
	EHRegistrationNode *node;     // 0x10
	int depth;                    // 0x14
};

struct s_translator_guard         // handler frame around the call of a translator
{
	void *next;                   // 0x0
	void *handler;                // 0x4
	unsigned long cookie;         // 0x8
	const _s_FuncInfo *info;      // 0xc
	EHRegistrationNode *node;     // 0x10
	int depth;                    // 0x14
	EHRegistrationNode *marker;   // 0x18
	void *esp_value;              // 0x1c
	void *ebp_value;              // 0x20
	int unwound;                  // 0x24
};

extern "C"
{
	extern unsigned long data_46270c;                   // the security cookie
	int __cdecl __InternalCxxFrameHandler(EHExceptionRecord *, EHRegistrationNode *, void *context, void *dispatcher,
		const _s_FuncInfo *, int depth, EHRegistrationNode *marker, int recursive);
	void *__stdcall _CallSettingFrame(void *handler, EHRegistrationNode *, unsigned long);
	void __stdcall function_36d1dc(void *frame, void *resume, void *record, void *value);   // RtlUnwind
}

void __cdecl _inconsistency();
__declspec(noreturn) void __cdecl terminate();
