// Lists of functions that the linker puts together (native/xapilib/lists.ld): what runs when the program starts and when it ends, and hooks for starting
// another title. A library puts a pointer to its function into a part of a section, and the linker sorts the parts by what follows the $ in their names: so the
// pointers of all libraries stand between the two ends of their list, A and Z, which are 0. The names of the sections are those of Visual C++.
#pragma once

typedef void (*initializer)(void);
typedef unsigned long (*launch_hook)(const char *path, void *data, unsigned long flags, unsigned long type);

#define IN_LIST(part) __attribute__((section("list." part), used))
#define ENDS_OF_LIST(type, name, section) \
	extern "C" IN_LIST(section "A") type name[1] = { 0 }; \
	extern "C" IN_LIST(section "Z") type name##_end[1] = { 0 };
#define LINK_IN(section, type, name, function) extern "C" IN_LIST(section "." #name) type name = (type)function;      // see `places` in build.py

#define LINK_IN_RUNTIME_INITIALIZER(name, function) LINK_IN(".CRT$RIU", initializer, name, function)       // runs first of all
#define LINK_IN_C_INITIALIZER(name, function) LINK_IN(".CRT$XIU", initializer, name, function)             // starts a part of the C library
#define LINK_IN_C_TERMINATOR(name, function) LINK_IN(".CRT$XPU", initializer, name, function)              // ends one, after the functions of atexit
#define LINK_IN_LAST_TERMINATOR(name, function) LINK_IN(".CRT$XTU", initializer, name, function)           // runs last of all
#define LINK_IN_LAUNCH_HOOK(name, function) LINK_IN("LAUNCH$M", launch_hook, name, function)
