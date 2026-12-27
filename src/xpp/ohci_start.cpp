// Start of the host controller (OHCI): its shared memory, its registers, the interrupt, the root hub.
// @flags /O1 /Oi /Ob1
#include "xl.h"
#include "xpp_lib.h"

extern "C" void __stdcall ohci_interrupt_dpc(KDPC *, void *, void *, void *);
extern "C" void __stdcall ohci_port_reset_timed_out(KDPC *, void *, void *, void *);
extern "C" BOOLEAN __stdcall ohci_interrupt(KINTERRUPT *, void *);
extern "C" void __stdcall ohci_shut_down(HAL_SHUTDOWN_REGISTRATION *);
void __fastcall ohci_start_ports(s_host *host);
void __fastcall ohci_set_registers(s_host *host);
void __stdcall ohci_read_revision(s_host *host);
void __stdcall ohci_take_over_controller(s_host *host);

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

// @retail 0x40917e
void __stdcall ohci_allocate_memory(s_pool_need *pool)
{
	pool->allocate_memory();
}

// Finds the interrupt of the USB controller and adds it. Hardware of revision 0xa1 is left alone.
// @retail 0x40918a
void __stdcall ohci_find_controllers()
{
	if (XboxHardwareInfo.McpRevision != 0xa1)
	{
		s_resources resources;
		resources.type = 3;
		resources.length = 0x1000;
		resources.address = 0xfed00000;
		resources.vector = HalGetInterruptVector(1, &resources.irql);
		usb_add_controller(&resources, sizeof(s_host));
	}
}

// Resets the host controller, sets its registers, lists and interrupt, and looks at the ports for the first time.
// @retail 0x4091cc
long __stdcall ohci_start(s_host *host, byte index, s_resources *resources)
{
	index--;
	host->index = index;
	host->resource = resources->length;
	host->registers = (volatile s_registers *)resources->address;
	ohci_read_revision(host);
	ohci_take_over_controller(host);
	volatile s_registers *registers = host->registers;
	registers->root_a = 0x1200;
	registers->root_b = 0;
	registers->root_status = USB_WRONG_LENGTH;
	KeInitializeDpc(&host->interrupt_dpc, ohci_interrupt_dpc, host);
	host->hcca = g_host_memory.areas[index];
	dword command = registers->command_status;
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	registers->command_status = command | 1;
	KeStallExecutionProcessor(10);
	ohci_set_registers(host);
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
			s_endpoint *endpoint = ohci_take_endpoint();
			memset(endpoint, 0, sizeof(*endpoint));
			endpoint->address = (dword)endpoint - g_host_memory.to_physical;
			endpoint->type = ENDPOINT_CONTROL;
			endpoint->control.packet_size = 8;
			ohci_link_endpoint(host, endpoint);
		}
	}
	KfLowerIrql(irql);
	KeInitializeInterrupt(&g_host_memory.interrupts[index], (PKSERVICE_ROUTINE)ohci_interrupt, host, resources->vector, resources->irql, (KINTERRUPT_MODE)0, 0);
	KeConnectInterrupt(&g_host_memory.interrupts[index]);
	host->shutdown.NotificationRoutine = ohci_shut_down;
	host->shutdown.Priority = 1;
	InitializeListHead(&host->shutdown.ListEntry);
	HalRegisterShutdownNotification(&host->shutdown, 1);
	registers->interrupt_enable = 0x80000033;
	ohci_start_ports(host);
	return 0;
}

// Also in ohci_ports.cpp: its body has to be visible here (it does not keep the pointer to the changes).
// @retail 0x40ea0d
void __fastcall ohci_report_port_changes(s_host *host, s_port_changes *changes)
{
	byte mask = 1;
	for (byte i = 0; i < host->port_count; i++, mask <<= 1)
	{
		if (changes->changed & mask)
		{
			if (changes->connected & mask)
			{
				if (mask & host->connected)
					usb_root_port_removed(host, i + 1);
				else
					host->connected |= mask;
				usb_root_port_connected(host, i + 1);
			}
			else if (mask & host->connected)
			{
				host->connected &= ~mask;
				usb_root_port_removed(host, i + 1);
			}
		}
	}
}

// Reads which ports have a device already and reports them.
// @retail 0x4093b3
void __fastcall ohci_start_ports(s_host *host)
{
	volatile s_registers *registers = host->registers;
	KeInitializeTimerEx(&host->port_timer, (TIMER_TYPE)0);
	KeInitializeDpc(&host->port_dpc, ohci_port_reset_timed_out, host);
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
	ohci_report_port_changes(host, &changes);
	KfLowerIrql(irql);
}

// Takes one block of contiguous memory and cuts it into the area shared with the controller, isochronous rings, endpoints and
// descriptors.
// @retail 0x409463
void s_pool_need::allocate_memory()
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
	g_host_memory.to_physical = (dword)memory - MmGetPhysicalAddress(memory);
	byte *end;
	dword bytes = size;
	memset(memory, 0, bytes);
	dword i;
	g_host_memory.areas[0] = memory;
	end = memory + bytes;
	g_host_memory.endpoints = 0;
	frames = isochronous_descriptors;
	memory += 0x100;
	i = 0;
	g_host_memory.ring_size = frames;
	g_host_memory.isochronous_endpoints = 0;
	for (; i < isochronous_endpoints; i++)
	{
		*(void **)memory = g_host_memory.isochronous_endpoints;
		g_host_memory.isochronous_endpoints = memory;
		memory += isochronous_size;
		((s_endpoint *)memory)->next = g_host_memory.endpoints;
		g_host_memory.endpoints = (s_endpoint *)memory;
		memory += sizeof(s_endpoint);
	}
	for (; i < endpoints; i++)
	{
		((s_endpoint *)memory)->next = g_host_memory.endpoints;
		g_host_memory.endpoints = (s_endpoint *)memory;
		memory += sizeof(s_endpoint);
	}
	dword count = 0;
	s_transfer_descriptor *last;
	g_host_memory.descriptors = 0;
	g_host_memory.first_descriptor = (s_transfer_descriptor *)memory;
	while (memory + sizeof(s_transfer_descriptor) <= end)
	{
		last = (s_transfer_descriptor *)memory;
		last->address = (dword)last - g_host_memory.to_physical;
		ohci_free_descriptor(last);
		memory += sizeof(s_transfer_descriptor);
		count++;
	}
	g_host_memory.last_descriptor = last;
	g_host_memory.field_18 = 0;
	g_host_memory.field_1c = 1000;
	g_host_memory.control_limit = control_descriptors;
	g_host_memory.bulk_limit = bulk_descriptors;
	if (count > descriptors)
	{
		byte rest = (byte)(count - descriptors);
		if (g_host_memory.bulk_limit != 0)
		{
			byte half = rest >> 1;
			g_host_memory.bulk_limit += half;
			rest -= half;
		}
		g_host_memory.control_limit += rest;
		descriptors = count;
	}
	g_host_memory.control_left = g_host_memory.control_limit;
	g_host_memory.bulk_left = g_host_memory.bulk_limit;
}

// Points the controller to its shared memory and sets the timing of the frames.
// @retail 0x409628
void __fastcall ohci_set_registers(s_host *host)
{
	host->registers->hcca = (dword)host->hcca - g_host_memory.to_physical;
	host->registers->period_current = 0;
	host->registers->control_head = 0;
	host->registers->control_current = 0;
	host->registers->bulk_head = 0;
	host->registers->bulk_current = 0;
	host->registers->done_head = 0;
	// volatile only for the compiler: it keeps the order of these two stores (docs/STEERED.md)
	volatile s_host *shared = host;
	shared->largest_packet = 0x2772;
	shared->registers->periodic_start = 0x2a29;
	host->periodic_limit = 0x236f;
	host->registers->low_speed_threshold = usb_bus_time(8, 3, 1);
}

// @retail 0x409689
void __stdcall ohci_read_revision(s_host *host)
{
	host->registers->revision;
}

// Makes the firmware give up the controller, or resumes a suspended one.
// @retail 0x409694
void __stdcall ohci_take_over_controller(s_host *host)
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
