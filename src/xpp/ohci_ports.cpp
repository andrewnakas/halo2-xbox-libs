// Host controller: the ports of the root hub. Begin with ohci_root_hub_changed, what an interrupt of the root hub leads to. The
// enumeration has a port reset with ohci_reset_root_port and hears of the end through the function that it hands over.
// @flags /O1 /Oi /Ob1
#include "xl.h"
#include "xpp_lib.h"

#define LOW_SPEED_TO_STATUS 15          // moves PORT_LOW_SPEED to USB_RESET_LOW_SPEED

// Tells the enumeration which ports of the root hub have lost or got a device. A port that has a new device but still counted as
// connected has lost the old one meanwhile: that is reported first.
// The same function stands in ohci_start.cpp. Its body has to be visible to the callers in both files: the compiler sees from it that the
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

// Resets a port of the root hub; `done` is called when that is over, or after 100 ms with USB_FAILED. Only one port can be reset at a
// time.
// @retail 0x40ea9c
void __stdcall ohci_reset_root_port(s_host *host, dword port, void (__stdcall *done)(long, void *), void *context)
{
	host->port_done = done;
	host->port_context = context;
	s_port_status status;
	status.current = PORT_ORDER_RESET;
	host->registers->root_port[port - 1] = status.value;
	start_timer(&host->port_timer, -MILLISECONDS(100), &host->port_dpc);
}

// Disables a port of the root hub. Nobody is told when that is done.
// @retail 0x40eae9
void __stdcall ohci_disable_root_port(s_host *host, dword port)
{
	s_port_status status;
	status.current = PORT_ORDER_DISABLE;
	host->registers->root_port[port - 1] = status.value;
}

// Timer of ohci_reset_root_port: if the reset is still waited for, reports it as failed. If its end came just before, there is nothing
// left to do.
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

// The interrupt of the root hub: looks at all ports for ends of resets, and for devices put in or taken out. A reset counts as good
// here; `done` hears whether the device is a slow one.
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
		if (status.changed & PORT_RESETTING)
		{
			struct { void (__stdcall *done)(long, void *); void *context; } wait;
			wait.done = host->port_done;
			wait.context = host->port_context;
			if (wait.done != 0)
			{
				KeCancelTimer(&host->port_timer);
				host->port_done = 0;
				host->port_context = 0;
				wait.done((status.value & PORT_LOW_SPEED) << LOW_SPEED_TO_STATUS, wait.context);
			}
		}
		if (status.changed & PORT_CONNECTED)
		{
			changes.changed |= mask;
			if (status.current & PORT_CONNECTED)
				changes.connected |= mask;
		}
		status.current = 0;           // no order; writing back the high half clears the changes
		mask <<= 1;
		registers->root_port[i] = status.value;
	}
	ohci_report_port_changes(host, &changes);
}
