// Start of the host controller: its shared memory, its registers, the interrupt, the root hub.
// @flags /O1 /Oi /Ob1
#include "xl.h"
#include "xpp_lib.h"

void __stdcall function_40917e(s_pool_need *pool)
{
	pool->function_409463();
}

void __stdcall function_40918a()
{
	if (XboxHardwareInfo.McpRevision != 0xa1)
	{
		s_resources resources;
		resources.type = 3;
		resources.length = 0x1000;
		resources.address = 0xfed00000;
		resources.vector = HalGetInterruptVector(1, &resources.irql);
		function_408cd0(&resources, sizeof(s_host));
	}
}

struct s_host_globals
{
	dword to_physical;            // 0x0: address of the pool minus its physical address
	byte *areas[1];               // 0x4: what a controller shares with us; the start of the pool
	s_endpoint *endpoints;        // 0x8: free ones
	s_transfer_descriptor *descriptors;       // 0xc: free ones
	s_transfer_descriptor *first_descriptor;  // 0x10
	s_transfer_descriptor *last_descriptor;   // 0x14
	dword field_18;
	dword field_1c;
	word field_20;
	word field_22;
	word field_24;
	word field_26;
	void *isochronous_endpoints;  // 0x28: free ones
	dword field_2c;
	byte unknown_30[0x10];
	KINTERRUPT interrupts[1];     // 0x40
};
extern s_host_globals data_55f000;

extern "C" void __stdcall function_40f750(KDPC *, void *, void *, void *);
extern "C" void __stdcall function_40eb06(KDPC *, void *, void *, void *);
extern "C" BOOLEAN __stdcall function_40f07c(KINTERRUPT *, void *);
extern "C" void __stdcall function_40da66(HAL_SHUTDOWN_REGISTRATION *);
void __fastcall function_4093b3(s_host *host);
void __fastcall function_409628(s_host *host);
void __stdcall function_409689(s_host *host);
void __stdcall function_409694(s_host *host);

union s_frame_interval
{
	dword value;
	struct
	{
		dword interval : 14;
		dword unused : 2;
		dword largest_packet : 15;
		dword toggle : 1;
	};
};

long __stdcall function_4091cc(s_host *host, byte index, s_resources *resources)
{
	index--;
	host->index = index;
	host->resource = resources->length;
	host->registers = (volatile s_registers *)resources->address;
	function_409689(host);
	function_409694(host);
	volatile s_registers *registers = host->registers;
	registers->root_a = 0x1200;
	registers->root_b = 0;
	registers->root_status = 0x80000000;
	KeInitializeDpc(&host->interrupt_dpc, function_40f750, host);
	host->hcca = data_55f000.areas[index];
	dword command = registers->command_status;
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	registers->command_status = command | 1;
	KeStallExecutionProcessor(10);
	function_409628(host);
	registers->control = 0xbe;
	s_frame_interval interval;
	interval.value = registers->frame_interval;
	interval.interval = 0x2ed8;
	interval.largest_packet = 0x2772;
	interval.toggle ^= 1;
	registers->frame_interval = interval.value;
	if (!(XboxHardwareInfo.Flags & 1))
	{
		for (long i = 0; i < 2; i++)
		{
			s_endpoint *endpoint = function_40d73c();
			memset(endpoint, 0, sizeof(*endpoint));
			endpoint->address = (dword)endpoint - data_55f000.to_physical;
			endpoint->type = 0;
			endpoint->control.packet_size = 8;
			function_40ec0d(host, endpoint);
		}
	}
	KfLowerIrql(irql);
	KeInitializeInterrupt(&data_55f000.interrupts[index], (PKSERVICE_ROUTINE)function_40f07c, host, resources->vector, resources->irql, (KINTERRUPT_MODE)0, 0);
	KeConnectInterrupt(&data_55f000.interrupts[index]);
	host->shutdown.NotificationRoutine = function_40da66;
	host->shutdown.Priority = 1;
	InitializeListHead(&host->shutdown.ListEntry);
	HalRegisterShutdownNotification(&host->shutdown, 1);
	registers->interrupt_enable = 0x80000033;
	function_4093b3(host);
	return 0;
}

struct s_hub { byte unknown_00[0x40]; };
extern KTIMER data_4841e0;
extern dword data_484228;
extern word data_484230;          // number of hubs
extern word data_484232;          // how many are used
extern s_hub *data_484234;

void __stdcall function_409347(c_needs *)
{
	data_484230 = data_4086f0 ? 14 : 6;
	data_484232 = 0;
	data_484234 = (s_hub *)function_40c1e9(data_484230 * sizeof(s_hub), 'HBSU');
	memset(data_484234, 0, data_484230 * sizeof(s_hub));
	KeInitializeTimerEx(&data_4841e0, (TIMER_TYPE)0);
	data_484228 = 0;
}

union s_port_status
{
	dword value;
	struct { word current; word changed; };
};

void __fastcall function_4093b3(s_host *host)
{
	volatile s_registers *registers = host->registers;
	KeInitializeTimerEx(&host->port_timer, (TIMER_TYPE)0);
	KeInitializeDpc(&host->port_dpc, function_40eb06, host);
	host->port_count = 4;
	{
		s_port_status status;
		status.value = registers->root_status;
		status.current = 0;
		registers->root_status = status.value;
	}
	s_port_changes changes;
	memset(&changes, 0, sizeof(changes));
	word mask = 1;
	for (dword i = 0; i < host->port_count; i++, mask <<= 1)
	{
		s_port_status status;
		status.value = registers->root_port[i];
		if (status.value & 1)
		{
			changes.changed |= mask;
			changes.current |= mask;
		}
		status.current = 0;
		registers->root_port[i] = status.value;
	}
	registers->interrupt_enable = 0x40;
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	function_40ea0d(host, &changes);
	KfLowerIrql(irql);
}

void s_pool_need::function_409463()
{
	dword isochronous_size = (field_e << 6) + 0x30;
	dword frames;
	if (field_0 < field_4)
		field_0 = field_4;
	dword size = field_4 * isochronous_size + ((field_8 + 8) << 5) + field_0 * sizeof(s_endpoint);
	dword pages = (size + 0xfff) >> 12;
	if (pages << 12 < size + (pages << 4))
		pages++;
	size = pages << 12;
	byte *memory = (byte *)MmAllocateContiguousMemory(size);
	MmLockUnlockBufferPages(memory, size, 0);
	data_55f000.to_physical = (dword)memory - MmGetPhysicalAddress(memory);
	byte *end;
	dword bytes = size;
	memset(memory, 0, bytes);
	dword i;
	data_55f000.areas[0] = memory;
	end = memory + bytes;
	data_55f000.endpoints = 0;
	frames = field_e;
	memory += 0x100;
	i = 0;
	data_55f000.field_2c = frames;
	data_55f000.isochronous_endpoints = 0;
	for (; i < field_4; i++)
	{
		*(void **)memory = data_55f000.isochronous_endpoints;
		data_55f000.isochronous_endpoints = memory;
		memory += isochronous_size;
		((s_endpoint *)memory)->next = data_55f000.endpoints;
		data_55f000.endpoints = (s_endpoint *)memory;
		memory += sizeof(s_endpoint);
	}
	for (; i < field_0; i++)
	{
		((s_endpoint *)memory)->next = data_55f000.endpoints;
		data_55f000.endpoints = (s_endpoint *)memory;
		memory += sizeof(s_endpoint);
	}
	dword count = 0;
	s_transfer_descriptor *last;
	data_55f000.descriptors = 0;
	data_55f000.first_descriptor = (s_transfer_descriptor *)memory;
	while (memory + sizeof(s_transfer_descriptor) <= end)
	{
		last = (s_transfer_descriptor *)memory;
		last->address = (dword)last - data_55f000.to_physical;
		function_40ebf0(last);
		memory += sizeof(s_transfer_descriptor);
		count++;
	}
	data_55f000.last_descriptor = last;
	data_55f000.field_18 = 0;
	data_55f000.field_1c = 1000;
	data_55f000.field_20 = field_c;
	data_55f000.field_24 = field_d;
	if (count > field_8)
	{
		byte rest = (byte)(count - field_8);
		if (data_55f000.field_24 != 0)
		{
			byte half = rest >> 1;
			data_55f000.field_24 += half;
			rest -= half;
		}
		data_55f000.field_20 += rest;
		field_8 = count;
	}
	data_55f000.field_22 = data_55f000.field_20;
	data_55f000.field_26 = data_55f000.field_24;
}

void __fastcall function_409628(s_host *host)
{
	host->registers->hcca = (dword)host->hcca - data_55f000.to_physical;
	host->registers->period_current = 0;
	host->registers->control_head = 0;
	host->registers->control_current = 0;
	host->registers->bulk_head = 0;
	host->registers->bulk_current = 0;
	host->registers->done_head = 0;
	host->field_416 = 0x2772;
	host->registers->periodic_start = 0x2a29;
	host->field_414 = 0x236f;
	host->registers->low_speed_threshold = function_40b054(8, 3, 1);
}

void __stdcall function_409689(s_host *host)
{
	host->registers->revision;
}

union s_control
{
	dword value;
	struct
	{
		dword ratio : 2;
		dword lists : 4;
		dword state : 2;
		dword interrupt_routing : 1;
		dword rest : 23;
	};
};

void __stdcall function_409694(s_host *host)
{
	s_control control;
	control.value = host->registers->control;
	if (control.interrupt_routing)
	{
		dword command = host->registers->command_status;
		command |= 8;
		host->registers->command_status = command;
		while (host->registers->control & 0x100)
			;
	}
	else if (control.state != 0 && control.state != 2)
	{
		control.state = 1;
		host->registers->control = control.value;
		LARGE_INTEGER delay;
		delay.QuadPart = -200000;
		KeDelayExecutionThread(0, 0, &delay);
	}
}

