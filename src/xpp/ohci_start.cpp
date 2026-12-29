// Host controller: the start. It allocates the memory shared with the controller, sets the registers and the interrupt and
// looks at the ports of the root hub. usb_start calls ohci_allocate_memory and ohci_find_controllers; the second one leads
// through usb_add_controller to ohci_start, which uses the others.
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

#define k_controller_address 0xfed00000   // of its registers
#define k_controller_size 0x1000
#define k_controller_interrupt 1
#define k_resource_memory 3               // s_resources::type
#define k_chip_without_usb 0xa1           // XboxHardwareInfo.McpRevision

#define k_reset_time 10                   // what the controller gets for its reset, in microseconds

// The timing of a frame, in bit times. A frame of a millisecond has k_frame_bits; this is a little less, and ohci_follow_sound_clock
// changes it.
#define k_frame_interval 11992
#define k_frame_largest_packet 10098      // as much may be sent at once in a full frame
#define k_frame_periodic_start 10793      // when so much of the frame is left, interrupt and isochronous endpoints come first: nine tenths
#define k_frame_periodic_limit 9071       // what these endpoints may take in all

// The memory that the drivers and the controller share. An s_shared and what is empty behind it take as much as eight descriptors.
#define k_shared_bytes 0x100
#define k_shared_descriptors (k_shared_bytes / sizeof(s_transfer_descriptor))
#define k_spare_bytes_per_page 16         // what for does not show here

union u_control                   // the register `control`
{
	dword value;
	struct
	{
		dword ratio : 2;          // k_control_ratio
		dword lists : 4;          // k_control_periodic .. k_control_bulk
		dword state : 2;          // k_state_reset ..
		dword interrupt_routing : 1;    // k_control_routed
		dword rest : 23;
	};
};
CHECK_SIZE(u_control, 0x4);

// Allocates the memory that the drivers need, see s_pool_need::allocate_memory.
// @retail 0x40917e
void __stdcall ohci_allocate_memory(s_pool_need *pool)
{
	pool->allocate_memory();
}

// Finds the interrupt of the USB controller and adds the controller. With one revision of the chip that has it nothing happens;
// the console has no USB then.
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

// Resets the host controller, sets its registers, lists and interrupt, and looks at the ports for the first time. Always
// returns 0: it does not notice a controller that does not answer.
// @retail 0x4091cc
long __stdcall ohci_start(s_host *host, byte index, s_resources *resources)
{
	// the registers
	index--;                              // the caller counts from 1
	host->index = index;
	host->registers_size = resources->length;
	host->registers = (volatile s_registers *)resources->address;
	ohci_read_revision(host);
	ohci_take_over_controller(host);
	volatile s_registers *registers = host->registers;
	registers->root_a = k_root_no_overcurrent | k_root_always_powered;
	registers->root_b = 0;
	registers->root_status = k_root_no_wakeup;
	KeInitializeDpc(&host->interrupt_dpc, ohci_interrupt_dpc, host);
	// the reset, at DPC level, so that nothing comes between it and the new start
	// the reset; until it is over nothing may interrupt
	host->hcca = g_host_memory.areas[index];
	dword command = registers->command_status;
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	registers->command_status = command | k_command_reset;
	KeStallExecutionProcessor(k_reset_time);
	ohci_set_registers(host);
	registers->control = k_control_operational | k_control_bulk | k_control_control | k_control_isochronous | k_control_periodic | k_control_ratio;
	u_frame_interval interval;
	interval.value = registers->frame_interval;
	interval.interval = k_frame_interval;
	interval.largest_packet = k_frame_largest_packet;
	interval.toggle ^= 1;
	registers->frame_interval = interval.value;
	// Two control endpoints that nobody uses, on a console without the built-in hub; what for does not show here.
	if (!(XboxHardwareInfo.Flags & k_hardware_built_in_hub))
	{
		for (long i = 0; i < 2; i++)
		{
			s_endpoint *endpoint = ohci_take_endpoint();
			memset(endpoint, 0, sizeof(*endpoint));
			endpoint->address = PHYSICAL(endpoint);
			endpoint->type = k_endpoint_control;
			endpoint->control.packet_size = 8;
			ohci_link_endpoint(host, endpoint);
		}
	}
	KfLowerIrql(irql);
	// the interrupt, and what is called when the console restarts or is switched off
	// the interrupt, and what happens when the console is switched off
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

// Tells the enumeration which ports of the root hub have lost or got a device. If a port has a new device and the old one was
// never reported as gone, that comes first.
// The same function stands in ohci_ports.cpp. Its body has to be visible to the callers in both files: the compiler sees from
// it that the pointer to the changes is not kept (docs/STEERED.md).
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

// Sets up the timer and the interrupt of the root hub's ports, and reports those that have a device already.
// @retail 0x4093b3
void __fastcall ohci_start_ports(s_host *host)
{
	volatile s_registers *registers = host->registers;
	KeInitializeTimerEx(&host->port_timer, NotificationTimer);
	KeInitializeDpc(&host->port_dpc, ohci_port_reset_timed_out, host);
	host->port_count = k_root_port_count;
	// writing back the high half clears the bits for changes; a low half of 0 gives no order
	{
		u_port_status status;
		status.value = registers->root_status;
		status.current = 0;
		registers->root_status = status.value;
	}
	s_port_changes changes;
	memset(&changes, 0, sizeof(changes));
	word mask = 1;
	for (dword i = 0; i < host->port_count; i++, mask <<= 1)
	{
		u_port_status status;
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

// Allocates one block of memory without gaps and cuts it into the area shared with the controller, isochronous rings, endpoints
// and transfer descriptors. It does not check whether it got the memory.
// @retail 0x409463
void s_pool_need::allocate_memory()
{
	// The size of it all, in whole pages. An isochronous block is a ring with its endpoint behind it.
	dword isochronous_size = isochronous_descriptors * sizeof(s_isochronous_descriptor) + sizeof(s_endpoint);
	if (endpoints < isochronous_endpoints)
		endpoints = isochronous_endpoints;
	dword size = isochronous_endpoints * isochronous_size + (descriptors + k_shared_descriptors) * sizeof(s_transfer_descriptor)
		+ endpoints * sizeof(s_endpoint);
	dword pages = (size + k_page_offset) >> PAGE_SHIFT;
	if (pages << PAGE_SHIFT < size + pages * k_spare_bytes_per_page)
		pages++;
	size = pages << PAGE_SHIFT;
	byte *memory = (byte *)MmAllocateContiguousMemory(size);
	MmLockUnlockBufferPages(memory, size, 0);
	g_host_memory.to_physical = (dword)memory - MmGetPhysicalAddress(memory);
	memset(memory, 0, size);
	// the shared area
	g_host_memory.areas[0] = memory;
	byte *end = memory + size;
	g_host_memory.endpoints = 0;
	memory += k_shared_bytes;
	dword i = 0;
	// the isochronous blocks, each with an ordinary endpoint behind it
	g_host_memory.ring_size = isochronous_descriptors;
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
		last->address = PHYSICAL(last);
		ohci_free_descriptor(last);
		memory += sizeof(s_transfer_descriptor);
		count++;
	}
	g_host_memory.last_descriptor = last;
	// nothing here reads these two
	g_host_memory.field_18 = 0;
	g_host_memory.field_1c = 1000;
	// How many of them each kind of request may use. What is left of the last page goes to bulk and control requests, half and half, or all
	// to control requests if there are no others.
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

// Tells the controller where its shared memory is, empties its lists and sets the timing of the frames.
// @retail 0x409628
void __fastcall ohci_set_registers(s_host *host)
{
	host->registers->hcca = PHYSICAL(host->hcca);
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
	host->registers->low_speed_threshold = usb_bus_time(8, k_endpoint_interrupt, 1);     // time for the largest packet of a slow device
}

// Reads the revision of the controller and does nothing with it.
// @retail 0x409689
void __stdcall ohci_read_revision(s_host *host)
{
	host->registers->revision;
}

// Makes the firmware give up the controller, and waits until it has, without a limit. If the firmware does not have it and the
// controller is suspended, it is resumed, with 20 ms for that.
// @retail 0x409694
void __stdcall ohci_take_over_controller(s_host *host)
{
	u_control control;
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
