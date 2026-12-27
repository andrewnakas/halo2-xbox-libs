// Start of the host controller (OHCI): its shared memory, its registers, the interrupt, the root hub. In the order in which usb_start
// calls them: ohci_allocate_memory, ohci_find_controllers and, through usb_add_controller, ohci_start, which uses all the others.
// @flags /O1 /Oi /Ob1
#include "xl.h"
#include "xpp_lib.h"
#include "layout_checks.h"

extern "C" void __stdcall ohci_interrupt_dpc(KDPC *, void *, void *, void *);
extern "C" void __stdcall ohci_port_reset_timed_out(KDPC *, void *, void *, void *);
extern "C" BOOLEAN __stdcall ohci_interrupt(KINTERRUPT *, void *);
extern "C" void __stdcall ohci_shut_down(HAL_SHUTDOWN_REGISTRATION *);
void __fastcall ohci_start_ports(s_host *host);
void __fastcall ohci_set_registers(s_host *host);
void __stdcall ohci_read_revision(s_host *host);
void __stdcall ohci_take_over_controller(s_host *host);

#define k_controller_address 0xfed00000
#define k_controller_size 0x1000
#define k_controller_interrupt 1
#define k_resource_memory 3               // s_resources::type
#define k_chip_without_usb 0xa1           // XboxHardwareInfo.McpRevision

// The timing of a frame, in bit times. A frame would have 12000; this is a little less, and ohci_follow_sound_clock changes it.
#define k_frame_interval 11992
#define k_frame_largest_packet 10098      // as much may be sent at once in a full frame
#define k_frame_periodic_start 10793      // from here down the polled endpoints come first: nine tenths of the frame
#define k_frame_periodic_limit 9071       // what the polled endpoints may take in all

#define k_area_size 0x100                 // of the memory shared with the controller (s_shared)
#define k_descriptors_extra 8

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
CHECK_SIZE(s_control, 0x4);

// Takes the memory that the drivers need, see s_pool_need::allocate_memory.
// @retail 0x40917e
void __stdcall ohci_allocate_memory(s_pool_need *pool)
{
	pool->allocate_memory();
}

// Finds the interrupt of the USB controller and adds the controller. With a chip of revision 0xa1 nothing happens; the console has no
// USB then.
// @retail 0x40918a
void __stdcall ohci_find_controllers()
{
	if (XboxHardwareInfo.McpRevision != k_chip_without_usb)
	{
		s_resources resources;
		resources.type = k_resource_memory;
		resources.length = k_controller_size;
		resources.address = k_controller_address;
		resources.vector = HalGetInterruptVector(k_controller_interrupt, &resources.irql);
		usb_add_controller(&resources, sizeof(s_host));
	}
}

// Resets the host controller, sets its registers, lists and interrupt, and looks at the ports for the first time. Always returns 0; it
// has no way to notice a controller that does not answer.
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
	registers->root_a = k_root_no_overcurrent | k_root_always_powered;
	registers->root_b = 0;
	registers->root_status = k_root_no_wakeup;
	KeInitializeDpc(&host->interrupt_dpc, ohci_interrupt_dpc, host);
	host->hcca = g_host_memory.areas[index];
	dword command = registers->command_status;
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	registers->command_status = command | k_command_reset;
	KeStallExecutionProcessor(10);
	ohci_set_registers(host);
	registers->control = k_control_operational | k_control_bulk | k_control_control | k_control_isochronous | k_control_periodic | k_control_ratio;
	s_frame_interval interval;
	interval.value = registers->frame_interval;
	interval.interval = k_frame_interval;
	interval.largest_packet = k_frame_largest_packet;
	interval.toggle ^= 1;
	registers->frame_interval = interval.value;
	// Two control endpoints that nobody uses, for hardware without the built-in hub; what for does not show here.
	if (!(XboxHardwareInfo.Flags & k_hardware_built_in_hub))
	{
		for (long i = 0; i < 2; i++)
		{
			s_endpoint *endpoint = ohci_take_endpoint();
			memset(endpoint, 0, sizeof(*endpoint));
			endpoint->address = (dword)endpoint - g_host_memory.to_physical;
			endpoint->type = k_endpoint_control;
			endpoint->control.packet_size = 8;
			ohci_link_endpoint(host, endpoint);
		}
	}
	KfLowerIrql(irql);
	KeInitializeInterrupt(&g_host_memory.interrupts[index], (PKSERVICE_ROUTINE)ohci_interrupt, host, resources->vector, resources->irql, LevelSensitive, 0);
	KeConnectInterrupt(&g_host_memory.interrupts[index]);
	host->shutdown.NotificationRoutine = ohci_shut_down;
	host->shutdown.Priority = 1;
	InitializeListHead(&host->shutdown.ListEntry);
	HalRegisterShutdownNotification(&host->shutdown, 1);
	registers->interrupt_enable = k_interrupts_at_start;
	ohci_start_ports(host);
	return 0;
}

// Tells the enumeration which ports of the root hub have lost or got a device. A port that has a new device but still counted as
// connected has lost the old one meanwhile: that is reported first.
// The same function stands in ohci_ports.cpp. Its body has to be visible to the callers in both files: the compiler sees from it that the
// pointer to the changes is not kept (docs/STEERED.md).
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
	KeInitializeTimerEx(&host->port_timer, NotificationTimer);
	KeInitializeDpc(&host->port_dpc, ohci_port_reset_timed_out, host);
	host->port_count = k_root_port_count;
	// writing back the high half clears the bits for changes; a low half of 0 gives no order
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
		if (status.value & k_port_connected)
		{
			changes.connected |= mask;
			changes.changed |= mask;
		}
		status.current = 0;
		registers->root_port[i] = status.value;
	}
	registers->interrupt_enable = k_interrupt_root_hub;
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	ohci_report_port_changes(host, &changes);
	KfLowerIrql(irql);
}

// Takes one block of contiguous memory and cuts it into the area shared with the controller, isochronous rings, endpoints and
// descriptors. What is left of the last page becomes further descriptors, for bulk and control requests. It does not check whether
// it got the memory.
// @retail 0x409463
void s_pool_need::allocate_memory()
{
	// the size of it all: an isochronous endpoint has its ring in front of it, a descriptor has 32 bytes
	dword isochronous_size = (isochronous_descriptors << 6) + sizeof(s_endpoint);
	dword frames;
	if (endpoints < isochronous_endpoints)
		endpoints = isochronous_endpoints;
	dword size = isochronous_endpoints * isochronous_size + ((descriptors + k_descriptors_extra) << 5) + endpoints * sizeof(s_endpoint);
	dword pages = (size + k_page_offset) >> PAGE_SHIFT;
	if (pages << PAGE_SHIFT < size + (pages << 4))
		pages++;
	size = pages << PAGE_SHIFT;
	byte *memory = (byte *)MmAllocateContiguousMemory(size);
	MmLockUnlockBufferPages(memory, size, 0);
	g_host_memory.to_physical = (dword)memory - MmGetPhysicalAddress(memory);
	byte *end;
	dword bytes = size;
	memset(memory, 0, bytes);
	dword i;
	// the shared area
	g_host_memory.areas[0] = memory;
	end = memory + bytes;
	g_host_memory.endpoints = 0;
	frames = isochronous_descriptors;
	memory += k_area_size;
	i = 0;
	// the isochronous blocks, each with an ordinary endpoint behind it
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
	// the other endpoints
	for (; i < endpoints; i++)
	{
		((s_endpoint *)memory)->next = g_host_memory.endpoints;
		g_host_memory.endpoints = (s_endpoint *)memory;
		memory += sizeof(s_endpoint);
	}
	// descriptors up to the end of the memory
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
	// how many of them each kind of request may use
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
	shared->largest_packet = k_frame_largest_packet;
	shared->registers->periodic_start = k_frame_periodic_start;
	host->periodic_limit = k_frame_periodic_limit;
	host->registers->low_speed_threshold = usb_bus_time(8, k_endpoint_interrupt, 1);
}

// Reads the revision of the controller and does nothing with it.
// @retail 0x409689
void __stdcall ohci_read_revision(s_host *host)
{
	host->registers->revision;
}

// Makes the firmware give up the controller and waits until it has done so, without a limit. If it does not have it, a suspended
// controller is resumed, with 20 ms for that.
// @retail 0x409694
void __stdcall ohci_take_over_controller(s_host *host)
{
	s_control control;
	control.value = host->registers->control;
	if (control.interrupt_routing)
	{
		dword command = host->registers->command_status;
		command |= k_command_take_over;
		host->registers->command_status = command;
		while (host->registers->control & k_control_routed)
			;
	}
	else if (control.state != k_state_reset && control.state != k_state_operational)
	{
		control.state = k_state_resume;
		host->registers->control = control.value;
		LARGE_INTEGER delay;
		delay.QuadPart = -MILLISECONDS(20);
		KeDelayExecutionThread(KernelMode, 0, &delay);
	}
}
