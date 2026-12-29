// Online library: the state of the network cable. The title, which is the game, asks for it, and so does src/xonline/logon_start.cpp before a
// logon.
// @flags /O1 /Oi
#include "xl.h"
#include <xboxkrnl/xboxkrnl.h>
#include "layout_checks.h"

extern void *g_network_stack;      // the network library (src/xnet); 0 while nobody uses it

struct s_processor                 // the kernel's data about the processor
{
	byte unknown_00[0x24c];
	void *network_driver;          // 0x24c: a driver that other code has installed; the network library uses it in place of its own
};
CHECK_SIZE(s_processor, 0x250);
__forceinline s_processor *current_processor() { __asm mov eax, fs:[0x20] }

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
