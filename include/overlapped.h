// The record of a transfer that can go on after the call that started it has returned: OVERLAPPED of Win32. For sockets the network library
// has a view of its own of the same record, in xnet.h.
#pragma once
#include "layout_checks.h"

typedef struct s_overlapped
{
	unsigned long internal;                  // how the transfer ends: a status of the kernel, STATUS_PENDING until then
	unsigned long internal_high;             // bytes that were moved
	unsigned long offset;                    // 0x8: where in the file it begins
	unsigned long offset_high;               // 0xc
	void *event;                             // 0x10: is set at the end; 0 = none
} s_overlapped;
CHECK_SIZE(s_overlapped, 0x14);
