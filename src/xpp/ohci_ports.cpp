// Host controller: the ports of the root hub.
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

// how many bytes of a descriptor were transferred
__forceinline long transferred(s_transfer_descriptor *descriptor)
{
	if (descriptor->buffer != 0)
	{
		long from = descriptor->buffer & 0xfff;
		long to = descriptor->end & 0xfff;
		long count;
		if (to >= from)
			count = descriptor->length - to + from;
		else
			count = descriptor->length - to + from - 0x1000;
		return count - 1;
	}
	return descriptor->length;
}

__forceinline void unlock_pages(s_isochronous_descriptor *descriptor)
{
	MmLockUnlockPhysicalPage(descriptor->buffer, 1);
	if ((descriptor->buffer ^ descriptor->end) & 0xfffff000)
		MmLockUnlockPhysicalPage(descriptor->end, 1);
}

// Also in 40dd2a.cpp: its body has to be visible here (it does not keep the pointer to the changes).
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

// Resets a port of the root hub; `done` is called when that is over, or after 100 ms.
// @retail 0x40ea9c
void __stdcall ohci_reset_root_port(s_host *host, dword port, void (__stdcall *done)(long, void *), void *context)
{
	host->port_done = done;
	host->port_context = context;
	s_port_status status;
	status.current = 0x10;
	host->registers->root_port[port - 1] = status.value;
	start_timer(&host->port_timer, -1000000, &host->port_dpc);
}

// @retail 0x40eae9
void __stdcall ohci_disable_root_port(s_host *host, dword port)
{
	s_port_status status;
	status.current = 1;
	host->registers->root_port[port - 1] = status.value;
}

// Timer: the reset of a port has not come to an end.
// @retail 0x40eb06
extern "C" void __stdcall ohci_port_reset_timed_out(KDPC *, void *context, void *, void *)
{
	s_host *host = (s_host *)context;
	void (__stdcall *done)(long, void *) = host->port_done;
	void *port_context = host->port_context;
	if (done != 0)
	{
		host->port_done = 0;
		host->port_context = 0;
		done(USB_FAILED, port_context);
	}
}

// The interrupt of the root hub: ends of resets, and devices put in or taken out.
// @retail 0x40eb31
void __fastcall ohci_root_hub_changed(s_host *host)
{
	volatile s_registers *registers = host->registers;
	dword count = host->port_count;
	s_port_status status;
	status.value = registers->root_port[0];
	s_port_changes changes;
	memset(&changes, 0, sizeof(changes));
	dword mask = 1;
	for (dword i = 0; i < count; i++)
	{
		status.value = registers->root_port[i];
		if (status.changed & 0x10)
		{
			struct { void (__stdcall *done)(long, void *); void *context; } wait;
			wait.done = host->port_done;
			wait.context = host->port_context;
			if (wait.done != 0)
			{
				KeCancelTimer(&host->port_timer);
				host->port_done = 0;
				host->port_context = 0;
				wait.done((status.value & 0x200) << 15, wait.context);
			}
		}
		if (status.changed & 1)
		{
			changes.changed |= mask;
			if (status.current & 1)
				changes.connected |= mask;
		}
		status.current = 0;
		mask <<= 1;
		registers->root_port[i] = status.value;
	}
	ohci_report_port_changes(host, &changes);
}
