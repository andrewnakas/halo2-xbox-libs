//== line: void *__stdcall usb_allocate_at_start(dword size, dword tag);
// the linker knows it by this name, whether a dword is an `unsigned long` or an `unsigned int`: `asked` in native/build.py needs it
void *__stdcall usb_allocate_at_start(dword size, dword tag) LINKED_AS(usb_allocate_at_start);
