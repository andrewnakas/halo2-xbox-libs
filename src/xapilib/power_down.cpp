// Switching the console off when nobody has used it for six hours: begin with XapiInitAutoPowerDown. The input library says what counts
// as use, by calling XAutoPowerDownResetTimer. At the end is XapiShutdownNotification, which the kernel calls before the console
// restarts or switches itself off.
// @flags /O1 /Oi
#include "xapi_lib.h"

extern "C"
{
	void WINAPI do_nothing_22d82c(PIDE_CHANNEL_OBJECT, PIRP);   // an empty function of the title

	extern KEVENT g_disk_idle_event;                          // set when the disk channel has come to rest
	extern KDPC g_power_down_dpc;                             // runs XapiAutoPowerDownTimeout
	extern KTIMER g_power_down_timer;                         // time until the console switches itself off
	extern BOOL g_power_down_wanted;                          // the owner has chosen that the console switches itself off
	extern BOOL g_power_down_setting_failed;                  // that setting could not be read; nothing in the library looks at this
}

#define k_power_down_time 216000000000         // six hours, in units of 100 ns

// Starts the six hours again after which the console switches itself off. The input library calls this for a report of a gamepad with
// a button pressed (input_new_gamepad_data; the sticks do not count, moved or pressed), and for each report of any other device.
// @retail 0x2d6004
extern "C" void WINAPI XAutoPowerDownResetTimer(void)
{
	LARGE_INTEGER due;
	due.QuadPart = -k_power_down_time;
	KeSetTimer(&g_power_down_timer, due, &g_power_down_dpc);
}

// Switches the console off if the owner has chosen that. The timer calls this six hours after it was last set.
// @retail 0x2d601f
extern "C" void WINAPI XapiAutoPowerDownTimeout(PKDPC, PVOID, PVOID, PVOID)
{
	if (g_power_down_wanted)
		HalInitiateShutdown();
}

// Reads whether the owner wants the console to switch itself off, and starts the timer. The console stays on if the setting
// cannot be read, and always if it is an arcade machine.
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

// Notes that the last request of the disk is done, and starts no other one. During the shutdown this stands in for the disk
// channel's own function.
// @retail 0x2d60a5
extern "C" void WINAPI XapiShutdownChannelStartNextPacket(void)
{
	IdexChannelObject.CurrentIrp = 0;
	KeSetEvent(&g_disk_idle_event, IO_DISK_INCREMENT, FALSE);
}

// Prepares the console for a restart or for switching off: keeps new requests from the disk, waits until the present one is done,
// and gives the kernel's code segment the limit back that XapiRestrictCodeSelectorLimit has lowered.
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
	if (g_original_code_descriptor != 0)
		XapiChangeCodeSelectorLimit(*(s_segment_descriptor *)&g_original_code_descriptor);
}
