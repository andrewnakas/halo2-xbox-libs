// C runtime: everything known of the thread data that crt_lib.h only names in part.
#pragma once
#include "crt_lib.h"

struct EHRegistrationNode;
struct EHExceptionRecord;

struct s_thread_state             // the same 0x88 bytes as s_thread_data
{
	unsigned long id;             // 0x0
	long handle;                  // 0x4
	int error;                    // 0x8
	unsigned long os_error;       // 0xc
	unsigned int field_10;
	unsigned int random_seed;     // 0x14
	unsigned int unknown_18[3];
	void *buffer_24;              // blocks that functions allocated for their results
	int unknown_28;
	void *buffer_2c;
	int unknown_30;
	void *buffer_34;
	int unknown_38;
	void *buffer_3c;
	int unknown_40;
	void *buffer_44;
	void *buffer_48;
	unsigned int unknown_4c[2];
	void *exception_actions;      // 0x54: data_462778, or a copy of its own
	unsigned int unknown_58[2];
	int *multibyte_data;          // 0x60: begins with the number of its users
	int unknown_64;
	void (__cdecl *terminate_handler)();                // 0x68
	int unknown_6c;
	void (__cdecl *translator)(unsigned int, void *);   // 0x70
	int unknown_74;
	EHExceptionRecord *current_exception;               // 0x78
	void *current_context;        // 0x7c
	int unwinding;                // 0x80: number of unwinds under way
	FrameInfo *frame_chain;       // 0x84
};

#define THREAD_STATE() ((s_thread_state *)_getptd())
