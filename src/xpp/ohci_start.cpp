// Host controller: the start, and the end when the console restarts or is switched off. Begin with the two functions that usb_start
// calls: ohci_allocate_memory gets the memory shared with the controller, and ohci_find_controllers leads through usb_add_controller to
// ohci_start. That one uses most of the others: it sets the registers and the interrupt and looks at the ports of the root hub
// (ohci_ports.cpp). It also gives the kernel the function to call at the end, ohci_shut_down.
// @flags /O1 /Oi /Ob1
#include "xl.h"
#include "xpp_lib.h"
#include "layout_checks.h"

extern "C" void __stdcall ohci_interrupt_dpc(KDPC *, void *, void *, void *);           // ohci_interrupt.cpp
extern "C" BOOLEAN __stdcall ohci_interrupt(KINTERRUPT *, void *);                      // ohci_interrupt.cpp
extern "C" void __stdcall ohci_shut_down(HAL_SHUTDOWN_REGISTRATION *);
void __fastcall ohci_start_ports(s_host *host);                                         // ohci_ports.cpp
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
#define k_frame_largest_packet 10098      // the most that may be sent at once
#define k_frame_periodic_start 10793      // nine tenths: when only this much of the frame is left, interrupt and isochronous endpoints come first
#define k_frame_periodic_limit 9071       // the most that these endpoints may use of a frame together

// The memory that the drivers and the controller share: an s_shared and what is empty after it, as much as eight descriptors of the console.
#define k_shared_bytes 0x100
#define k_shared_descriptors ((k_shared_bytes + sizeof(s_transfer_descriptor) - 1) / sizeof(s_transfer_descriptor))
#define k_spare_bytes_per_page 16         // what they are for does not show here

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

// Reserves contiguous memory for USB controller data, endpoint records, isochronous rings and transfer descriptors.
// @retail 0x40917e
void __stdcall ohci_allocate_memory(s_pool_need *pool)
{
	pool->allocate_memory();
}

// Finds the interrupt of the host controller and adds the controller. If the chip that contains it is of the revision
// k_chip_without_usb this does nothing, and the console has no USB.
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
// returns 0: whether the reset has worked is not checked. If the firmware has the controller and does not give it up, this waits forever.
// @retail 0x4091cc
long __stdcall ohci_start(s_host *host, byte index, s_resources *resources)
{
	// the registers
	index--;                              // the caller counts from 1
	host->index = index;
	host->registers_size = resources->length;
	host->registers = (volatile s_registers *)(size_t)resources->address;
	ohci_read_revision(host);
	ohci_take_over_controller(host);
	volatile s_registers *registers = host->registers;
	registers->root_a = k_root_no_overcurrent | k_root_always_powered;
	registers->root_b = 0;
	registers->root_status = k_root_no_wakeup;
	KeInitializeDpc(&host->interrupt_dpc, ohci_interrupt_dpc, host);
	// the reset and the new start, at DPC level, so that no other thread and no deferred procedure comes between them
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
	// On a console without the built-in hub: two control endpoints that nothing uses. What they are for does not show here.
	if (!(XboxHardwareInfo.Flags & k_hardware_built_in_hub))
	{
		for (long i = 0; i < 2; i++)
		{
			s_endpoint *endpoint = ohci_take_endpoint();
			memset(endpoint, 0, sizeof(*endpoint));
			endpoint->address = PHYSICAL(endpoint);
			endpoint->type = k_endpoint_control;
			endpoint->control.packet_size = k_first_packet_size;
			ohci_link_endpoint(host, endpoint);
		}
	}
	KfLowerIrql(irql);
	// the interrupt, and the function that the kernel calls when the console restarts or is switched off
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

// Switches off the interrupts of the controller and the controller itself. The kernel calls this when the console restarts or is
// switched off.
// @retail 0x40da66
extern "C" void __stdcall ohci_shut_down(HAL_SHUTDOWN_REGISTRATION *registration)
{
	s_host *host = CONTAINING_RECORD(registration, s_host, shutdown);
	KIRQL irql = KfRaiseIrql(g_host_memory.interrupts[host->index].Irql);
	host->registers->interrupt_disable = k_interrupts_at_start;
	host->registers->control = k_control_ratio;     // with k_state_reset
	KfLowerIrql(irql);
}

// Allocates one block of physically contiguous memory and cuts it into the s_shared, isochronous rings, endpoints
// and transfer descriptors. It does not check whether there was memory.
// @retail 0x409463
void s_pool_need::allocate_memory()
{
	// The size of it all, in whole pages. An isochronous block is a ring with its endpoint after it.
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
	g_host_memory.to_physical = SHORT_ADDRESS(memory) - MmGetPhysicalAddress(memory);
	memset(memory, 0, size);
	// the shared area
	g_host_memory.areas[0] = memory;
	byte *end = memory + size;
	g_host_memory.endpoints = 0;
	memory += k_shared_bytes;
	dword i = 0;
	// the isochronous blocks, each with an ordinary endpoint after it
	g_host_memory.ring_size = isochronous_descriptors;
	g_host_memory.isochronous_endpoints = 0;
	for (; i < isochronous_endpoints; i++)
	{
		free_isochronous_block(memory);
		memory += isochronous_size;
		free_endpoint((s_endpoint *)memory);
		memory += sizeof(s_endpoint);
	}
	// the other endpoints
	for (; i < endpoints; i++)
	{
		free_endpoint((s_endpoint *)memory);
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
	g_host_memory.unused_18 = 0;
	g_host_memory.unused_1c = 1000;
	// How many descriptors each kind of request may use. Those that the last page has beyond the number needed go to bulk and control
	// requests. Bulk gets half rounded down if any driver needs bulk requests. Control gets the rest.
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

// Tells the controller where the shared memory is and empties its lists. Also sets from when on in a frame interrupt and
// isochronous endpoints come first, and how much of a frame must be left for a packet of a slow device.
// @retail 0x409628
void __fastcall ohci_set_registers(s_host *host)
{
	s_frame_limits *limits = &host->frame_limits;
	host->registers->hcca = PHYSICAL(host->hcca);
	host->registers->period_current = 0;
	host->registers->control_head = 0;
	host->registers->control_current = 0;
	host->registers->bulk_head = 0;
	host->registers->bulk_current = 0;
	host->registers->done_head = 0;
	limits->largest_packet = k_frame_largest_packet;
	host->registers->periodic_start = k_frame_periodic_start;
	limits->periodic = k_frame_periodic_limit;
	host->registers->low_speed_threshold = usb_bus_time(8, k_endpoint_interrupt, 1);     // for the largest packet, 8 bytes
}

// Reads the revision of the controller, but does nothing with it.
// @retail 0x409689
void __stdcall ohci_read_revision(s_host *host)
{
	host->registers->revision;
}

// Makes the firmware give up the controller, if it has it, and waits for that without a limit. Otherwise, if the controller is
// suspended or resuming already, this resumes it and gives it 20 ms.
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
