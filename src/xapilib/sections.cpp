// The sections of the executable, parts of the title's file that are loaded only when they are wanted. Begin with
// XGetSectionHandleA and XLoadSectionByHandle. The handle of a section is the address of its record in the header of the
// executable.
// @flags /O1 /Oi
#include "xapi_lib.h"

// Finds a section of the executable by its name, in upper or lower case, and returns its handle. Returns INVALID_HANDLE_VALUE
// with ERROR_NOT_FOUND if there is none.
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

// Loads a section, or counts one more user if it is loaded already, and returns its address. Returns 0 on failure.
// @retail 0x2d5794
void *WINAPI XLoadSectionByHandle(HANDLE section)
{
	NTSTATUS status = XeLoadSection((XBE_SECTION_HEADER *)section);
	if (!win32_result(status))
		return 0;
	return FROM_SHORT_ADDRESS(void, ((XBE_SECTION_HEADER *)section)->VirtualAddress);
}

// Gives up one use of a section, as counted by XLoadSectionByHandle; after the last one the section is unloaded. Returns FALSE on failure.
// @retail 0x2d57b5
BOOL WINAPI XFreeSectionByHandle(HANDLE section)
{
	NTSTATUS status = XeUnloadSection((XBE_SECTION_HEADER *)section);
	if (!win32_result(status))               // written out only for the compiler
		return FALSE;
	return TRUE;
}

// Loads a section by its name, as XLoadSectionByHandle does. Returns its address, or 0 on failure.
// @retail 0x2d57d3
extern "C" void *WINAPI section_load(const char *name)
{
	HANDLE section = XGetSectionHandleA(name);
	if (section != INVALID_HANDLE_VALUE)
		return XLoadSectionByHandle(section);
	return 0;
}

// Gives up one use of a section, by its name. Returns FALSE on failure.
// @retail 0x2d57ee
extern "C" BOOL WINAPI section_free(const char *name)
{
	HANDLE section = XGetSectionHandleA(name);
	if (section != INVALID_HANDLE_VALUE)
		return XFreeSectionByHandle(section);
	return FALSE;
}

// Returns the size of a section in memory, in bytes.
// @retail 0x2d5809
DWORD WINAPI XGetSectionSize(HANDLE section)
{
	return ((XBE_SECTION_HEADER *)section)->VirtualSize;
}
