// Direct3D runtime: this file links the library's sources. Retail built the game and the library with link-time code generation in one link,
// so the functions the game calls need callers here as well: the stand-ins below pass their arguments the way the game does.
// @flags /O2 /Ob1 /Gz
// @ltcg
// @taken
// @free 0x400000
// @free 0x400750
// @free 0x400900
// @with 3f5240.cpp
// @with 3f6840.cpp
// @with 3f7ca0.cpp
// @with 3f90f0.cpp
// @with 3fa5e0.cpp
// @with 3fbc10.cpp
// @with 3fcfe0.cpp
// @with 3fe005.cpp
// @with 3feab0.cpp
// @with 3ff548.cpp
// @with 3ff920.cpp
// @with 4001f0.cpp
// @with 401230.cpp
// @with 401c33.cpp
// @with 403280.cpp
// @with 403400.cpp
// @with later_callers.cpp
#include "d3d8_lib.h"

extern dword arguments[16];

void function_3f6cf0(const s_shader::s_slot *slots, dword address);
void function_3f7b30(s_surface *target, s_surface *depth);
HRESULT function_3f77c0(const s_parameters *parameters);

void caller_a()
{
	function_3f7b30((s_surface *)arguments[0], (s_surface *)arguments[1]);
}

void caller_b()
{
	function_3f6cf0((const s_shader::s_slot *)arguments[0], arguments[1]);
}

void caller_c()
{
	function_3f77c0((const s_parameters *)arguments[0]);
}

void function_3f7410(dword index, const float *values, dword count);

void caller_d()
{
	function_3f7410(arguments[0], (const float *)arguments[1], arguments[2]);
}
