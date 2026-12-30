// Online library: the state of the network cable. The title, which is the game, asks for it, and so does src/xonline/logon_start.cpp before a
// logon.
// @flags /O1 /Oi
#include "xl.h"
#include <xboxkrnl/xboxkrnl.h>
#include "console_records.h"
#include "network_functions.h"

// Returns the state of the network cable in XNET_ETHERNET_LINK_ flags (speed and duplex), or 0 if there is no connection. It is the state
// that the kernel has read last. If there is neither the network library nor another driver to set up the part of the Ethernet chip that
// serves the cable (the PHY), this function does it first; it does not check whether that succeeds.
// @retail 0x36c47d
extern "C" dword __stdcall XNetGetEthernetLinkStatus()
{
	// up to KfLowerIrql no other thread runs, and no deferred procedure, which is the later part of an interrupt routine
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	if (g_network_stack == 0 && current_processor()->network_driver == 0)
		PhyInitialize(FALSE, 0);
	dword state = PhyGetLinkState(FALSE);
	KfLowerIrql(irql);
	return state & XNET_ETHERNET_LINK_ACTIVE ? state : 0;
}
