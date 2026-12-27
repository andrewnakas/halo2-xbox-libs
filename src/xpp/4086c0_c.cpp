// Start of the host controller: its shared memory, its registers, the interrupt, the root hub.
// @flags /O1 /Oi /Ob1
#include "xl.h"
#include "xpp_lib.h"

void __stdcall allocate_host_memory_40917e(s_pool_need *pool)
{
	pool->allocate_409463();
}

// Finds the interrupt of the USB controller and adds it. Hardware of revision 0xa1 is left alone.
void __stdcall find_controllers_40918a()
{
	if (XboxHardwareInfo.McpRevision != 0xa1)
	{
		s_resources resources;
		resources.type = 3;
		resources.length = 0x1000;
		resources.address = 0xfed00000;
		resources.vector = HalGetInterruptVector(1, &resources.irql);
		add_controller_408cd0(&resources, sizeof(s_host));
	}
}

extern "C" void __stdcall host_interrupt_dpc_40f750(KDPC *, void *, void *, void *);
extern "C" void __stdcall port_reset_timed_out_40eb06(KDPC *, void *, void *, void *);
extern "C" BOOLEAN __stdcall host_interrupt_40f07c(KINTERRUPT *, void *);
extern "C" void __stdcall shut_down_host_40da66(HAL_SHUTDOWN_REGISTRATION *);
void __fastcall start_ports_4093b3(s_host *host);
void __fastcall set_host_registers_409628(s_host *host);
void __stdcall read_revision_409689(s_host *host);
void __stdcall take_over_controller_409694(s_host *host);

// Resets the host controller, sets its registers, lists and interrupt, and looks at the ports for the first time.
long __stdcall start_host_4091cc(s_host *host, byte index, s_resources *resources)
{
	index--;
	host->index = index;
	host->resource = resources->length;
	host->registers = (volatile s_registers *)resources->address;
	read_revision_409689(host);
	take_over_controller_409694(host);
	volatile s_registers *registers = host->registers;
	registers->root_a = 0x1200;
	registers->root_b = 0;
	registers->root_status = USB_WRONG_LENGTH;
	KeInitializeDpc(&host->interrupt_dpc, host_interrupt_dpc_40f750, host);
	host->hcca = host_memory_55f000.areas[index];
	dword command = registers->command_status;
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	registers->command_status = command | 1;
	KeStallExecutionProcessor(10);
	set_host_registers_409628(host);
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
			s_endpoint *endpoint = take_endpoint_40d73c();
			memset(endpoint, 0, sizeof(*endpoint));
			endpoint->address = (dword)endpoint - host_memory_55f000.to_physical;
			endpoint->type = ENDPOINT_CONTROL;
			endpoint->control.packet_size = 8;
			link_endpoint_40ec0d(host, endpoint);
		}
	}
	KfLowerIrql(irql);
	KeInitializeInterrupt(&host_memory_55f000.interrupts[index], (PKSERVICE_ROUTINE)host_interrupt_40f07c, host, resources->vector, resources->irql, (KINTERRUPT_MODE)0, 0);
	KeConnectInterrupt(&host_memory_55f000.interrupts[index]);
	host->shutdown.NotificationRoutine = shut_down_host_40da66;
	host->shutdown.Priority = 1;
	InitializeListHead(&host->shutdown.ListEntry);
	HalRegisterShutdownNotification(&host->shutdown, 1);
	registers->interrupt_enable = 0x80000033;
	start_ports_4093b3(host);
	return 0;
}

// Driver start of the external hubs: 14 if the title may have more of them, else 6.
void __stdcall start_hubs_409347(c_needs *)
{
	hub_count_484230 = more_hubs_4086f0 ? 14 : 6;
	hubs_used_484232 = 0;
	hubs_484234 = (s_hub *)allocate_at_start_40c1e9(hub_count_484230 * sizeof(s_hub), 'HBSU');
	memset(hubs_484234, 0, hub_count_484230 * sizeof(s_hub));
	KeInitializeTimerEx(&hub_timer_4841e0, (TIMER_TYPE)0);
	new_hub_484228 = 0;
}

// Also in 40dd2a.cpp: its body has to be visible here (it does not keep the pointer to the changes).
void __fastcall report_port_changes_40ea0d(s_host *host, s_port_changes *changes)
{
	byte mask = 1;
	for (byte i = 0; i < host->port_count; i++, mask <<= 1)
	{
		if (changes->changed & mask)
		{
			if (changes->connected & mask)
			{
				if (mask & host->connected)
					root_port_removed_40c79a(host, i + 1);
				else
					host->connected |= mask;
				root_port_connected_40c46a(host, i + 1);
			}
			else if (mask & host->connected)
			{
				host->connected &= ~mask;
				root_port_removed_40c79a(host, i + 1);
			}
		}
	}
}

// Reads which ports have a device already and reports them.
void __fastcall start_ports_4093b3(s_host *host)
{
	volatile s_registers *registers = host->registers;
	KeInitializeTimerEx(&host->port_timer, (TIMER_TYPE)0);
	KeInitializeDpc(&host->port_dpc, port_reset_timed_out_40eb06, host);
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
			changes.connected |= mask;
			changes.changed |= mask;
		}
		status.current = 0;
		registers->root_port[i] = status.value;
	}
	registers->interrupt_enable = 0x40;
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	report_port_changes_40ea0d(host, &changes);
	KfLowerIrql(irql);
}

// Takes one block of contiguous memory and cuts it into the area shared with the controller, isochronous rings, endpoints and
// descriptors.
void s_pool_need::allocate_409463()
{
	dword isochronous_size = (isochronous_descriptors << 6) + 0x30;
	dword frames;
	if (endpoints < isochronous_endpoints)
		endpoints = isochronous_endpoints;
	dword size = isochronous_endpoints * isochronous_size + ((descriptors + 8) << 5) + endpoints * sizeof(s_endpoint);
	dword pages = (size + 0xfff) >> 12;
	if (pages << 12 < size + (pages << 4))
		pages++;
	size = pages << 12;
	byte *memory = (byte *)MmAllocateContiguousMemory(size);
	MmLockUnlockBufferPages(memory, size, 0);
	host_memory_55f000.to_physical = (dword)memory - MmGetPhysicalAddress(memory);
	byte *end;
	dword bytes = size;
	memset(memory, 0, bytes);
	dword i;
	host_memory_55f000.areas[0] = memory;
	end = memory + bytes;
	host_memory_55f000.endpoints = 0;
	frames = isochronous_descriptors;
	memory += 0x100;
	i = 0;
	host_memory_55f000.ring_size = frames;
	host_memory_55f000.isochronous_endpoints = 0;
	for (; i < isochronous_endpoints; i++)
	{
		*(void **)memory = host_memory_55f000.isochronous_endpoints;
		host_memory_55f000.isochronous_endpoints = memory;
		memory += isochronous_size;
		((s_endpoint *)memory)->next = host_memory_55f000.endpoints;
		host_memory_55f000.endpoints = (s_endpoint *)memory;
		memory += sizeof(s_endpoint);
	}
	for (; i < endpoints; i++)
	{
		((s_endpoint *)memory)->next = host_memory_55f000.endpoints;
		host_memory_55f000.endpoints = (s_endpoint *)memory;
		memory += sizeof(s_endpoint);
	}
	dword count = 0;
	s_transfer_descriptor *last;
	host_memory_55f000.descriptors = 0;
	host_memory_55f000.first_descriptor = (s_transfer_descriptor *)memory;
	while (memory + sizeof(s_transfer_descriptor) <= end)
	{
		last = (s_transfer_descriptor *)memory;
		last->address = (dword)last - host_memory_55f000.to_physical;
		free_descriptor_40ebf0(last);
		memory += sizeof(s_transfer_descriptor);
		count++;
	}
	host_memory_55f000.last_descriptor = last;
	host_memory_55f000.field_18 = 0;
	host_memory_55f000.field_1c = 1000;
	host_memory_55f000.control_limit = control_descriptors;
	host_memory_55f000.bulk_limit = bulk_descriptors;
	if (count > descriptors)
	{
		byte rest = (byte)(count - descriptors);
		if (host_memory_55f000.bulk_limit != 0)
		{
			byte half = rest >> 1;
			host_memory_55f000.bulk_limit += half;
			rest -= half;
		}
		host_memory_55f000.control_limit += rest;
		descriptors = count;
	}
	host_memory_55f000.control_left = host_memory_55f000.control_limit;
	host_memory_55f000.bulk_left = host_memory_55f000.bulk_limit;
}

// Points the controller to its shared memory and sets the timing of the frames.
void __fastcall set_host_registers_409628(s_host *host)
{
	host->registers->hcca = (dword)host->hcca - host_memory_55f000.to_physical;
	host->registers->period_current = 0;
	host->registers->control_head = 0;
	host->registers->control_current = 0;
	host->registers->bulk_head = 0;
	host->registers->bulk_current = 0;
	host->registers->done_head = 0;
	volatile s_host *shared = host;
	shared->largest_packet = 0x2772;
	shared->registers->periodic_start = 0x2a29;
	host->periodic_limit = 0x236f;
	host->registers->low_speed_threshold = bus_time_40b054(8, 3, 1);
}

void __stdcall read_revision_409689(s_host *host)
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

// Makes the firmware give up the controller, or resumes a suspended one.
void __stdcall take_over_controller_409694(s_host *host)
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

