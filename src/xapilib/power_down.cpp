// Switching off after six hours without input: begin with XapiInitAutoPowerDown. Then what must be done before the console
// restarts or switches itself off: XapiShutdownNotification.
// @flags /O1 /Oi
#include "xapi_lib.h"

extern "C"
{
	void WINAPI do_nothing_22d82c(PIDE_CHANNEL_OBJECT, PIRP);   // an empty function of the title
	void WINAPI XapiChangeCodeSelectorLimit(unsigned __int64 selector);   // code_selector.asm

	extern KEVENT g_disk_idle_event;                          // set when the disk channel has come to rest
	extern KDPC g_power_down_dpc;                             // runs XapiAutoPowerDownTimeout
	extern KTIMER g_power_down_timer;                         // time until the console switches itself off
	extern BOOL g_power_down_wanted;                          // the owner has chosen that the console switches itself off
	extern BOOL g_power_down_setting_failed;                  // that setting could not be read
	extern unsigned __int64 g_original_code_selector;         // before its limit was lowered; 0 if it was not
}

#define k_power_down_time 216000000000         // six hours, in units of 100 ns

// Starts the six hours again after which the console switches itself off. Input calls it.
// @retail 0x2d6004
extern "C" void WINAPI XAutoPowerDownResetTimer(void)
{
	LARGE_INTEGER due;
	due.QuadPart = -k_power_down_time;
	KeSetTimer(&g_power_down_timer, due, &g_power_down_dpc);
}

// After six hours without input: switches the console off if the owner has chosen that.
// @retail 0x2d601f
extern "C" void WINAPI XapiAutoPowerDownTimeout(PKDPC, PVOID, PVOID, PVOID)
{
	if (g_power_down_wanted)
		HalInitiateShutdown();
}

// Reads the setting and starts the timer. The console stays on if the setting cannot be read, and always if it is an arcade machine.
// @retail 0x2d6031
void WINAPI XapiInitAutoPowerDown(void)
{
	ULONG type, value, length;

	KeInitializeDpc(&g_power_down_dpc, XapiAutoPowerDownTimeout, 0);
	KeInitializeTimerEx(&g_power_down_timer, NotificationTimer);
	g_power_down_wanted = FALSE;
	g_power_down_setting_failed = FALSE;
	if (!(XboxHardwareInfo.Flags & XBOX_HW_FLAG_ARCADE))
	{
		if (XQueryValue(XC_MISC, &type, &value, sizeof(value), &length) == 0)
			g_power_down_wanted = value & k_misc_power_down;
		else
			g_power_down_setting_failed = TRUE;
	}
	XAutoPowerDownResetTimer();
}

// Stands in for the disk channel's own function during the shutdown: the last request is done, and no other one follows.
// @retail 0x2d60a5
extern "C" void WINAPI XapiShutdownChannelStartNextPacket(void)
{
	IdexChannelObject.CurrentIrp = 0;
	KeSetEvent(&g_disk_idle_event, 1, FALSE);
}

// Before the console restarts: lets the disk finish its request, starts no other one, and gives the kernel its code selector
// back.
// @retail 0x2d60be
extern "C" void WINAPI XapiShutdownNotification(void *)
{
	IDE_CHANNEL_OBJECT *channel = &IdexChannelObject;
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	channel->StartPacketRoutine = (PIDE_START_PACKET_ROUTINE)do_nothing_22d82c;   // no new request begins
	channel->StartNextPacketRoutine = XapiShutdownChannelStartNextPacket;
	KfLowerIrql(irql);
	if (channel->CurrentIrp != 0)
		KeWaitForSingleObject(&g_disk_idle_event, Executive, UserMode, FALSE, 0);
	if (g_original_code_selector != 0)
		XapiChangeCodeSelectorLimit(g_original_code_selector);
}
