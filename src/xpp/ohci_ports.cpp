// Host controller: the ports of the root hub. Begin with ohci_root_hub_changed, which the interrupt of the root hub leads to.
// The enumeration has a port reset with ohci_reset_root_port, and hears of the end through the function that it hands over.
// @flags /O1 /Oi /Ob1
#include "xl.h"
#include "xpp_lib.h"

#define k_low_speed_to_status 15          // a shift: makes k_usb_reset_low_speed of k_port_low_speed

// Tells the enumeration which ports of the root hub have lost or got a device. If a port has a new device and the old one was
// never reported as gone, that comes first.
// The same function stands in ohci_start.cpp. Its body has to be visible to the callers in both files: the compiler sees from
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

// Resets a port of the root hub. `done` is called when that is over, or with k_usb_failed after 100 ms. There is room for only
// one such reset at a time.
// @retail 0x40ea9c
void __stdcall ohci_reset_root_port(s_host *host, dword port, port_callback done, void *context)
{
	host->port_done = done;
	host->port_context = context;
	// As in the original the high half has no value: a 1 that happens to stand there clears a change of the port before anybody saw it.
	u_port_status status;
	status.current = k_port_order_reset;
	host->registers->root_port[port - 1] = status.value;
	start_timer(&host->port_timer, -MILLISECONDS(100), &host->port_dpc);
}

// Disables a port of the root hub. Nobody hears when that is done.
// @retail 0x40eae9
void __stdcall ohci_disable_root_port(s_host *host, dword port)
{
	u_port_status status;                 // as in the original without a high half, see ohci_reset_root_port
	status.current = k_port_order_disable;
	host->registers->root_port[port - 1] = status.value;
}

// Reports a reset of ohci_reset_root_port as failed when its timer has run out. If its end was reported just before, there is
// nothing left to do.
// @retail 0x40eb06
extern "C" void __stdcall ohci_port_reset_timed_out(KDPC *, void *context, void *, void *)
{
	s_host *host = (s_host *)context;
	port_callback done = host->port_done;
	void *port_context = host->port_context;
	if (done != 0)
	{
		host->port_done = 0;
		host->port_context = 0;
		done(k_usb_failed, port_context);
	}
}

// Looks at all ports of the root hub after its interrupt: for resets that are over, and for devices that were put in or taken
// out. The end of a reset is reported as a success, with k_usb_reset_low_speed if the device is a slow one.
// @retail 0x40eb31
void __fastcall ohci_root_hub_changed(s_host *host)
{
	volatile s_registers *registers = host->registers;
	dword count = host->port_count;
	u_port_status status;
	status.value = registers->root_port[0];
	s_port_changes changes;
	memset(&changes, 0, sizeof(changes));
	dword mask = 1;                       // the bit of the port in `changes`
	for (dword i = 0; i < count; i++)
	{
		status.value = registers->root_port[i];
		if (status.changed & k_port_resetting)
		{
			port_callback done = host->port_done;
			void *context = host->port_context;
			if (done != 0)
			{
				KeCancelTimer(&host->port_timer);
				host->port_done = 0;
				host->port_context = 0;
				done((status.value & k_port_low_speed) << k_low_speed_to_status, context);
			}
		}
		if (status.changed & k_port_connected)
		{
			changes.changed |= mask;
			if (status.current & k_port_connected)
				changes.connected |= mask;
		}
		status.current = 0;           // no order; writing back the high half clears the changes
		mask <<= 1;
		registers->root_port[i] = status.value;
	}
	ohci_report_port_changes(host, &changes);
}
