// Constructors and one destructor of file-scope objects whose functions take the object in a register: the linker gave them that
// convention because nothing else calls them. The callees are the game's (matched there); the bodies here only stand in for them,
// with the same use of the object, so that the call comes out the same way.
// @flags /O2 /arch:SSE /d2inlT-60
// @ltcg
// @nopin
#include "xl.h"
extern "C" { int __cdecl atexit(void (__cdecl *function)()); }
struct s_object { long field_0, field_4, field_8, field_c, field_10; };
extern s_object data_51f0f0, data_527330, data_528000, data_546a8c, data_54d598, data_557c90;
extern long data_54760c, data_547610, data_547614, data_547618, data_54761c, data_547620, data_547624;
void outside_1(long value);
void outside_2(s_object *object);

#pragma inline_depth(0)
void function_01c4a0(s_object *object) { object->field_0 = 0; object->field_4 = 0; object->field_8 = 0; }
void function_058e70(s_object *object) { object->field_0 = 0; object->field_4 = 0; object->field_c = 0; }
void function_2135c0(s_object *object) { object->field_0 = 0; object->field_8 = 0; object->field_c = 0; }
void function_0815e0(s_object *object) { outside_1(1); object->field_0 = 0; outside_1(2); object->field_4 = 0; }
void function_0816f0(s_object *object) { outside_1(3); object->field_0 = 0; outside_1(4); object->field_8 = 0; }
void function_147645(s_object *object) { outside_1(5); object->field_0 = 0; outside_1(6); object->field_c = 0; }
void function_0b62b0(s_object *part) { outside_1(7); part->field_0 = 0; outside_1(8); part->field_4 = 0; }
void function_0b5cd0(s_object *object) { function_0b62b0(object + 2); object->field_0 = 0; outside_1(9); object->field_4 = 0; }

void function_3762f0() { function_01c4a0(&data_51f0f0); }
void function_376a20() { function_058e70(&data_527330); }
void function_377f00() { function_2135c0(&data_557c90); }
void __cdecl function_379720() { function_0816f0(&data_528000); }
void function_376a50() { function_0815e0(&data_528000); atexit(function_379720); }
void function_3772f0() { function_147645(&data_54d598); }
void function_376bf0()
{
	function_0b5cd0(&data_546a8c);
	data_54760c = 0;
	data_547610 = 0;
	data_547614 = 0;
	data_547618 = 0;
	data_54761c = 0;
	data_547620 = 0;
	data_547624 = 0;
}
