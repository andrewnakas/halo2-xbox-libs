// How a chip of a made-up console is heard: the library connects a routine with an interrupt line, and that runs when a chip asks for the processor on
// this line. Begin with run_interrupts.
#include "kernel.h"

enum
{
	k_lines = 16,
	k_first_vector = 0x30,        // the number of an interrupt is 0x30 + its line
	k_level_of_line_0 = 26,       // and its interrupt level 26 - the line
	k_most_rounds = 1000,         // so often the chips may interrupt without a pause
};

static PKINTERRUPT g_interrupts[k_lines];

void interrupts_start() { memset(g_interrupts, 0, sizeof(g_interrupts)); }

// Calls the routines of the interrupts that the chips ask for, until they ask for none, and after each the deferred calls that it has left. An interrupt
// stays until the library has told the chip that it was heard.
void run_interrupts()
{
	for (dword round = 0; round < k_most_rounds; round++)
	{
		dword lines = devices_interrupt();
		bool called = false;

		for (dword line = 0; line < k_lines; line++)
		{
			PKINTERRUPT interrupt = g_interrupts[line];
			KIRQL old = g_interrupt_level;

			if (!(lines >> line & 1) || interrupt == 0 || old >= interrupt->Irql)
				continue;
			g_interrupt_level = (KIRQL)interrupt->Irql;
			if (((PKSERVICE_ROUTINE)interrupt->ServiceRoutine)(interrupt, interrupt->ServiceContext))
				called = true;
			KfLowerIrql(old);
		}
		if (!called)
			return;
	}
	stop_with("a chip interrupts again and again", devices_interrupt());
}

extern "C" ULONG NTAPI HalGetInterruptVector(ULONG line, PKIRQL level)
{
	*level = (KIRQL)(k_level_of_line_0 - line);
	return k_first_vector + line;
}

extern "C" VOID NTAPI KeInitializeInterrupt(PKINTERRUPT interrupt, PKSERVICE_ROUTINE routine, PVOID context, ULONG vector, KIRQL level,
	KINTERRUPT_MODE mode, BOOLEAN share)
{
	memset(interrupt, 0, sizeof(*interrupt));
	interrupt->ServiceRoutine = (PVOID)routine;
	interrupt->ServiceContext = context;
	interrupt->BusInterruptLevel = vector - k_first_vector;
	interrupt->Irql = level;
	interrupt->Mode = (UCHAR)mode;
	interrupt->ShareVector = share;
}

extern "C" BOOLEAN NTAPI KeConnectInterrupt(PKINTERRUPT interrupt)
{
	if (interrupt->BusInterruptLevel >= k_lines)
		stop_with("there is no such interrupt line", interrupt->BusInterruptLevel);
	g_interrupts[interrupt->BusInterruptLevel] = interrupt;
	interrupt->Connected = 1;
	return 1;
}

extern "C" BOOLEAN NTAPI KeDisconnectInterrupt(PKINTERRUPT interrupt)
{
	g_interrupts[interrupt->BusInterruptLevel] = 0;
	interrupt->Connected = 0;
	return 1;
}

// Calls a function during which this interrupt does not come.
extern "C" BOOLEAN NTAPI KeSynchronizeExecution(PKINTERRUPT interrupt, PKSYNCHRONIZE_ROUTINE routine, PVOID context)
{
	KIRQL old = KfRaiseIrql((KIRQL)interrupt->Irql);
	BOOLEAN result = routine(context);
	KfLowerIrql(old);
	return result;
}
