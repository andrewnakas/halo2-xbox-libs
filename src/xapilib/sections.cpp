// The sections of the executable, parts of the title's file that are loaded only when they are wanted. Begin with
// XGetSectionHandleA and XLoadSectionByHandle.
// @flags /O1 /Oi
#include "xapi_lib.h"

// Finds a section of the executable by its name, in upper or lower case. INVALID_HANDLE_VALUE with ERROR_NOT_FOUND if there is
// none.
// @retail 0x2d572d
HANDLE WINAPI XGetSectionHandleA(const char *name)
{
	OBJECT_STRING wanted, found;
	XBE_SECTION_HEADER *section, *end;

	RtlInitAnsiString(&wanted, name);
	section = EXECUTABLE->sections;
	end = section + EXECUTABLE->section_count;
	for (; section < end; section++)
	{
		RtlInitAnsiString(&found, (const char *)section->SectionName);
		if (RtlEqualString(&wanted, &found, TRUE))
			return section;
	}
	SetLastError(ERROR_NOT_FOUND);
	return INVALID_HANDLE_VALUE;
}

// Loads a section, or counts one more user of it, and returns its address. Returns 0 on failure.
// @retail 0x2d5794
void *WINAPI XLoadSectionByHandle(HANDLE section)
{
	NTSTATUS status = XeLoadSection((XBE_SECTION_HEADER *)section);
	if (!NT_SUCCESS(status))
	{
		XapiSetLastNTError(status);
		return 0;
	}
	return (void *)((XBE_SECTION_HEADER *)section)->VirtualAddress;
}

// Takes back one use of a section; without users it is unloaded. FALSE on failure.
// @retail 0x2d57b5
BOOL WINAPI XFreeSectionByHandle(HANDLE section)
{
	NTSTATUS status = XeUnloadSection((XBE_SECTION_HEADER *)section);
	if (!NT_SUCCESS(status))
	{
		XapiSetLastNTError(status);
		return FALSE;
	}
	return TRUE;
}

// Loads a section by its name. Returns its address, or 0 on failure.
// @retail 0x2d57d3
extern "C" void *WINAPI section_load(const char *name)
{
	HANDLE section = XGetSectionHandleA(name);
	if (section != INVALID_HANDLE_VALUE)
		return XLoadSectionByHandle(section);
	return 0;
}

// Takes back one use of a section, by its name. FALSE on failure.
// @retail 0x2d57ee
extern "C" BOOL WINAPI section_free(const char *name)
{
	HANDLE section = XGetSectionHandleA(name);
	if (section != INVALID_HANDLE_VALUE)
		return XFreeSectionByHandle(section);
	return FALSE;
}

// The size of a section in memory, in bytes.
// @retail 0x2d5809
DWORD WINAPI XGetSectionSize(HANDLE section)
{
	return ((XBE_SECTION_HEADER *)section)->VirtualSize;
}
