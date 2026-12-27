// The library's lock (sound_take_lock), and the objects that count their references: begin with c_object::release.
// @flags /O1 /Oi /Ob1
#include "dsound_lib.h"

// Takes the library's lock and returns 1. At a raised interrupt level nothing may wait for a lock: then it returns 0.
// @retail 0x379e9e
long sound_take_lock()
{
	if (current_irql() != 0)
		return 0;
	RtlEnterCriticalSection(&g_sound_lock);
	return 1;
}

// Gives back one reference; the last one destroys the object. Returns the references that are left.
// @retail 0x379d2a
dword __stdcall c_object::release()
{
	if (references > 0 && --references == 0)
	{
		destroy();
		return 0;
	}
	return references;
}

// Destroys the object. `release` calls this when the last reference is given back.
// @retail 0x379d19
void __stdcall c_object::destroy()
{
	references = 0;
	delete this;
}

// Adds a reference to an object and returns the object; null stays null.
// @retail 0x37b16f
c_object *__stdcall object_add_reference(c_object *object)
{
	if (object)
		object->add_reference();
	return object;
}
