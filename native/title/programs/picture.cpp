// The part of the title that draws. It calls the graphics library src/d3d8, whose calls are listed in docs/NATIVE_GRAPHICS.md.
#include "d3d8_lib.h"
#include "win32_functions.h"
#include "title.h"

extern "C"
{
	// These stand in the game's own functions in the executable, so that no header has them: src/d3d8/inlined.cpp.
	void __stdcall Direct3D_SetPushBufferSize(dword size, dword segment);
	void __stdcall D3DDevice_SetVerticalBlankCallback(void (__cdecl *callback)(void *));
	dword __stdcall D3DDevice_Release();
}
void __stdcall d3d_set_vertex_shader(dword handle);
void __stdcall d3d_set_stage_state(dword stage, dword state, dword value);

enum
{
	// public numbers of Direct3D 8
	k_format_color = 6,           // of a picture: a byte each for alpha, red, green and blue
	k_format_depth = 0x2a,        // of the depths of its pixels: 24 bits, and 8 for the stencil
	k_swap_discard = 1,           // the contents of a picture that was shown are lost
	k_on_the_processor = 0x40,    // hardware vertex processing
	k_place_and_color = 0x44,     // what a vertex has: its place on the screen, already in pixels, and a color
	k_take_second = 3, k_color_of_vertex = 0,         // operation and argument of a texture stage: the color of the vertex, as it is
	k_triangles = 5,              // Begin: three vertices for each
	k_part_place = 0, k_part_color = 3,               // which part of a vertex a call sets
	k_clear_everything = 0xf3,
};

static void *g_retrace;           // an event that is set when the display goes back to the top

// The library calls this function for each retrace, from an interrupt: so it must not wait for anything.
static void __cdecl retrace(void *) { SetEvent(g_retrace); }

bool graphics_begin()
{
	s_parameters parameters;
	s_device *device;

	memset(&parameters, 0, sizeof(parameters));
	parameters.width = k_width;
	parameters.height = k_height;
	parameters.format = k_format_color;
	parameters.back_buffer_count = 1;                  // one picture is drawn while another one is on the screen
	parameters.swap_effect = k_swap_discard;
	parameters.has_depth = 1;
	parameters.depth_format = k_format_depth;
	parameters.flags = 0;
	parameters.interval = 1;                           // a new picture at each retrace

	Direct3D_SetPushBufferSize(512 * 1024, 32 * 1024);     // the commands for the chip. This has to come first
	if (FAILED(Direct3D_CreateDevice(0, 1, 0, k_on_the_processor, &parameters, &device)))
		return false;
	g_retrace = CreateEventA(0, 0, 0, 0);
	D3DDevice_SetVerticalBlankCallback(retrace);

	// how everything here is drawn: these states stay until somebody changes them
	d3d_set_vertex_shader(k_place_and_color);
	d3d_set_stage_state(0, _ts_color_operation, k_take_second);
	d3d_set_stage_state(0, _ts_color_argument_2, k_color_of_vertex);
	return true;
}

void graphics_wait() { WaitForSingleObject(g_retrace, INFINITE); }

static void draw_triangle(const s_place *middle, dword color)
{
	static const s_place k_corners[3] = { { 0, -40 }, { 40, 30 }, { -40, 30 } };

	D3DDevice_Begin(k_triangles);
	for (long i = 0; i < 3; i++)
	{
		D3DDevice_SetVertexDataColor(k_part_color, color);
		D3DDevice_SetVertexData4f(k_part_place, (float)(middle->x + k_corners[i].x), (float)(middle->y + k_corners[i].y), 0.5f, 1.0f);   // ends the vertex
	}
	D3DDevice_End();
}

void graphics_draw(const s_place *own, const s_place *other)
{
	D3DDevice_Clear(0, 0, k_clear_everything, 0xff203040, 1.0f, 0);       // the whole picture: a dark blue, and everything is far away
	draw_triangle(own, 0xffffc040);
	if (other != 0)
		draw_triangle(other, 0xff40c0ff);
	D3DDevice_Swap(0);                                 // the chip gets what it does not have yet, and shows the picture at the next retrace
}

// The last picture is seen before the device goes: at the first retrace the display begins to show it, at the second one it was there as a whole.
void graphics_end()
{
	graphics_wait();
	graphics_wait();
	note("D3DDevice_Release: %u", D3DDevice_Release());
	CloseHandle(g_retrace);
}
