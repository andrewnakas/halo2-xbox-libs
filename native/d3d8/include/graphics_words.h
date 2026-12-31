// Read after port.h in front of the sources of the graphics library: what the old compiler knows and others do not, as far as only this library
// uses it.
#pragma once

#ifndef __clang__
#define __assume(condition) do { if (!(condition)) __builtin_unreachable(); } while (0)
#endif

// The faces of a cube. inlined.cpp only names this type before it uses it, which standard C++ allows for no enum.
enum _D3DCUBEMAP_FACES { k_first_cube_face };
