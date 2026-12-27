// The graphics library: Direct3D 8 for the console, with the driver of the graphics chip (NV2A) in it. This header is for all of its files,
// include/d3d8_miniport.h for the driver alone. docs/files/d3d8.txt says what is in which file.
//
// How it works. The processor writes commands into the push buffer, a ring in memory; the chip reads them there on its own. A command is a
// header with a method (what to do) and a count, and then so many values: METHOD(2, NV097_SET_CLIP_MIN), near, far. `put` in the device is
// the next free place; begin_push makes sure that there is room and returns it, the function writes, and stores the new `put`. The chip gets to
// know of it when d3d_kick is called, or at the latest when a new segment of the push buffer begins.
//
// Words:
//   fence          a command that writes a number to memory; fences are counted in steps of 2 (device->time is the next one, *gpu_time the
//                  last that the chip has written). A resource keeps the fence after its last use in `lock`: when the chip has written that, the
//                  resource is free.
//   segment        a part of the push buffer; a new one begins with a fence in a list of its own
//   changes        a render state is either sent at once, or marked (CHANGED_ bits in g_changes) and sent before the next draw
//   software       NO_OPERATION with a value that is not 0 stops the chip and makes it interrupt the processor, which then does what the value
//   command        says (COMMAND_ numbers, s_miniport::run_command)
//   swizzled       the pixels of a texture stand in an order that keeps neighbours together; sizes are powers of two. The opposite is linear.
//   retrace        the moment at which the display goes back to the top; pictures are exchanged then
//   tile           a piece of memory that the chip reads and writes faster, because it knows the pitch
//
// Where names come from: functions named D3D.. and Direct3D_.. have their public names. The methods NV097_ and the like, and the registers in
// d3d8_miniport.h, have the names of public documents on the chip: nouveau and envytools, and the register lists of xemu and nxdk. What is not in
// them has a number or a name that says what the code does with it.
//
// The library was built with link-time code generation. The order of the declarations in this header is part of the result: it decides in which
// order the linker looks at the functions, and so which registers they get. New declarations of functions must not be put in between.
#pragma once
#include "xl.h"
#include <string.h>

#define ASSEMBLY __declspec(naked)    // in front of functions that are hand-written assembly in the executable too

typedef volatile dword push_dword;   // writes to the push buffer keep their order

// ---- errors
#define ERROR_FAIL 0x80004005                 // E_FAIL
#define ERROR_NO_MEMORY 0x8007000e            // E_OUTOFMEMORY
#define ERROR_ARGUMENT 0x80070057             // E_INVALIDARG
#define ERROR_NOT_FOUND 0x88760866            // D3DERR_NOTFOUND
#define ERROR_TEST_NOT_FINISHED 0x88760828    // the chip has not written the result of a visibility test yet

// ---- memory: attributes for XMemAllocDefault and XMemFreeDefault (see include/xapi_lib.h): from the heap or physical, protection, alignment;
// 0x80 in the third byte stands for this library
#define HEADER_MEMORY 0x64800000              // headers and lists, cleared
#define HEADER_MEMORY_FREED 0x24800000
#define PUSH_BUFFER_MEMORY 0xbc800000
#define BUFFER_MEMORY 0xbe800000              // back buffers and depth buffer
#define TEXTURE_MEMORY 0xb7800000
#define PALETTE_MEMORY 0xb6800000
#define NOTIFIER_MEMORY 0xac800000
#define FILM_MEMORY 0xae800000
#define REPORT_MEMORY 0xa1800000
#define PHYSICAL_MEMORY_FREED 0xa1800000      // for all of the physical ones

#define PHYSICAL_BITS 0xfffffff            // the bits of an address that the chip wants
#define CACHED_ADDRESS 0x80000000             // physical memory as the processor sees it
#define UNCACHED_ADDRESS 0xf0000000           // the same without its cache, for writing

// ---- resources: `common`
#define RESOURCE_REFERENCES 0xffff            // the title's references
#define RESOURCE_TYPE 0x70000
#define TYPE_VERTEX_BUFFER 0
#define TYPE_INDEX_BUFFER 0x10000
#define TYPE_PUSH_BUFFER 0x20000              // commands that were recorded
#define TYPE_PALETTE 0x30000
#define TYPE_TEXTURE 0x40000
#define TYPE_SURFACE 0x50000
#define TYPE_PATCHES 0x60000                  // changes for a recorded push buffer
#define RESOURCE_USES 0x780000                // the device's own references ..
#define RESOURCE_USE 0x80000                  // .. and one of them
#define RESOURCE_HELD (RESOURCE_USES | RESOURCE_REFERENCES)
#define RESOURCE_ALLOCATED 0x1000000          // on all headers for which this library has taken memory, and on its own buffers
#define RESOURCE_OWN_PICTURE 0x80000000       // a surface with its picture right behind it; of a push buffer: its memory is not freed

// the public numbers of the kinds (D3DRTYPE_); those from 8 on exist only on the console
enum { RTYPE_SURFACE = 1, RTYPE_VOLUME, RTYPE_TEXTURE, RTYPE_VOLUME_TEXTURE, RTYPE_CUBE_TEXTURE, RTYPE_VERTEX_BUFFER, RTYPE_INDEX_BUFFER,
	RTYPE_PUSH_BUFFER, RTYPE_PALETTE, RTYPE_PATCHES };

struct s_resource            // every resource starts with these three
{
	dword common;            // RESOURCE_ bits
	dword data;              // physical address
	dword lock;              // the fence after its last use, 0 = not in use
};

// `format` of a surface, in the chip's form (NV097_SET_TEXTURE_FORMAT)
#define HEADER_OBJECT_A 1                     // the memory object of NV097_SET_CONTEXT_DMA_A: ordinary memory
#define HEADER_CUBE 4
#define HEADER_NO_BORDER 8                    // the color outside comes from the texture stage state, not from the texture
#define HEADER_DIMENSIONS 0xf0                // 2 or 3
#define HEADER_FORMAT 0xff00                  // FORMAT_ number
#define HEADER_LEVELS 0xf0000                 // then the logarithms of width, height and depth, four bits each

struct s_surface : s_resource    // textures and surfaces
{
	dword format;            // HEADER_ bits
	dword size;              // 0 for swizzled and compressed ones, else width - 1, height - 1 (12 bits each) and pitch / 64 - 1
	s_resource *parent;      // the texture that a surface belongs to, or null

	__forceinline dword width() const { return size == 0 ? 1 << ((format >> 20) & 0xf) : (size & 0xfff) + 1; }
	__forceinline dword height() const { return size == 0 ? 1 << ((format >> 24) & 0xf) : ((size >> 12) & 0xfff) + 1; }
	__forceinline dword format_code() const { return (format & HEADER_FORMAT) >> 8; }
};

#define MAXIMUM(a, b) ((a) > (b) ? (a) : (b))
#define MINIMUM(a, b) ((a) < (b) ? (a) : (b))

// the number of a surface's format; the compiler reads it from memory each time, if no variable stands between
#define FORMAT_CODE(surface) (((surface)->format & HEADER_FORMAT) >> 8)

// formats: the chip's numbers. Those without LINEAR_ are swizzled.
#define FORMAT_A1R5G5B5 0x02
#define FORMAT_X1R5G5B5 0x03
#define FORMAT_R5G6B5 0x05
#define FORMAT_A8R8G8B8 0x06
#define FORMAT_X8R8G8B8 0x07
#define FORMAT_DXT1 0x0c
#define FORMAT_DXT3 0x0e
#define FORMAT_DXT5 0x0f
#define FORMAT_LINEAR_A1R5G5B5 0x10
#define FORMAT_LINEAR_R5G6B5 0x11
#define FORMAT_LINEAR_A8R8G8B8 0x12
#define FORMAT_LINEAR_L8 0x13
#define FORMAT_LINEAR_G8B8 0x17
#define FORMAT_LINEAR_X1R5G5B5 0x1c
#define FORMAT_LINEAR_X8R8G8B8 0x1e
#define FORMAT_D24S8 0x2a                     // depth, 24 bits, and stencil
#define FORMAT_F24S8 0x2b                     // the same, the depth being a float
#define FORMAT_D16 0x2c
#define FORMAT_F16 0x2d
#define FORMAT_LINEAR_D24S8 0x2e
#define FORMAT_LINEAR_F24S8 0x2f
#define FORMAT_LINEAR_D16 0x30
#define FORMAT_LINEAR_F16 0x31

// g_format_properties
#define PROPERTY_SWIZZLED 1
#define PROPERTY_LINEAR 2
#define PROPERTY_BITS 0x3c                    // the bits of a pixel, as a number
#define PROPERTY_DEPTH 0x40                   // can be a depth buffer
#define PROPERTY_TARGET 0x80                  // can be a render target

// the largest values of a depth buffer
#define HIGHEST_D16 65535.0f
#define HIGHEST_D24 16777215.0f
#define HIGHEST_F16 511.9375f
#define HIGHEST_F24 1e30f

struct s_fence { dword time; push_dword *push; };     // its number, and its place in the push buffer

struct s_shader              // a vertex shader; its handle is the address + 1
{
	// for each input of the chip: where it comes from. `format`: type in the low four bits, number of values above
	struct s_slot { dword stream, offset, format, field_c; };

	dword field_0;
	dword flags;             // SHADER_ bits
	dword field_8;
	dword program_size;      // dwords
	dword coordinate_counts; // of the four sets of texture coordinates, 8 bits each
	s_slot slots[16];
	dword program[1];        // push buffer code that loads constants and program
};

#define SHADER_WRITES_CONSTANTS 1
#define SHADER_TRANSFORMED 2                  // the vertices are in screen coordinates already
#define SHADER_PROGRAM 0x10                   // a vertex program, not the fixed pipeline
#define SHADER_DIFFUSE 0x400                  // the vertices have these colors
#define SHADER_SPECULAR 0x800
#define SHADER_BACK_DIFFUSE 0x1000
#define SHADER_BACK_SPECULAR 0x2000

#define SLOT_FLOATS(count) ((count) << 4 | 2)
#define SLOT_COLOR 0x40                       // four bytes
#define SLOT_NOTHING 2                        // no floats

// vertex format codes (the public D3DFVF_ numbers)
#define VERTEX_POSITION 0xe
#define VERTEX_PLAIN 2                        // x, y, z
#define VERTEX_TRANSFORMED 4                  // position with 1 / w, in pixels
#define VERTEX_ONE_WEIGHT 6                   // from here on in steps of 2: one more blending weight each
#define VERTEX_NORMAL 0x10
#define VERTEX_DIFFUSE 0x40
#define VERTEX_SPECULAR 0x80

struct s_stream { s_resource *buffer; dword stride, offset; };         // as the title gives them directly

struct s_stream_source { dword stride, offset; s_resource *buffer; };  // as the library keeps them

struct s_parameters          // how the device is to be set up; the public D3DPRESENT_PARAMETERS
{
	dword width, height, format, buffer_count;
	dword multisample;       // MULTISAMPLE_ bits
	dword swap_effect;
	dword window, windowed;  // not used here
	dword has_depth, depth_format;
	dword flags;             // SHOW_ bits
	dword refresh;           // retraces a second: 50 or 60, 0 = as the console does it
	dword interval;          // INTERVAL_ number
	const s_surface *buffers[3];    // the title's own buffers, null = the library makes them
	const s_surface *depth;
};

#define SWAP_EFFECT_COPY 3

// `multisample`
#define MULTISAMPLE_NONE 0x11
#define MULTISAMPLE_X(samples) ((samples) >> 4 & 0xf)      // samples side by side ..
#define MULTISAMPLE_Y(samples) ((samples) & 0xf)           // .. and one above the other
#define MULTISAMPLE_QUINCUNX 0x100            // the filter that makes one pixel out of the samples; without these two FILTER_LINEAR
#define MULTISAMPLE_GAUSSIAN 0x200
#define MULTISAMPLE_BY_CHIP 0x1000            // multisampling: the chip writes several samples; without it supersampling
#define MULTISAMPLE_SCALED 0x2000
#define MULTISAMPLE_FORMAT 0xf0000            // another format for the back buffer than for the picture

// how the target's samples are arranged: values of the two render states MULTISAMPLE_MODE and TARGET_MULTISAMPLE_MODE
#define SAMPLES_ONE 0
#define SAMPLES_TWO 1
#define SAMPLES_FOUR 2

// `flags`
#define SHOW_WIDE 0x10
#define SHOW_INTERLACED 0x20
#define SHOW_PROGRESSIVE 0x40
#define SHOW_FIELDS 0x80                      // each half picture is a picture of its own
#define SHOW_PIXEL_CLOCK 0x100                // asks for a mode with MODE_PIXEL_CLOCK
#define SHOW_EMULATE_REFRESH 0x200            // if the display cannot do 50 or 60, count them with the timer

// `interval`
#define INTERVAL_DEFAULT 0
#define INTERVAL_ONE 1
#define INTERVAL_TWO 2
#define INTERVAL_FOUR 4                       // the chip gets 3 for it
#define INTERVAL_AT_ONCE 0x80000000           // do not wait for the retrace if the picture is late (or at all, alone)

// bits of D3DDevice_Swap
#define SWAP_DRAW 1                           // draw the back buffer into the front buffer
#define SWAP_TARGET 2                         // only make the front buffer the target; the title draws itself
#define SWAP_FINISH 4

struct s_viewport { dword x, y, width, height; float near_z, far_z; };

struct s_channel            // the user registers of the push buffer channel
{
	byte unknown_0[0x40];
	volatile dword put;      // the chip reads as far as this
	volatile dword get;      // and is here
};

struct s_registers          // the graphics chip; the driver reaches the other registers with REGISTER (d3d8_miniport.h)
{
	dword dwords[0x3240 / 4];
	volatile dword queue_put;                 // NV_PFIFO_CACHE1_DMA_PUT
	volatile dword queue_get;                 // NV_PFIFO_CACHE1_DMA_GET
	byte unknown_3248[0x100410 - 0x3248];
	volatile dword write_buffer;              // NV_PFB_WBC
	byte unknown_100414[0x400700 - 0x100414];
	volatile dword graphics_status;           // NV_PGRAPH_STATUS, 0 = idle
	byte unknown_400704[0x400b10 - 0x400704];
	volatile dword mark;                      // NV_PGRAPH_PATT_COLOR0. No pattern is ever used; the fences leave their place here
};

#define WRITE_BUFFER_FLUSH 0x10000            // is set to empty it, and goes out when that is done

struct s_flip { volatile dword pending; volatile dword retrace; dword address; };     // a picture to be shown at a retrace

struct s_channel;
struct s_graphics_object { dword handle; word field_4, engine; dword kind; dword instance; };     // `instance`: address in instance memory / 16

struct s_list { s_list *next, *previous; };

struct s_event              // a kernel event
{
	byte type, absolute, size, inserted;
	dword signaled;
	s_list waiting;
};

#define NO_CHANNEL 2                          // `graphics_channel` between two channels

struct s_clock { dword divider, multiplier, one, shift; };     // rate = crystal * multiplier / (one << shift) / divider

struct s_miniport           // the driver: what lies below Direct3D
{
	s_registers *registers;
	dword display_pitch;
	dword display_mode;      // as the kernel wants it for AvSetDisplayMode
	dword display_format;
	dword instance_memory;
	byte interrupt[0x70];
	byte deferred_call[0x1c];
	dword interrupts_enabled;
	dword deferred_call_pending;
	dword chip_id;
	dword memory_size;
	dword field_b0;
	dword allowed_interrupts;     // for NV_PMC_INTR_EN_0
	dword field_b8;
	dword crystal_rate;      // hertz
	dword revision;
	dword clock_rates[3];    // hertz
	s_clock clocks[3];
	dword channel_number;
	dword dma_channels;      // a bit for each channel that reads a push buffer
	dword used_channels;     // a bit for each
	dword context_instance;  // the state of the channel in the graphics engine: address in instance memory / 16
	dword field_110;
	dword field_114;
	dword field_118;
	dword fifo_interrupts;   // for NV_PFIFO_INTR_EN_0
	dword fifo_delay;
	dword field_124;
	dword fifo_contexts;     // address of the states of the channels in the queue
	dword fifo_contexts_2;   // their second part, never used
	dword handle_table;
	dword graphics_channel;  // the current one, or NO_CHANNEL
	dword graphics_contexts[2];   // their states: address in instance memory / 16
	dword context_table;     // the chip's table of them, also / 16
	dword contexts[2];       // the 3-D object of each channel
	dword saved_config_0;    // registers as they were before the start
	dword saved_config_1;
	dword saved_enable;
	dword saved_interrupts;
	dword field_15c;
	dword next_instance;     // free instance memory begins here, / 16
	void *shutdown_routine;  // from here on a record for the kernel, with the next two dwords
	dword shutdown_order;
	dword unknown_16c[2];
	s_flip flips[2];
	void (__cdecl *swap_callback)(void *);
	void (__cdecl *retrace_callback)(void *);
	s_event retrace_event;
	s_event fence_event;     // a thread waits for a fence
	dword mode_flags;        // MODE_ bits
	dword mode_pending;      // the mode is chosen, but the encoder does not have it yet
	dword flip_count;        // pictures shown
	dword retrace_count;
	dword next_flip_retrace; // when the picture after the last one should come
	dword last_flip_retrace;
	dword flips_ordered;
	dword first_field;       // 1 while the display shows the first half picture
	dword retrace_length;    // processor clocks from one retrace to the next
	dword retrace_clock;     // when the last one was
	byte gamma[2][0x300];    // red, green, blue: 256 values each
	dword gamma_pending[2];
	dword gamma_index;
	byte unknown_7e8[4];
	dword debug_registers[11];    // values for them, see start_graphics; the render states change [5] and [6]
	dword timer_running;
	dword field_81c;
	qword retrace_interval;  // nanoseconds, if the timer counts the retraces, else 0
	qword next_retrace_time;
	qword alarms[2];
	int next_alarm;          // the one that the timer has, -1 = none
	int user_alarm;          // the title's
	void (__cdecl *alarm_callback)(void *);
	void *alarm_context;

	int map_registers();
	int start();
	int open_channel(s_graphics_object *object, s_channel **channel);
	int register_object(const s_graphics_object *object);
	void save_graphics_channel(dword channel);
	void set_pixel_clock();
	int read_identity();
	int start_units();
	int enable_units();
	void reset_gamma(dword index);
	int create_memory_object(dword handle, dword kind, dword address, dword limit, s_graphics_object *object);
	void stop_pusher(dword *saved);
	void set_alarm(qword time, dword absolute);
	dword read_processor_clock();
	dword show_due_pictures();
	dword handle_retrace();
	dword handle_timer();
	dword handle_graphics();
	void run_command(dword data);
	void show_picture(dword address);
	void load_gamma(const byte *gamma);
	void stop();
	void read_clocks();
	void claim_instance_memory();
	void start_display();
	void reset_overlay();
	void clear_context_table();
	void reset_fifo();
	void start_graphics();
	void wait_for_graphics();
	void switch_graphics_channel(dword channel);
	void start_fifo();
	void switch_fifo_channel(dword a);
	void open_fifo_channel(dword requests, dword trigger, dword size, s_graphics_object *object);
	void fill_graphics_context();
	void enter_handle(dword channel, dword instance, dword hash, dword handle, dword type);
	HRESULT choose_video_mode(dword width, dword height, dword a, dword b, dword format, dword pitch);
	int set_tile(dword index, dword memory, dword size, dword pitch, dword flags, dword start, dword offset);
	int free_tile(dword index, dword offset);
};

struct s_pixel_shader { dword field_0, field_4; const dword *definition; };      // `definition`: the first 57 render states, then three dwords

struct s_tile { dword flags; dword memory; dword size, pitch, depth_start, depth_offset; };

#define TILE_SECOND_BANK 1                    // depth lies in the other bank than color, so that both can be open
#define TILE_COMPRESSED 0x80000000            // depth values are compressed ..
#define TILE_32_BITS 0x4000000                // .. of 32 bits each
#define TILE_COLOR 0                          // the numbers of the library's own two
#define TILE_DEPTH 1

struct s_rectangle { long left, top, right, bottom; };
struct s_point { long x, y; };

struct s_device
{
	push_dword *put;             // next free dword of the push buffer
	push_dword *limit;           // from here on begin_push asks for a new segment; see PUSH_ROOM
	dword flags;                 // DEVICE_ bits
	dword texture_kinds[4];      // KIND_ bits of the texture that is set
	dword base_index;            // is added to all indices
	dword sent_base;             // the base for which the addresses of the streams were sent
	dword *push_start;
	dword *push_end;
	dword time;                  // number of the next fence
	volatile dword *gpu_time;    // number of the last one that the chip has reached
	dword segment;               // the last segment that was begun
	dword segment_mask;
	dword field_3c;
	dword wraps;                 // how often the push buffer began again from the start
	dword wrap_size;             // bytes that were used at the last time
	s_fence *segments;           // the fence at the start of each segment, a ring
	dword unknown_4c;
	dword patches_waiting;       // see d3d_run_patches; read as g_patches_waiting
	dword unknown_54[2];
	push_dword *cached_get;      // the last place where the chip was seen, and the round
	dword cached_wraps;
	s_fence recent[64];          // the last fences, by (number / 2) & 63
	byte patches[64][20];        // read as g_device_patches
	s_resource *recording;       // while DEVICE_RECORDING: the resource that gets the commands, in place of the push buffer
	dword recorded;              // bytes
	dword field_76c;
	dword *outside_put;          // the write position in the push buffer meanwhile
	dword texture_controls[4];   // NV097_SET_TEXTURE_CONTROL0 of each stage with a texture
	struct s_pixel_shader *pixel_shader;
	dword final_combiner;        // the pixel shader has a last combiner of its own, if this is not 0
	dword fits_programs;         // the pixel shader wants its texture programs fitted to the textures
	dword texture_programs;      // PROGRAM_ numbers of the pixel shader, 5 bits for each stage
	s_shader *vertex_shader;
	dword vertex_shader_handle;
	dword program_start;         // first instruction of the vertex program
	s_resource *indices;
	void *field_7a4;
	dword field_7a8;
	const struct s_light *lights[8];
	dword light_kinds;           // two bits for each light (NV097_SET_LIGHT_ENABLE_MASK), 0 = off
	dword color_sources;         // see d3d_color_sources
	struct s_report *reports[64];    // results of visibility tests, 256 in each block
	volatile dword tool_command; // TOOL_ number: what the tool on another computer wants, and the answer
	dword tool_state;            // TOOL_FILMS, TOOL_PLAYS
	void *tool_data;             // what the command is about; later the memory for a picture
	byte unknown_8e0[0x924 - 0x8e0];
	s_pixel_shader own_shader;   // the one that SetPixelShaderProgram fills in
	dword field_930;
	s_registers *registers;
	dword reference_count;
	float near_w;                // w at the near and at the far plane of the projection
	dword far_w;                 // a float
	float inverse_far_w;
	float depth_scale;           // the largest value of the depth buffer
	dword depth_pitch;
	dword normal_stages;         // a bit for each texture stage whose coordinates are made from the normal
	dword target_width;          // of the part of the target that is used, in pixels as the title counts them
	dword target_height;
	float scale_x;               // from the title's pixels to those of the target
	float scale_y;
	float scale;                 // the smaller one
	dword detail_bias;           // a float: g_detail_biases for this scale
	float buffer_scale_x;        // the same as scale_x and scale_y for the back buffer, before multisampling is taken out
	float buffer_scale_y;
	dword unknown_974[3];
	float projection_viewport[16];
	byte unknown_9c0[0xb00 - 0x9c0];
	dword direct_shader;         // the handle that d3d_set_direct_streams got
	dword stream_count;
	s_stream streams[16];
	byte unknown_bc8[0xc60 - 0xbc8];
	float matrices[10][16];      // MATRIX_ numbers
	dword viewport_x;            // as s_viewport
	dword viewport_y;
	dword viewport_width;
	dword viewport_height;
	float viewport_near;
	float viewport_far;
	float offset_x;              // is added to all positions: 17/32, so that a pixel's middle is where Direct3D wants it
	float offset_y;
	byte materials[0x88];        // front and back, see materials_of in state_changes.cpp
	s_resource *textures[4];
	s_resource *palettes[4];
	byte unknown_fa8[0x10a8 - 0xfa8];
	dword program[136][4];       // a copy of the vertex programs
	dword constant_mode;         // as given to D3DDevice_SetShaderConstantMode, without bit 0x10
	dword copy_state[8];         // for the 2-D objects: [0] the format for copies, 0 = by the size of the pixels
	dword field_194c[8];
	dword multisample;           // MULTISAMPLE_ bits
	dword swap_effect;
	dword swap_times[2];         // the fences of the last two swaps
	dword stipple[32];
	void (__cdecl *callback)(dword);     // the title's, before the thread waits for the chip
	dword callback_time;         // the fence that is waited for
	s_surface *render_target;
	s_surface *depth_buffer;
	dword target_format;         // NV097_SET_SURFACE_FORMAT for both
	dword buffer_count;
	s_surface *back_buffer;      // the first of the `buffer_count` buffers
	s_surface *front_buffer;
	s_surface *third_buffer;
	s_surface *own_depth_buffer; // the one that was made with the device
	s_surface buffer_headers[3];
	s_surface depth_header;
	void *buffer_memory;
	void *extra_memory;          // of the pictures to be shown, if the back buffer is of another size
	void *depth_memory;
	s_surface *saved_target;     // while the library draws itself
	s_surface *saved_depth;
	s_surface *saved_textures[4];
	s_viewport saved_viewport;
	s_tile tiles[8];
	s_rectangle scissors[8];
	dword scissor_count;
	dword scissors_exclusive;
	float fixed_clip_near;       // depths outside of these are clipped: for the fixed pipeline ..
	float fixed_clip_far;
	float program_clip_near;     // .. and for programs and transformed vertices
	float program_clip_far;
	byte clip_flags;             // CLIP_ bits
	byte unknown_1c19[3];
	dword field_1c1c;
	s_channel *channel;
	dword field_1c24;
	s_miniport miniport;
	dword swap_count;
	dword color_instance;        // the memory objects for color, depth and the target of copies: address in instance memory / 16
	dword depth_instance;
	dword copy_instance;
	void *notifiers;             // memory in which the chip answers: *gpu_time, then the next two
	dword *copy_notifier;
	dword *notifier;
	dword unknown_2494[3];

	void close();
};

// `flags` of the device
#define DEVICE_NOISE 1                        // the noise for DXT1 is switched on
#define DEVICE_AFFINE 2                       // the projection leaves w alone
#define DEVICE_RECORDING 4
#define DEVICE_NO_COPIES 0x10                 // the title wants a "pure" device (D3DCREATE_PUREDEVICE): some states are not kept
#define DEVICE_STAGES_USE_SPECULAR 0x40       // an argument of a texture stage is the specular color, so it must be calculated
#define DEVICE_STALL_LATER 0x100              // the chip has not been told yet to wait for the old picture to leave the display
#define DEVICE_OWN_CONSTANTS 0x200            // the title uses all constants: no viewport in them
#define DEVICE_DRAWING 0x800                  // between begin and end of a primitive: no fence may be written
#define DEVICE_FENCE_LATER 0x1000             // a segment began meanwhile
#define DEVICE_STOPPED 0x2000                 // see g_stop_after_kick
#define DEVICE_SWAPS_BY_COPY 0x4000
#define DEVICE_SAMPLES 0x8000                 // the target has several samples for a pixel
#define DEVICE_BUMP_STAGES 0x10000            // a texture stage has a bump operation

// `texture_kinds`: bits of the header, and
#define KIND_CUBE HEADER_CUBE
#define KIND_DEPTH 0x40000000                 // a linear depth texture
#define KIND_NONE 0x80000000                  // no texture
#define KIND_HEADER_BITS 0x20f4               // the bits of the header that count
#define KIND_LINEAR_DEPTH_BIT 0x2000          // of the format: on for 0x20 and more
#define DIMENSIONS_2 0x20                     // HEADER_DIMENSIONS
#define DIMENSIONS_3 0x30

// `clip_flags`
#define CLIP_FIXED_GIVEN 1                    // the title has set the range, it is not calculated
#define CLIP_PROGRAM_GIVEN 2

// `matrices`
#define MATRIX_VIEW 0
#define MATRIX_PROJECTION 1
#define MATRIX_TEXTURE 2                      // for four stages
#define MATRIX_WORLD 6                        // four, for vertex blending

// `mode` of D3DDevice_SetShaderConstantMode
#define CONSTANTS_FIXED 0                     // 96 constants, the rest belongs to the fixed pipeline
#define CONSTANTS_ALL 1                       // all 192: the fixed pipeline cannot be used
#define CONSTANTS_NO_VIEWPORT 0x10

// `flags` for d3d_set_fence
#define FENCE_NEW_SEGMENT 1
#define FENCE_NO_KICK 2

// `flags` for d3d_wait_for_fence; the title's callback gets them too
#define WAIT_FOR_SWAP 1
#define WAIT_FOR_ALL 2
#define WAIT_FOR_SPACE 8                      // the fence stands in the push buffer behind other commands: the chip need not be idle for it
#define WAIT_FOR_RESOURCE 0x10
#define WAIT_SPINS 0x80000000                 // told to the callback: it is short, the thread does not sleep

// `debug_registers` of the driver: the two that render states change, their registers and bits
#define DEBUG_DEPTH 5
#define DEBUG_DEPTH_2 6
#define REGISTER_DEBUG_DEPTH 0x400094
#define REGISTER_DEBUG_DEPTH_2 0x400b80
#define DEBUG_DEPTH_KEEP_UNCOMPRESSED 8
#define DEBUG_DEPTH_2_ALWAYS_READ 0x100000
#define DEBUG_DEPTH_2_READ 0x8000000

// `flags` for D3DDevice_Clear
#define CLEAR_DEPTH 1
#define CLEAR_STENCIL 2
#define CLEAR_COLOR 0xf0                      // red, green, blue, alpha: a bit each

// ---- software commands: the low five bits of the value of NO_OPERATION, the argument above. Some have two arguments, which the methods
// SET_ZSTENCIL_CLEAR_VALUE and SET_COLOR_CLEAR_VALUE leave in the chip's registers
#define COMMAND_SHOW_PICTURE 1                // interval in the lowest 3 bits, 8 = at once; the rest is the address
#define SHOW_AT_ONCE 8
#define COMMAND_SIGNAL_FENCE 5
#define COMMAND_CALLBACK 6                    // calls a function; arguments: function, its argument
#define COMMAND_CALLBACK_IDLE 7               // the same, when the chip is idle
#define COMMAND_NOISE 8                       // the noise for DXT1: 1 = on
#define COMMAND_WRITE_REGISTER 9              // arguments: register, value
#define COMMAND_NOTHING 11
#define COMMAND_PATCH_COUNTED 12              // argument: address of a record for d3d_run_patches
#define COMMAND_PATCH_OF_DEVICE 13            // argument: number of the record in the device
#define COMMAND_PATCH 14
#define COMMAND(number, argument) ((argument) << 5 | (number))

// ---- changes that are sent before the next draw: g_changes
#define CHANGED_TEXTURE(stage) (1 << (stage))
#define CHANGED_TEXTURES 0xf
#define CHANGED_STREAM_FORMATS 0x10
#define CHANGED_STREAMS 0x40
#define CHANGED_SHADER 0x70                   // both, and 0x20, which nothing here looks at
#define CHANGED_POINTS 0x100
#define CHANGED_MATRICES 0x200
#define CHANGED_TEXTURE_MATRICES 0x400
#define CHANGED_COMBINERS 0x800
#define CHANGED_LIGHTING 0x1000
#define CHANGED_FOG 0x2000
#define CHANGED_TEXTURE_PROGRAMS 0x4000
#define CHANGED_LIGHT_COLORS 0x8000           // the material's: the products for all lights
#define CHANGED_LIGHT(i) (0x10000 << (i))
#define CHANGED_LIGHTS 0xff0000
#define CHANGED_ALL (CHANGED_TEXTURES | CHANGED_SHADER | CHANGED_POINTS | CHANGED_MATRICES | CHANGED_TEXTURE_MATRICES | CHANGED_COMBINERS | \
	CHANGED_LIGHTING | CHANGED_FOG | CHANGED_TEXTURE_PROGRAMS | CHANGED_LIGHTS)
#define CHANGED_DIRECT_STREAMS 0x40000000     // not a change: the streams come from the title directly
#define CHANGED_OWN_MATRICES 0x80000000       // not a change: the title sends its matrices itself

// ---- render states. 0 to 91: one method each (g_render_state_methods). 92 to 135: only kept, and marked in g_changes. From 136 on each has
// a function. 0 to 56 are the pixel shader's.
enum
{
	RS_FINAL_COMBINER = 8,       // two dwords
	RS_DEPTH_FUNCTION = 57, RS_ALPHA_FUNCTION, RS_BLEND, RS_ALPHA_TEST, RS_ALPHA_REFERENCE, RS_SOURCE_BLEND, RS_TARGET_BLEND, RS_DEPTH_WRITE,
	RS_DITHER, RS_SHADE_MODE, RS_COLOR_WRITE, RS_STENCIL_DEPTH_FAIL, RS_STENCIL_PASS, RS_STENCIL_FUNCTION, RS_STENCIL_REFERENCE,
	RS_STENCIL_MASK, RS_STENCIL_WRITE_MASK, RS_BLEND_OPERATION, RS_BLEND_COLOR, RS_SWATH_WIDTH, RS_OFFSET_SLOPE, RS_OFFSET_UNITS,
	RS_OFFSET_POINTS, RS_OFFSET_LINES, RS_OFFSET_AREAS, RS_DEPTH_CLIP, RS_STIPPLE,
	RS_FOG = 92, RS_FOG_MODE, RS_FOG_START, RS_FOG_END, RS_FOG_DENSITY, RS_FOG_BY_RANGE,
	RS_WRAP_0,                   // for four sets of texture coordinates
	RS_LIGHTING = 102, RS_SPECULAR, RS_LOCAL_VIEWER, RS_COLOR_VERTEX,
	RS_BACK_SPECULAR_SOURCE, RS_BACK_DIFFUSE_SOURCE, RS_BACK_AMBIENT_SOURCE, RS_BACK_EMISSIVE_SOURCE,
	RS_SPECULAR_SOURCE, RS_DIFFUSE_SOURCE, RS_AMBIENT_SOURCE, RS_EMISSIVE_SOURCE,
	RS_BACK_AMBIENT, RS_AMBIENT, RS_POINT_SIZE, RS_POINT_SIZE_LEAST, RS_POINT_SPRITE, RS_POINT_SCALE,
	RS_POINT_SCALE_A, RS_POINT_SCALE_B, RS_POINT_SCALE_C, RS_POINT_SIZE_MOST,
	RS_SWAP_FILTER = 126,        // FILTER_ number for the back buffer at a swap by copy
	RS_INTERVAL,                 // INTERVAL_ number
	RS_TEXTURE_PROGRAMS = 136, RS_VERTEX_BLEND, RS_FOG_COLOR, RS_FILL_MODE, RS_BACK_FILL_MODE, RS_TWO_SIDED, RS_NORMALIZE, RS_DEPTH_TEST,
	RS_STENCIL, RS_STENCIL_FAIL, RS_FRONT_FACE, RS_CULL_MODE, RS_TEXTURE_FACTOR, RS_Z_BIAS, RS_LOGIC_OPERATION, RS_EDGE_ANTIALIAS,
	RS_ANTIALIAS, RS_MULTISAMPLE_MASK, RS_MULTISAMPLE_MODE, RS_TARGET_MULTISAMPLE_MODE, RS_SHADOW_FUNCTION, RS_LINE_WIDTH, RS_SAMPLE_ALPHA,
	RS_NOISE, RS_YUV, RS_OCCLUSION_CULL, RS_STENCIL_CULL, RS_DEPTH_ALWAYS_READ, RS_DEPTH_READ, RS_KEEP_UNCOMPRESSED, RS_COUNT
};
#define FIRST_MARKED_STATE 92                 // where the second and the third group begin
#define FIRST_FUNCTION_STATE 136
#define PIXEL_SHADER_STATES 57

#define DEPTH_TEST_BY_W 2                     // RS_DEPTH_TEST

// ---- texture stage states: the numbers 0 to 11 are about the texture, 12 to 20 about the combiners
enum
{
	TS_ADDRESS_U, TS_ADDRESS_V, TS_ADDRESS_W, TS_MAGNIFY, TS_MINIFY, TS_MIP_FILTER, TS_DETAIL_BIAS, TS_FIRST_LEVEL, TS_ANISOTROPY,
	TS_COLOR_KEY_MODE, TS_COLOR_SIGNS, TS_ALPHA_KILL, TS_COLOR_OPERATION, TS_COLOR_ARGUMENT_0, TS_COLOR_ARGUMENT_1, TS_COLOR_ARGUMENT_2,
	TS_ALPHA_OPERATION, TS_ALPHA_ARGUMENT_0, TS_ALPHA_ARGUMENT_1, TS_ALPHA_ARGUMENT_2, TS_RESULT, TS_TRANSFORM, TS_BUMP_MATRIX,
	TS_BUMP_SCALE = 26, TS_BUMP_OFFSET, TS_COORDINATES, TS_BORDER_COLOR, TS_COLOR_KEY, TS_COUNT = 32
};

// TS_MAGNIFY, TS_MINIFY, TS_MIP_FILTER: the public D3DTEXF_ numbers but 4
#define FILTER_POINT 1
#define FILTER_LINEAR 2
#define FILTER_ANISOTROPIC 3
#define FILTER_QUINCUNX 4                     // five samples; this and the next only to make a picture smaller
#define FILTER_GAUSSIAN 5

// TS_COORDINATES: a set of the vertex in the low half, or generated ones (the public D3DTSS_TCI_ numbers and one more)
#define COORDINATES_FROM_NORMAL 0x10000
#define COORDINATES_FROM_POSITION 0x20000
#define COORDINATES_FROM_REFLECTION 0x30000
#define COORDINATES_FROM_OBJECT 0x40000

// TS_TRANSFORM
#define TRANSFORM_PROJECTED 0x100             // divide by the last coordinate; the count stands in the low byte

// operations (the public D3DTOP_ meanings, with other numbers from 12 on)
enum { OP_DISABLE = 1, OP_ARGUMENT_1, OP_ARGUMENT_2, OP_MODULATE, OP_MODULATE_2X, OP_MODULATE_4X, OP_ADD, OP_ADD_SIGNED, OP_ADD_SIGNED_2X,
	OP_SUBTRACT, OP_ADD_SMOOTH, OP_BLEND_DIFFUSE_ALPHA, OP_BLEND_CURRENT_ALPHA, OP_BLEND_TEXTURE_ALPHA, OP_BLEND_FACTOR_ALPHA,
	OP_BLEND_TEXTURE_ALPHA_PREMULTIPLIED, OP_PREMODULATE, OP_MODULATE_ALPHA_ADD_COLOR, OP_MODULATE_COLOR_ADD_ALPHA,
	OP_MODULATE_INVERSE_ALPHA_ADD_COLOR, OP_MODULATE_INVERSE_COLOR_ADD_ALPHA, OP_DOT_PRODUCT, OP_MULTIPLY_ADD, OP_INTERPOLATE, OP_BUMP,
	OP_BUMP_LUMINANCE };

// arguments (the public D3DTA_ numbers)
enum { ARGUMENT_DIFFUSE, ARGUMENT_CURRENT, ARGUMENT_TEXTURE, ARGUMENT_FACTOR, ARGUMENT_SPECULAR, ARGUMENT_TEMPORARY };
#define ARGUMENT_KIND 0xf
#define ARGUMENT_COMPLEMENT 0x10
#define ARGUMENT_ALPHA 0x20                   // its alpha in all components

// programs of a texture stage in the chip
#define PROGRAM_NONE 0
#define PROGRAM_2D 1
#define PROGRAM_3D 2                          // also for depth textures, whose third coordinate is what they are compared with
#define PROGRAM_CUBE 3
#define PROGRAM_PASS_THROUGH 4
#define PROGRAM_CLIP_PLANE 5
#define PROGRAM_BUMP 6
#define PROGRAM_BUMP_LUMINANCE 7
#define PROGRAM_DOT_DEPTH 10
#define PROGRAM_DOT_3D 13
#define PROGRAM_DOT_CUBE 14
#define PROGRAM_DOT_PRODUCT 17

// the elements of a vertex, by their number in the chip
enum { ELEMENT_POSITION, ELEMENT_WEIGHTS, ELEMENT_NORMAL, ELEMENT_DIFFUSE, ELEMENT_SPECULAR, ELEMENT_FOG, ELEMENT_POINT_SIZE,
	ELEMENT_BACK_DIFFUSE, ELEMENT_BACK_SPECULAR, ELEMENT_COORDINATES };      // four sets of coordinates

// where the title has red the chip wants blue
#define EXCHANGE_RED_BLUE(color) (((color) & 0xff00ff00) | ((color) & 0xff) << 16 | ((color) >> 16) & 0xff)

// ---- commands of the push buffer
#define METHOD(count, method) ((count) << 18 | (method))      // the values go to `method` and the methods behind it
#define METHOD_ON(subchannel, count, method) ((count) << 18 | (subchannel) << 13 | (method))      // for another object than the 3-D one
#define REPEATED(method) (0x40000000 | (method))              // all values go to the same method
#define JUMP(address) (((dword)(address) & PHYSICAL_BITS) + 1)     // the chip reads on at another address

#define PUSH_ROOM 128                         // dwords that a function may write after one begin_push. `limit` lies so much and one dword (for a
                                              // jump) before the end of the segment

// what is bound to the subchannels of the push buffer
#define SUBCHANNEL_3D 0
#define SUBCHANNEL_MEMORY_COPY 1
#define SUBCHANNEL_BLIT 2
#define SUBCHANNEL_SURFACES 3                 // from where to where a blit goes
#define SUBCHANNEL_PATTERN 5

#define SET_OBJECT 0                          // which object the subchannel means from now on; for all kinds of objects
#define NV097_NO_OPERATION 0x100
#define NV097_WAIT_FOR_IDLE 0x110
#define NV097_SET_FLIP_READ 0x120
#define NV097_FLIP_INCREMENT_WRITE 0x12c
#define NV097_FLIP_STALL 0x130
#define NV097_SET_CONTEXT_DMA_NOTIFIES 0x180
#define NV097_SET_CONTEXT_DMA_STATE 0x190
#define NV097_SET_CONTEXT_DMA_REPORT 0x1a8
#define NV097_SET_SURFACE_CLIP_HORIZONTAL 0x200
#define NV097_SET_SURFACE_FORMAT 0x208
#define NV097_SET_SURFACE_PITCH 0x20c
#define NV097_SET_SURFACE_COLOR_OFFSET 0x210
#define NV097_SET_SURFACE_ZETA_OFFSET 0x214
#define NV097_SET_COMBINER_ALPHA_ICW 0x260
#define NV097_SET_COMBINER_SPECULAR_FOG_CW0 0x288
#define NV097_SET_CONTROL0 0x290
#define NV097_SET_LIGHT_CONTROL 0x294
#define NV097_SET_COLOR_MATERIAL 0x298
#define NV097_SET_FOG_MODE 0x29c
#define NV097_SET_FOG_GEN_MODE 0x2a0
#define NV097_SET_FOG_ENABLE 0x2a4
#define NV097_SET_FOG_COLOR 0x2a8
#define NV097_SET_WINDOW_CLIP_TYPE 0x2b4
#define NV097_SET_WINDOW_CLIP_HORIZONTAL 0x2c0
#define NV097_SET_WINDOW_CLIP_VERTICAL 0x2e0
#define NV097_SET_CULL_FACE_ENABLE 0x308
#define NV097_SET_DEPTH_TEST_ENABLE 0x30c
#define NV097_SET_LIGHTING_ENABLE 0x314
#define NV097_SET_POINT_PARAMS_ENABLE 0x318
#define NV097_SET_LINE_SMOOTH_ENABLE 0x320
#define NV097_SET_SKIN_MODE 0x328
#define NV097_SET_STENCIL_TEST_ENABLE 0x32c
#define NV097_SET_POLY_OFFSET_POINT_ENABLE 0x330
#define NV097_SET_POLY_OFFSET_LINE_ENABLE 0x334
#define NV097_SET_POLY_OFFSET_FILL_ENABLE 0x338
#define NV097_SET_STENCIL_OP_FAIL 0x370
#define NV097_SET_LINE_WIDTH 0x380
#define NV097_SET_POLYGON_OFFSET_SCALE_FACTOR 0x384
#define NV097_SET_POLYGON_OFFSET_BIAS 0x388
#define NV097_SET_FRONT_POLYGON_MODE 0x38c
#define NV097_SET_CLIP_MIN 0x394
#define NV097_SET_CULL_FACE 0x39c
#define NV097_SET_FRONT_FACE 0x3a0
#define NV097_SET_NORMALIZATION_ENABLE 0x3a4
#define NV097_SET_MATERIAL_EMISSION 0x3a8
#define NV097_SET_MATERIAL_ALPHA 0x3b4
#define NV097_SET_SPECULAR_ENABLE 0x3b8
#define NV097_SET_LIGHT_ENABLE_MASK 0x3bc
#define NV097_SET_TEXGEN_S 0x3c0
#define NV097_SET_TEXTURE_MATRIX_ENABLE 0x420
#define NV097_SET_POINT_SIZE 0x43c
#define NV097_SET_MODEL_VIEW_MATRIX 0x480
#define NV097_SET_INVERSE_MODEL_VIEW_MATRIX 0x580
#define NV097_SET_COMPOSITE_MATRIX 0x680
#define NV097_SET_TEXTURE_MATRIX 0x6c0
#define NV097_SET_TEXGEN_PLANE_S 0x840
#define NV097_SET_FOG_PARAMS 0x9c0
#define NV097_SET_FOG_PLANE 0x9d0
#define NV097_SET_SPECULAR_PARAMS 0x9e0
#define NV097_SET_PROVOKING_VERTEX 0x9fc
#define NV097_SET_SCENE_AMBIENT_COLOR 0xa10
#define NV097_SET_VIEWPORT_OFFSET 0xa20
#define NV097_SET_POINT_PARAMS 0xa30
#define NV097_SET_EYE_POSITION 0xa50
#define NV097_SET_COMBINER_FACTOR0 0xa60
#define NV097_SET_COMBINER_ALPHA_OCW 0xaa0
#define NV097_SET_COMBINER_COLOR_ICW 0xac0
#define NV097_SET_COLOR_KEY_COLOR 0xae0
#define NV097_SET_VIEWPORT_SCALE 0xaf0
#define NV097_SET_TRANSFORM_PROGRAM 0xb00
#define NV097_SET_TRANSFORM_CONSTANT 0xb80
#define NV097_SET_BACK_LIGHT_AMBIENT_COLOR 0xc00
#define NV097_SET_LIGHT_AMBIENT_COLOR 0x1000
#define NV097_SET_LIGHT_LOCAL_RANGE 0x1024
#define NV097_SET_LIGHT_INFINITE_HALF_VECTOR 0x1028
#define NV097_SET_LIGHT_SPOT_FALLOFF 0x1040
#define NV097_SET_LIGHT_LOCAL_POSITION 0x105c
#define NV097_SET_STIPPLE_PATTERN 0x1480
#define NV097_SET_VERTEX4F 0x1518
#define NV097_SET_EDGE_FLAG 0x16bc
#define NV097_SET_VERTEX_DATA_ARRAY_OFFSET 0x1720
#define NV097_SET_VERTEX_DATA_ARRAY_FORMAT 0x1760
#define NV097_SET_BACK_SCENE_AMBIENT_COLOR 0x17a0
#define NV097_SET_BACK_MATERIAL_ALPHA 0x17ac
#define NV097_SET_BACK_MATERIAL_EMISSION 0x17b0
#define NV097_SET_LOGIC_OP_ENABLE 0x17bc
#define NV097_SET_LIGHT_TWO_SIDE_ENABLE 0x17c4
#define NV097_SET_ZPASS_PIXEL_COUNT_ENABLE 0x17cc
#define NV097_SET_SHADER_CLIP_PLANE_MODE 0x17f8
#define NV097_SET_BEGIN_END 0x17fc
#define NV097_ARRAY_ELEMENT16 0x1800
#define NV097_ARRAY_ELEMENT32 0x1808
#define NV097_DRAW_ARRAYS 0x1810
#define NV097_SET_VERTEX_DATA2F_M 0x1880
#define NV097_SET_VERTEX_DATA2S 0x1900
#define NV097_SET_VERTEX_DATA4UB 0x1940
#define NV097_SET_VERTEX_DATA4F_M 0x1a00
#define NV097_SET_TEXTURE_OFFSET 0x1b00
#define NV097_SET_TEXTURE_ADDRESS 0x1b08
#define NV097_SET_TEXTURE_CONTROL0 0x1b0c
#define NV097_SET_TEXTURE_CONTROL1 0x1b10
#define NV097_SET_TEXTURE_FILTER 0x1b14
#define NV097_SET_TEXTURE_IMAGE_RECT 0x1b1c
#define NV097_SET_TEXTURE_PALETTE 0x1b20
#define NV097_SET_TEXTURE_BORDER_COLOR 0x1b24
#define NV097_SET_TEXTURE_SET_BUMP_ENV_MAT 0x1b28
#define NV097_SET_SEMAPHORE_OFFSET 0x1d6c
#define NV097_BACK_END_WRITE_SEMAPHORE_RELEASE 0x1d70
#define NV097_SET_ZMIN_MAX_CONTROL 0x1d78
#define NV097_SET_ANTI_ALIASING_CONTROL 0x1d7c
#define NV097_SET_COMPRESS_ZBUFFER_EN 0x1d80
#define NV097_SET_OCCLUDE_ZSTENCIL_EN 0x1d84
#define NV097_SET_ZSTENCIL_CLEAR_VALUE 0x1d8c
#define NV097_SET_COLOR_CLEAR_VALUE 0x1d90
#define NV097_SET_CLEAR_RECT_HORIZONTAL 0x1d98
#define NV097_SET_SPECULAR_FOG_FACTOR 0x1e20
#define NV097_SET_SPECULAR_PARAMS_BACK 0x1e28
#define NV097_SET_COMBINER_COLOR_OCW 0x1e40
#define NV097_SET_COMBINER_CONTROL 0x1e60
#define NV097_SET_SHADOW_ZSLOPE_THRESHOLD 0x1e68
#define NV097_SET_SHADOW_DEPTH_FUNC 0x1e6c
#define NV097_SET_SHADER_STAGE_PROGRAM 0x1e70
#define NV097_SET_DOT_RGBMAPPING 0x1e74
#define NV097_SET_SHADER_OTHER_STAGE_INPUT 0x1e78
#define NV097_SET_TRANSFORM_EXECUTION_MODE 0x1e94
#define NV097_SET_TRANSFORM_PROGRAM_LOAD 0x1e9c
#define NV097_SET_TRANSFORM_PROGRAM_START 0x1ea0
#define NV097_SET_TRANSFORM_CONSTANT_LOAD 0x1ea4

// values for them
#define NV097_SET_CONTROL0_STENCIL_WRITE 1
#define NV097_SET_CONTROL0_Z_FORMAT_FLOAT 0x1000
#define NV097_SET_CONTROL0_Z_PERSPECTIVE 0x10000              // depth by w
#define NV097_SET_CONTROL0_TEXTURE_PERSPECTIVE 0x100000
#define NV097_SET_CONTROL0_CRYCB_TO_RGB 0x10000000
#define GET_REPORT_PIXEL_COUNT 0x1000000                      // the method behind NV097_SET_ZPASS_PIXEL_COUNT_ENABLE: write a report
#define NV097_SET_FOG_MODE_V_LINEAR 0x2601
#define NV097_SET_FOG_MODE_V_EXP 0x800
#define NV097_SET_FOG_MODE_V_EXP2 0x801
#define NV097_SET_CULL_FACE_V_FRONT 0x404                     // the back is 0x405
#define NV097_SET_STENCIL_OP_V_KEEP 0x1e00
#define NV097_SET_SURFACE_FORMAT_COLOR_LE_X1R5G5B5_Z1R5G5B5 1
#define NV097_SET_SURFACE_FORMAT_COLOR_LE_R5G6B5 3
#define NV097_SET_SURFACE_FORMAT_COLOR_LE_X8R8G8B8_Z8R8G8B8 4
#define NV097_SET_SURFACE_FORMAT_COLOR_LE_A8R8G8B8 8
#define NV097_SET_SURFACE_FORMAT_COLOR_LE_B8 9
#define NV097_SET_SURFACE_FORMAT_COLOR_LE_G8B8 10
#define NV097_SET_SURFACE_FORMAT_ZETA_Z16 0x10
#define NV097_SET_SURFACE_FORMAT_ZETA_Z24S8 0x20
#define NV097_SET_SURFACE_FORMAT_PITCH 0x100                  // stored line by line ..
#define NV097_SET_SURFACE_FORMAT_SWIZZLE 0x200                // .. or swizzled
#define NV097_SET_SURFACE_FORMAT_TWO_SAMPLES 0x1000
#define NV097_SET_SURFACE_FORMAT_FOUR_SAMPLES 0x2000
#define NV097_SET_TEXGEN_EYE_LINEAR 0x2400
#define NV097_SET_TEXGEN_OBJECT_LINEAR 0x2401
#define NV097_SET_TEXGEN_NORMAL_MAP 0x8511
#define NV097_SET_TEXGEN_REFLECTION_MAP 0x8512
#define OCCLUDE_BY_DEPTH 1                                    // NV097_SET_OCCLUDE_ZSTENCIL_EN
#define OCCLUDE_BY_STENCIL 2
#define EXECUTE_FIXED 4                                       // NV097_SET_TRANSFORM_EXECUTION_MODE: the fixed pipeline ..
#define EXECUTE_PROGRAM 6                                     // .. or a program
#define NV097_SET_ANTI_ALIASING_CONTROL_ENABLE 1              // the use of alpha in the next three bits, the mask in the high half

#define OTHER_STAGE_INPUT_BEFORE 0x210000                     // NV097_SET_SHADER_OTHER_STAGE_INPUT: stage 2 may use stage 1, stage 3 stage 2

// the 2-D objects
#define NV039_SET_CONTEXT_DMA_NOTIFIES 0x180
#define NV044_SET_MONOCHROME_COLOR0 0x310
#define NV062_SET_CONTEXT_DMA_IMAGE_SOURCE 0x184
#define NV062_SET_COLOR_FORMAT 0x300
#define NV062_SET_COLOR_FORMAT_LE_Y8 1
#define NV062_SET_COLOR_FORMAT_LE_R5G6B5 4
#define NV062_SET_COLOR_FORMAT_LE_A8R8G8B8 10
#define NV062_SET_OFFSET_SOURCE 0x308
#define NV09F_SET_CONTEXTS 0x184              // seven objects: color key, clip, pattern, operation, two for blending, surfaces
#define NV09F_SET_OPERATION 0x2fc
#define NV09F_SET_OPERATION_SRCCOPY 3
#define NV09F_CONTROL_POINT_IN 0x300

// ---- options of the kernel's AvSendTVEncoderOption, known by what they do here
#define ENCODER_SETTINGS 6                    // asks for cable, region and allowed modes, as MODE_ bits
#define ENCODER_BLANK 9                       // 1 = the screen stays black
#define ENCODER_FLICKER_FILTER 0xb
#define ENCODER_SOFT_FILTER 0xe
#define ENCODER_FIELD 0xf                     // asks which half picture is shown

// `mode_flags` of the driver, and the modes in g_video_modes: the kernel's description of a mode
#define MODE_CABLE 0xff                       // AV_PACK_ number
#define MODE_REGION 0xff00
#define MODE_WIDE 0x10000
#define MODE_HIGH_DEFINITION 0xe0000          // 0x20000: 1280 x 720, 0x40000: 1920 x 1080, 0x80000: 480 lines, progressive
#define MODE_ALWAYS_WIDE 0x60000              // the first two
#define MODE_INTERLACED 0x200000
#define MODE_60_HERTZ 0x400000
#define MODE_50_HERTZ 0x800000
#define MODE_FIELDS 0x1000000                 // the title draws half pictures
#define MODE_PIXEL_CLOCK 0x2000000            // 640 pixels a line with a pixel clock of their own, see s_miniport::set_pixel_clock

// what NV097_SET_BEGIN_END begins; 0 ends it
#define DRAW_TRIANGLES 5

// names under which the chip knows the objects
enum { OBJECT_NOTIFIER = 2, OBJECT_MEMORY, OBJECT_MEMORY_WRITE, OBJECT_MEMORY_READ, OBJECT_PUSH_BUFFER, OBJECT_COPY_NOTIFIER, OBJECT_FENCE,
	OBJECT_COLOR, OBJECT_DEPTH, OBJECT_COPY_TARGET, OBJECT_REPORTS, OBJECT_3D, OBJECT_MEMORY_COPY, OBJECT_BLIT = 16, OBJECT_SURFACES,
	OBJECT_PATTERN, OBJECT_COLOR_KEY, OBJECT_OPERATION, OBJECT_BLEND, OBJECT_BLEND_4, OBJECT_CLIP = 24, OBJECT_NULL };

// ---- the globals that the title uses as well. They stay data_ with their address, because the title's link gives them its own names
// (tools/gamelink.py); in the sources they have these
#define g_device data_404fe0                  // the device, of which there is one
#define g_current_device data_407488          // points to it, or null before it was made
#define g_segment_size data_408648            // bytes of a segment of the push buffer
#define g_changes data_407490                 // CHANGED_ bits: what has to be sent before the next draw
#define g_stage_states data_404dd0            // by stage and TS_ number
#define g_render_states data_407498           // by RS_ number
#define g_shader_constants data_407738        // a copy of the vertex shader constants

extern "C" s_device g_device;
extern "C" s_device *g_current_device;
extern "C" dword g_segment_size;
extern dword g_push_buffer_size;                        // bytes
extern "C" dword g_changes;
extern "C" dword g_stage_states[4][TS_COUNT];
extern dword g_texture_coordinate_indices[4][32];       // TS_COORDINATES of each stage, seen as an array of its own
extern dword g_device_created;                          // 1 = there is a device
extern const byte g_format_properties[];     // PROPERTY_ bits, by FORMAT_ number
extern const dword g_detail_biases[];                   // floats: `detail_bias` of the device for each multisampling
extern const dword g_changes_of_stage_states[];         // CHANGED_ bits, by TS_ number
extern byte g_texture_vertex_elements[];                // which set of coordinates each stage reads: ELEMENT_ numbers
extern s_resource *g_stage_textures[4];                 // the textures that are set, `textures` of the device

// declared with C linkage, because the game writes them too: so the compiler moves no load over a store to them
extern "C" dword g_render_states[167];

// the library's public functions (C names; the game calls them)
extern "C"
{
	HRESULT __stdcall Direct3D_CreateDevice(dword adapter, dword type, void *window, dword flags, const s_parameters *parameters, s_device **result);
	void __stdcall D3DDevice_SetRenderState_EdgeAntiAlias(dword value);
	void __stdcall D3DDevice_SetRenderState_ShadowFunc(dword value);
	void __stdcall D3DDevice_SetRenderState_FogColor(dword value);
	void __stdcall D3DDevice_SetRenderState_CullMode(dword value);
	void __stdcall D3DDevice_SetRenderState_FrontFace(dword value);
	void __stdcall D3DDevice_SetRenderState_NormalizeNormals(dword value);
	void __stdcall D3DDevice_SetRenderState_ZEnable(dword value);
	void __stdcall D3DDevice_SetRenderState_StencilEnable(dword value);
	void __stdcall D3DDevice_SetRenderState_StencilFail(dword value);
	void __stdcall D3DDevice_SetRenderState_TextureFactor(dword value);
	void __stdcall D3DDevice_SetRenderState_LineWidth(dword value);
	void __stdcall D3DDevice_SetRenderState_Dxt1NoiseEnable(dword value);
	void __stdcall D3DDevice_SetRenderState_YuvEnable(dword value);
	void __stdcall D3DDevice_SetRenderState_OcclusionCullEnable(dword value);
	void __stdcall D3DDevice_SetRenderState_StencilCullEnable(dword value);
	void __stdcall D3DDevice_SetRenderState_RopZCmpAlwaysRead(dword value);
	void __stdcall D3DDevice_SetRenderState_RopZRead(dword value);
	void __stdcall D3DDevice_SetRenderState_DoNotCullUncompressed(dword value);
	void __stdcall D3DDevice_SetRenderState_ZBias(dword value);
	void __stdcall D3DDevice_SetRenderState_MultiSampleMode(dword value);
	void __stdcall D3DDevice_SetRenderState_MultiSampleRenderTargetMode(dword value);
	void __stdcall D3DDevice_SetRenderState_MultiSampleAntiAlias(dword value);
	void __stdcall D3DDevice_SetRenderState_MultiSampleMask(dword value);
	void __stdcall D3DDevice_SetRenderState_SampleAlpha(dword value);
	void __stdcall D3DDevice_SetRenderState_LogicOp(dword value);
	void __stdcall D3DDevice_SetRenderState_FillMode(dword value);
	void __stdcall D3DDevice_SetRenderState_BackFillMode(dword value);
	void __stdcall D3DDevice_SetRenderState_TwoSidedLighting(dword value);
	void __stdcall D3DDevice_SetRenderState_VertexBlend(dword value);
	void __fastcall D3DDevice_SetRenderState_Simple(dword method, dword value);
	void __stdcall D3DDevice_SetTextureStageState_TexCoordIndex(dword stage, dword value);
	void __stdcall D3DDevice_SetTextureStageState_BumpEnv(dword stage, dword type, dword value);
	void __stdcall D3DDevice_SetTextureStageState_BorderColor(dword stage, dword value);
	void __stdcall D3DDevice_SetTextureStageState_ColorKeyColor(dword stage, dword value);
	void __stdcall D3DDevice_LoadVertexShaderProgram(const dword *code, dword address);
	void __stdcall D3DDevice_SelectVertexShaderDirect(const s_shader::s_slot *slots, dword address);
	void __stdcall D3DDevice_SetShaderConstantMode(dword mode);
	void __fastcall D3DDevice_SetVertexShaderConstant1_3f71d0(dword index, const float *value);
	void __fastcall D3DDevice_SetVertexShaderConstant1_3f7230(dword index, const float *value);
	void __fastcall D3DDevice_SetVertexShaderConstant4_3f7280(dword index, const float *matrix);
	void __fastcall D3DDevice_SetVertexShaderConstants_3f7330(dword index, const void *values, dword count);
	HRESULT __stdcall D3DDevice_Reset(const s_parameters *parameters);
	void __stdcall D3DDevice_SetRenderTarget(s_surface *target, s_surface *depth);
	void __stdcall D3DDevice_SetRenderTargetFast(s_surface *target, s_surface *depth, dword flags);
	void __stdcall D3DDevice_SetViewport(void *data);
	void __stdcall D3DDevice_SetTexture(dword stage, s_surface *texture);
	void __stdcall D3DDevice_SetPalette(dword stage, s_resource *palette);
	HRESULT __stdcall D3DDevice_EndVisibilityTest(dword index);
	HRESULT __stdcall D3DDevice_GetVisibilityTestResult(dword index, dword *pixels, dword *time);
	void __stdcall D3DDevice_SetScissors(dword count, dword exclusive, const s_rectangle *rectangles);
	HRESULT __stdcall D3DDevice_PersistDisplay();
	void __stdcall D3DDevice_SetSoftDisplayFilter(dword enable);
	void __stdcall D3DDevice_SetStipple(const dword *pattern);
	dword __stdcall D3DDevice_Swap(dword flags);
	void __stdcall D3DDevice_SetBackBufferScale(float scale_x, float scale_y);
	void __stdcall D3DDevice_Clear(dword count, const s_rectangle *rectangles, dword flags, dword color, float z, dword stencil);
	void __stdcall D3DDevice_SetPixelShader(s_pixel_shader *shader);
	push_dword *__stdcall D3DDevice_MakeSpace();
	push_dword *__stdcall D3DDevice_BeginPush(dword count);
	void __stdcall D3DDevice_DrawVertices(dword type, dword start, dword count);
	void __stdcall D3DDevice_DrawIndexedVertices(dword type, dword count, const word *indices);
	void __stdcall D3DDevice_SetVertexData2f(dword index, dword a, dword b);
	void __stdcall D3DDevice_SetVertexData4f(int index, dword a, dword b, dword c, dword d);
	void __stdcall D3DDevice_SetVertexData2s(dword index, short a, short b);
	void __stdcall D3DDevice_SetVertexData4ub(dword index, byte a, byte b, byte c, byte d);
	void __stdcall D3DDevice_SetVertexDataColor(dword index, dword color);
	void __stdcall D3DDevice_Begin(dword type);
	void __stdcall D3DDevice_End();
	dword __stdcall D3DResource_Release(s_resource *resource);
	dword __fastcall D3DResource_IsBusy(s_resource *resource);
}

int __stdcall d3d_float_to_int(float value);
push_dword *__stdcall d3d_make_space(dword wanted, dword size);
void __stdcall d3d_kick(s_device *device);
dword __stdcall d3d_set_fence(dword flags);
void __stdcall d3d_wait_for_fence(dword time, dword flags);
void __stdcall d3d_flush_write_buffer();
int __stdcall d3d_float_to_int(float value);

push_dword *__stdcall d3d_push_viewport(s_device *device, push_dword *push);
push_dword *__stdcall d3d_push_control(push_dword *push, s_device *device);
void __stdcall d3d_send_antialiasing(s_device *device);
void __stdcall d3d_send_depth_bits();
void __stdcall d3d_update_scale(s_device *device, void *viewport);
void __stdcall d3d_update_projection();
void __stdcall d3d_load_pass_through_program(s_device *device);

// a method and its values
__forceinline void push_1(push_dword *push, dword method, dword a)
{
	push[0] = method;
	push[1] = a;
}

__forceinline void push_2(push_dword *push, dword method, dword a, dword b)
{
	push[0] = method;
	push[1] = a;
	push[2] = b;
}

__forceinline void push_3(push_dword *push, dword method, dword a, dword b, dword c)
{
	push[0] = method;
	push[1] = a;
	push[2] = b;
	push[3] = c;
}

__forceinline void push_4(push_dword *push, dword method, dword a, dword b, dword c, dword d)
{
	push[0] = method;
	push[1] = a;
	push[2] = b;
	push[3] = c;
	push[4] = d;
}

// a method that waits: before and behind it nothing is under way in the chip; returns the next free place
__forceinline push_dword *push_and_wait(push_dword *push, dword method, dword a)
{
	push[0] = METHOD(1, NV097_NO_OPERATION);
	push[1] = 0;
	push[2] = method;
	push[3] = a;
	push[4] = METHOD(1, NV097_NO_OPERATION);
	push[5] = 0;
	push[6] = METHOD(1, NV097_WAIT_FOR_IDLE);
	push[7] = 0;
	return push + 8;
}

__forceinline void push_vector(push_dword *push, dword method, const float *v)
{
	((dword *)push)[0] = method;
	((float *)push)[1] = v[0];
	((float *)push)[2] = v[1];
	((float *)push)[3] = v[2];
	((float *)push)[4] = v[3];
}

__forceinline void push_color(push_dword *push, dword method, float x, float y, float z, float w)
{
	((dword *)push)[0] = method;
	((float *)push)[1] = x;
	((float *)push)[2] = y;
	((float *)push)[3] = z;
	((float *)push)[4] = w;
}

// the bits of a float as a number, and back
__forceinline dword as_dword(float value) { return *(dword *)&value; }
__forceinline float as_float(dword value) { return *(float *)&value; }

dword __stdcall d3d_surface_pitch(s_surface *surface);
void __stdcall d3d_select_shader(dword handle, dword address);
void __stdcall d3d_set_matrix(dword index, const float *matrix);
void __stdcall d3d_wait_for_resource(s_resource *resource);
void __stdcall d3d_push_matrix(push_dword *push, dword method, const dword (*matrix)[4]);
void __stdcall d3d_destroy_resource(s_resource *resource);
void __stdcall d3d_release_internal(s_resource *resource);
dword __stdcall d3d_add_reference(s_resource *resource);
void __stdcall d3d_free_buffers(s_device *device);
HRESULT __stdcall d3d_create_buffers(const s_parameters *parameters, s_device *device);
dword __stdcall d3d_target_format(s_surface *target, s_surface *depth);
void __stdcall d3d_depth_scale(float *scale, s_surface *depth);
void __stdcall d3d_multiply_matrices(float *result, const float *a, const float *b);

extern s_stream_source g_stream_sources[16];
extern s_shader g_format_shader;         // the shader of the current vertex format
extern s_shader g_direct_shader;
extern "C" dword g_shader_constants[192][4];
extern const float g_identity_matrix[16];  
extern const s_viewport g_whole_viewport;

// the texture of a surface, or null
__forceinline s_resource *parent_of(const s_resource *resource)
{
	return (resource->common & RESOURCE_TYPE) == TYPE_SURFACE ? ((const s_surface *)resource)->parent : 0;
}

// one more reference of the title; the first one of a surface holds its texture too. Returns their number
__forceinline dword add_reference(s_resource *resource)
{
	if (!(resource->common & RESOURCE_REFERENCES))
	{
		s_resource *parent = parent_of(resource);
		if (parent != 0)
			d3d_add_reference(parent);
	}
	return ++resource->common & RESOURCE_REFERENCES;
}

// the opposite; destroys the resource if the device does not use it either
__forceinline dword release_reference(s_resource *resource)
{
	if ((resource->common & RESOURCE_REFERENCES) == 1)
	{
		s_resource *parent = parent_of(resource);
		if (parent != 0)
			D3DResource_Release(parent);
		if (!(resource->common & RESOURCE_USES))
		{
			d3d_destroy_resource(resource);
			return 0;
		}
	}
	return --resource->common & RESOURCE_REFERENCES;
}

extern "C" void *__stdcall XMemAllocDefault(dword size, dword attributes);
extern "C" void __stdcall XMemFreeDefault(void *block, dword attributes);
void __stdcall function_0122c0(void *block, dword attributes);
dword __stdcall d3d_linear_format(dword format);
dword __stdcall d3d_resource_type(const s_surface *resource);
dword __stdcall d3d_tile_pitch(dword format, dword width);
dword __stdcall d3d_make_format(dword width, dword height, dword depth, dword levels, dword format, dword pitch, dword cube, dword volume,
	dword *out_format, dword *out_size);
void __stdcall d3d_set_tile(dword index, const s_tile *tile);

// takes a tile away, in the chip and in the device
__forceinline void forget_tile(dword index)
{
	s_device *device = g_current_device;
	device->miniport.free_tile(index, device->tiles[index].depth_offset);
	memset(&device->tiles[index], 0, sizeof(s_tile));
}

// the device's own references, RESOURCE_USES
__forceinline void add_internal_reference(s_resource *resource)
{
	if (!(resource->common & RESOURCE_USES))
	{
		s_resource *parent = parent_of(resource);
		if (parent != 0)
			parent->common += RESOURCE_USE;
	}
	resource->common += RESOURCE_USE;
}

__forceinline void release_internal_reference(s_resource *resource)
{
	resource->common -= RESOURCE_USE;
	if (!(resource->common & RESOURCE_HELD))
		d3d_destroy_resource(resource);
}

// notes that the resource is in use until the next fence
__forceinline void touch(s_device *device, s_surface *surface)
{
	s_resource *resource = surface;
	if (surface->parent != 0)
		resource = surface->parent;
	resource->lock = device->time;
}

// room for PUSH_ROOM dwords; returns the next free place. The caller writes there and then moves `put`
__forceinline push_dword *begin_push(s_device *device)
{
	push_dword *put = device->put;
	if (put >= device->limit)
		put = d3d_make_space(g_segment_size >> 1, g_segment_size);
	return put;
}

// the same for `count` dwords in one piece
__forceinline push_dword *reserve_push(dword count)
{
	s_device *device = g_current_device;
	push_dword *push = device->put;
	if (push + count < device->limit + PUSH_ROOM)
		return push;
	dword size = g_segment_size;
	dword wanted = g_segment_size >> 1;
	dword bytes = count * 4 + (PUSH_ROOM + 1) * 4;
	if (bytes > wanted)
		wanted = bytes;
	if (bytes > size)
		size = bytes;
	return d3d_make_space(wanted, size);
}

extern void (__stdcall *const g_render_state_functions[])(dword);      // of the render states from FIRST_FUNCTION_STATE on
extern const dword g_changes_of_render_states[];     // CHANGED_ bits of the states from FIRST_MARKED_STATE on
extern const dword g_render_state_methods[];     // the method of each state before that

// sets any render state: sends it, marks it, or calls its function
__forceinline void set_render_state(int state, dword value)
{
	if (state < FIRST_MARKED_STATE)
	{
		D3DDevice_SetRenderState_Simple(g_render_state_methods[state], value);
		g_render_states[state] = value;
	}
	else if (state < FIRST_FUNCTION_STATE)
	{
		g_changes |= g_changes_of_render_states[state - FIRST_MARKED_STATE];
		g_render_states[state] = value;
	}
	else
		g_render_state_functions[state - FIRST_FUNCTION_STATE](value);
}

// a method with two floats; returns the next free place
__forceinline push_dword *push_two(push_dword *push, dword method, float a, float b)
{
	((dword *)push)[0] = method;
	((float *)push)[1] = a;
	((float *)push)[2] = b;
	return push + 3;
}
