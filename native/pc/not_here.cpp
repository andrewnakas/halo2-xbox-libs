// Calls that make no sense on a PC. Each says so in one line of the log, and gives an answer with which the library that asks can go on.
#include "parts.h"

static NTSTATUS not_here(const char *what)
{
	kernel_log("not on a PC: %s", what);
	return STATUS_INVALID_DEVICE_REQUEST;
}

extern "C"
{
	// The owner wants the console to switch itself off after six hours without use. Neither the PC nor the program does.
	VOID NTAPI HalInitiateShutdown() { not_here("the console is switched off"); }

	// Nobody handles an exception, because __except catches nothing here (native/port.h). The program goes on, as on a console whose debugger has seen it.
	VOID NTAPI RtlRaiseException(PEXCEPTION_RECORD record)
	{
		kernel_log("not on a PC: exception %x is raised, and nobody handles it", (unsigned int)record->ExceptionCode);
	}

	// Parts of a program's file that are loaded when they are needed. A program of a PC has none; it reads a file.
	NTSTATUS NTAPI XeLoadSection(PXBE_SECTION_HEADER) { return not_here("a section of the program is loaded"); }
	NTSTATUS NTAPI XeUnloadSection(PXBE_SECTION_HEADER) { return not_here("a section of the program is given up"); }

	// The logon server of the console could ask for a proof that this is a real one, with these three.
	NTSTATUS NTAPI ObReferenceObjectByName(POBJECT_STRING, ULONG, POBJECT_TYPE, PVOID, PVOID *) { return not_here("the driver of the disk is looked for"); }
	NTSTATUS FASTCALL IofCallDriver(PDEVICE_OBJECT, PIRP) { return not_here("a driver is called"); }
	PIRP NTAPI IoBuildSynchronousFsdRequest(ULONG, PDEVICE_OBJECT, PVOID, ULONG, PLARGE_INTEGER, PKEVENT, PIO_STATUS_BLOCK)
	{
		not_here("a request for a driver is made");
		return 0;
	}

	// ---- for a debugger

	// Both write a line of the log. OutputDebugStringA of the base library calls the first one: native/xapilib/instead/errors.cpp.
	void debugger_prints(const ANSI_STRING *text) { kernel_log("for the debugger: %.*s", (int)text->Length, text->Buffer); }

	ULONG CDECL DbgPrint(const char *format, ...)
	{
		char text[256];
		va_list values;
		va_start(values, format);
		vsnprintf(text, sizeof(text), format, values);
		va_end(values);
		kernel_log("for the debugger: %s", text);
		return 0;
	}

	// An empty function of the game: the disk gets it in place of its own while the console shuts down.
	void do_nothing_22d82c(PIDE_CHANNEL_OBJECT, PIRP) {}
}
