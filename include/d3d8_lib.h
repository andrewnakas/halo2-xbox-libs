// The graphics library: Direct3D 8 for the console, with the driver of the graphics chip (NV2A) in it. This header is for all of its files,
// include/d3d8_miniport.h for the driver alone. docs/files/d3d8.txt says what is in which file.
//
// How it works. The processor writes commands into the push buffer, a ring in memory; the chip reads them there on its own. A command is a
// header with a method (what to do) and a count, and then as many values: METHOD(2, NV097_SET_CLIP_MIN), near, far. `put` in the device is
// the next free place; begin_push checks for room and returns the write position. The function writes and updates `put`. d3d_kick tells the chip
// how far it may read. While recording, space is not guaranteed and the chip sees only the position saved before recording.
//
// Words:
//   the title      the game, which calls the library
//   header         of a command: the dword in front of its values; of a resource: the record that says where its memory is and what it holds
//                  (s_resource)
//   fence          a command that writes a number to memory. The numbers are odd and grow by 2: device->time is the number of the next fence,
//                  *gpu_time the last one that the chip has written. Variables for such a number are called time. A resource or its parent keeps
//                  the fence after its last use in `lock`: when the chip has written that number, it is done with that use. No fence has the number 0:
//                  0 in `lock` means that no use is noted. The device may still hold the resource then (k_resource_uses).
//   segment        a part of the push buffer; a new one begins with a fence, which is also in a list of its own. If it begins in the middle of a
//                  primitive, the fence waits until the primitive ends.
//   changes        a render state is either sent at once, or marked (k_changed_ bits in g_changes) and sent before the next draw; a few, such as the
//                  interval, are only read by the library, at a swap
//   software       NO_OPERATION with a value that is not 0 stops the chip and makes it interrupt the processor, which then does what the value
//   command        says (k_command_ numbers, s_miniport::run_command)
//   swizzled       the pixels of a texture are stored in an order that keeps neighbors close together in memory: the bits of column and row take
//                  turns in the place of a pixel. The sizes are powers of two. The opposite is linear: line by line. The title stores them so;
//                  the library only tells the chip, by the number of the format.
//   texture stage  one of the chip's four units for textures: a texture with its filters, a source of coordinates, and one step of the combiners
//   combiners      the part of the chip that calculates the color of a pixel from textures and vertex colors. A pixel shader of the title is a
//                  program for them; without one the library makes the program from the texture stage states.
//   fixed          what the chip does with vertices when no vertex program is chosen: matrices, lights, fog
//   pipeline
//   object         a record in the chip's own memory (instance memory) that says which memory a command may use, or what kind of work it asks for.
//                  The push buffer names an object by a small number, its handle.
//   channel        one user of the chip, with a push buffer and a state of its own; the library uses only channel 0. A channel has eight
//                  subchannels, each of which sends its commands to one object.
//   retrace        the moment at which the display goes back to the top. A late picture can be shown without waiting for it
//   pitch          the bytes from the start of one line of pixels to the start of the next, or of one line of blocks in a compressed format
//   tile           a piece of memory that the chip reads and writes faster, because it knows the pitch
//
// Words of drawing in three dimensions, for a reader who has not done it before:
//   primitive      what one command draws: triangles, lines or points (k_draw_)
//   w              the fourth coordinate of a point. The chip divides the other three by it. After an ordinary projection it is the distance from the
//                  viewer: that is why distant things are small. A projection that leaves w alone (k_device_affine) does not have this effect.
//   viewport       the rectangle of the target into which the picture goes. Up to eight scissor rectangles say where to draw or where to leave gaps.
//   level          a texture can have several sizes. Each level halves each dimension down to one pixel. A linear texture has one level.
//                  "mip" in a name means these levels.
//   filter         how the chip makes one color from the pixels of a texture: the nearest one (point), a mean of those around (linear), or a mean of
//                  more of them in the direction in which the surface leans away from the viewer (anisotropic)
//   alpha          the fourth value of a color, after red, green and blue: mostly how much of what lies behind is covered
//   ambient,       what a material does with light. Ambient is light from everywhere, diffuse the light of a lamp that goes back to all sides,
//   diffuse,       specular the bright spot of a lamp on something smooth. Emissive is the material's own glow.
//   specular
//   stencil        eight bits for each pixel, stored beside its depth, that drawing can change and test: a mask that the title draws itself
//   bump mapping   a texture whose values are not colors: they move the place at which the next stage reads its own texture
//   samples        several values that the target has for one pixel of the picture. A filter makes one color out of them, and edges become smooth
//                  (antialiasing, k_multisample_).
//
// A member named unknown_ with its offset is not used in this library; one named field_ is used, but what it is for is not known.
//
// Where names come from: functions named D3D.. and Direct3D_.. have their public names. The methods NV097_ and the like, and the registers in
// d3d8_miniport.h, have the names of public documents on the chip: nouveau and envytools, and the register lists of xemu and nxdk. What is not in
// them has a number or a name that says what the code does with it.
//
// The library was built with link-time code generation. The order of the declarations in this header is part of the result: it decides in which
// order the linker looks at the functions, and so which registers they get. New declarations of functions must not be put in between.
#pragma once
#include "xl.h"
#include "win32_values.h"
#include "title_memory.h"
#include <string.h>
#include "layout_checks.h"
#include "short_addresses.h"

#define ASSEMBLY __declspec(naked)    // in front of functions that are hand-written assembly in the executable too

typedef volatile dword push_dword;   // writes to the push buffer keep their order

// ---- errors, besides those in win32_values.h
#define k_error_not_found 0x88760866            // D3DERR_NOTFOUND
#define k_error_test_not_finished 0x88760828    // the chip has not written the result of a visibility test yet

// ---- memory: attributes for XMemAllocDefault and XMemFreeDefault (see title_memory.h): from the heap or physical, protection, alignment;
// 0x80 in the third byte stands for this library
#define k_header_memory 0x64800000              // headers and lists, cleared
#define k_header_memory_freed 0x24800000
#define k_push_buffer_memory 0xbc800000
#define k_buffer_memory 0xbe800000              // back buffers and depth buffer
#define k_texture_memory 0xb7800000
#define k_palette_memory 0xb6800000
#define k_notifier_memory 0xac800000
#define k_film_memory 0xae800000
#define k_report_memory 0xa1800000
#define k_physical_memory_freed 0xa1800000      // for all of the physical ones

#define k_physical_bits 0xfffffff               // the bits of an address that the chip wants
#define k_cached_address 0x80000000             // physical memory as the processor sees it
#define k_uncached_address 0xf0000000           // the same without its cache, for writing
#define k_highest_address 0x7ffffff             // the last byte of 128 MB, the most memory that there can be
#define k_gamma_entries 256
#define k_gamma_bytes 0x300                     // how bright the display shows each value: k_gamma_entries for red, for green, for blue
#define k_pitch_unit 64                         // the pitch of a linear surface is a multiple of this, and its header counts in it
#define ROUND_TO_PITCH(bytes) ((bytes) + (k_pitch_unit - 1) & ~(k_pitch_unit - 1))
#define k_most_colors_log 8                     // the largest palette has 1 << 8 colors
#define k_palette_size_shift 30                 // the size of a palette in its `common`: 0 to 3 for 256, 128, 64 or 32 colors
#define k_stage_count 4                         // texture stages
#define k_stream_count 16                       // streams of vertices
#define k_vertex_input_count 16                 // values of a vertex that the chip takes, see e_element
#define k_vertex_instruction_count 136          // the chip has room for vertex programs of so many instructions, four dwords each ..
#define k_vertex_constant_count 192             // .. and for so many constants, four floats each
#define k_recent_fences 64                      // fences that the device remembers

// `flags` of the functions that lock a resource, which give the title its address
#define k_lock_no_wait 0x20                     // do not wait: the title knows that the chip is done with it
#define k_lock_uncached 0x40                    // give the k_uncached_address

// ---- resources: `common`
#define k_resource_references 0xffff            // the title's references
#define k_resource_type 0x70000
#define k_type_vertex_buffer 0
#define k_type_index_buffer 0x10000
#define k_type_push_buffer 0x20000              // commands that were recorded
#define k_type_palette 0x30000
#define k_type_texture 0x40000
#define k_type_surface 0x50000
#define k_type_patches 0x60000                  // changes for a recorded push buffer
#define k_resource_uses 0x780000                // the device's own references ..
#define k_resource_use 0x80000                  // .. and one of them
#define k_resource_held (k_resource_uses | k_resource_references)
#define k_resource_allocated 0x1000000          // on all headers for which this library has taken memory, and on its own buffers
#define k_resource_own_picture 0x80000000       // a surface with its picture right after it; of a push buffer: its memory is not freed

// the public numbers of the kinds (D3DRTYPE_); those from 8 on exist only on the console
enum e_rtype { _rtype_surface = 1, _rtype_volume, _rtype_texture, _rtype_volume_texture, _rtype_cube_texture, _rtype_vertex_buffer,
	_rtype_index_buffer, _rtype_push_buffer, _rtype_palette, _rtype_patches };

struct s_resource            // every resource starts with these three
{
	dword common;            // k_resource_ bits with a k_type_ code. Palettes also carry their size at k_palette_size_shift
	dword data;              // physical address of its memory; only of a recorded push buffer the address for the processor. In a header that was
	                         // loaded from a file it is a distance, until D3DResource_Register makes an address of it
	dword lock;              // the number of the fence after its last use, 0 = no use is noted
};
CHECK_SIZE(s_resource, 0xc);

// `format` of a surface, in the chip's form (NV097_SET_TEXTURE_FORMAT)
#define k_header_object_a 1                     // the memory object of NV097_SET_CONTEXT_DMA_A: ordinary memory
#define k_header_cube 4
#define k_header_no_border 8                    // the color outside comes from the texture stage state, not from the texture
#define k_header_dimensions 0xf0                // 2 or 3
#define k_header_format 0xff00                  // k_format_ number
#define k_header_levels 0xf0000                 // then the logarithms of width, height and depth, four bits each
#define k_header_below_log_width 0xfffff        // all in front of these three
#define k_header_log_width 0xf00000
#define k_header_log_height 0xf000000

// the logarithms of width, height and depth out of `format`
#define LOG_WIDTH(format) ((format) >> 20 & 0xf)
#define LOG_HEIGHT(format) ((format) >> 24 & 0xf)
#define LOG_DEPTH(format) ((format) >> 28)

// `size` of a linear surface: width - 1 and height - 1, 12 bits each, and pitch / k_pitch_unit - 1
#define LINEAR_WIDTH(size) (((size) & 0xfff) + 1)
#define LINEAR_HEIGHT(size) (((size) >> 12 & 0xfff) + 1)
#define LINEAR_PITCH(size) ((((size) >> 24) + 1) * k_pitch_unit)

struct s_surface : s_resource    // textures and surfaces
{
	dword format;            // k_header_ bits
	dword size;              // 0 for swizzled and compressed ones, else for LINEAR_WIDTH and the two after it
	s_resource *parent;      // the texture that a surface belongs to, or null. The header of a texture ends in front of it

	__forceinline dword width() const { return size == 0 ? 1 << LOG_WIDTH(format) : LINEAR_WIDTH(size); }
	__forceinline dword height() const { return size == 0 ? 1 << LOG_HEIGHT(format) : LINEAR_HEIGHT(size); }
	__forceinline dword format_code() const { return (format & k_header_format) >> 8; }
};
CHECK_SIZE(s_surface, 0x18);

// Stands under `default:` of a switch whose value is always one of its cases: the compiler then makes no code for other values.
#define NOT_REACHED __assume(0)

// Returns the larger of two numbers without a sign; each argument is evaluated once.
__forceinline dword larger(dword a, dword b) { return a > b ? a : b; }

// Gives the number of a surface's format. A macro, so that the compiler reads it from memory at each use.
#define FORMAT_CODE(surface) (((surface)->format & k_header_format) >> 8)

// formats: the chip's numbers. Those with linear_ are stored line by line, the DXT formats in compressed blocks of 4 x 4 pixels, all others swizzled.
#define k_format_a1r5g5b5 0x02
#define k_format_x1r5g5b5 0x03
#define k_format_r5g6b5 0x05
#define k_format_a8r8g8b8 0x06
#define k_format_x8r8g8b8 0x07
#define k_format_dxt1 0x0c
#define k_format_dxt3 0x0e
#define k_format_dxt5 0x0f
#define k_format_linear_a1r5g5b5 0x10
#define k_format_linear_r5g6b5 0x11
#define k_format_linear_a8r8g8b8 0x12
#define k_format_linear_l8 0x13
#define k_format_linear_g8b8 0x17
#define k_format_linear_x1r5g5b5 0x1c
#define k_format_linear_x8r8g8b8 0x1e
#define k_format_d24s8 0x2a                     // depth, 24 bits, and stencil
#define k_format_f24s8 0x2b                     // the same, the depth being a float
#define k_format_d16 0x2c
#define k_format_f16 0x2d
#define k_format_linear_d24s8 0x2e
#define k_format_linear_f24s8 0x2f
#define k_format_linear_d16 0x30
#define k_format_linear_f16 0x31
#define k_format_count 0x42

// Returns true for the formats that store blocks of 4 x 4 pixels.
__forceinline bool is_compressed(int format)
{
	bool compressed = false;
	switch (format)
	{
	case k_format_dxt1:
	case k_format_dxt3:
	case k_format_dxt5:
		compressed = true;
	}
	return compressed;
}

// g_format_properties
#define k_property_swizzled 1
#define k_property_linear 2
#define k_property_bits 0x3c                    // the bits of a pixel, as a number
#define k_property_depth 0x40                   // can be a depth buffer
#define k_property_target 0x80                  // can be a render target

// the largest values of a depth buffer
#define k_highest_d16 65535.0f
#define k_highest_d24 16777215.0f
#define k_highest_f16 511.9375f
#define k_highest_f24 1e30f

struct s_fence { dword time; push_dword *push; };     // its number, and its place in the push buffer
CHECK_SIZE(s_fence, 0x8);

struct s_shader              // a vertex shader; its handle is the address + 1
{
	// stream and byte offset for each input. Format holds the type in the low four bits and the component count above
	struct s_slot { dword stream, offset, format, unknown_c; };      // nothing uses unknown_c

	dword unknown_0;         // nothing uses it
	dword flags;             // k_shader_ bits
	dword unknown_8;         // nothing uses it
	dword program_size;      // dwords
	dword coordinate_counts; // of the four sets of texture coordinates, 8 bits each
	s_slot slots[k_vertex_input_count]; // each direct slot names a stream even if the input is unused
	dword program[1];        // push buffer commands for constants and program. d3d_remember_shader stops at a zero command
};
CHECK_SIZE(s_shader, 0x118);

#define k_shader_writes_constants 1
#define k_shader_transformed 2                  // the vertices are in screen coordinates already
#define k_shader_program 0x10                   // a vertex program, not the fixed pipeline
#define k_shader_diffuse 0x400                  // the vertices have these colors
#define k_shader_specular 0x800
#define k_shader_back_diffuse 0x1000
#define k_shader_back_specular 0x2000

#define SLOT_FLOATS(count) ((count) << 4 | 2)
#define k_slot_color 0x40                       // four bytes
#define k_slot_nothing 2                        // no floats

// vertex format codes (the public D3DFVF_ numbers)
#define k_vertex_position 0xe
#define k_vertex_plain 2                        // x, y, z
#define k_vertex_transformed 4                  // position with 1 / w, in pixels
#define k_vertex_one_weight 6                   // from here on in steps of 2: one more blending weight each
#define k_vertex_normal 0x10
#define k_vertex_diffuse 0x40
#define k_vertex_specular 0x80

struct s_stream { s_resource *buffer; dword stride, offset; };         // direct input. Stride and offset are bytes
CHECK_SIZE(s_stream, 0xc);

struct s_stream_source { dword stride, offset; s_resource *buffer; };  // usual input. Stride and offset are bytes
CHECK_SIZE(s_stream_source, 0xc);

struct s_parameters          // how the device is to be set up; the public D3DPRESENT_PARAMETERS
{
	dword width, height, format; // display size in pixels and a k_format_ code
	dword back_buffer_count; // 0 counts as 1. There is room for two, but more are not refused
	dword multisample;       // k_multisample_ bits. Zero selects k_multisample_none
	dword swap_effect;       // k_swap_effect_copy always copies. Other values allow a flip
	dword window, windowed;  // not used here
	dword has_depth, depth_format; // request a depth buffer in this k_format_ format when the library allocates the buffers
	dword flags;             // k_show_ bits
	dword refresh;           // retraces per second. Only 50 and 60 override the console's choice
	dword interval;          // k_interval_ bits. The default waits one retrace
	const s_surface *buffers[3];    // back, front, then optional third surface. If the first is null the library allocates all buffers
	                                // Otherwise it copies back_buffer_count + 1 headers, counting zero back buffers as one
	const s_surface *depth;      // its own depth buffer, counts only together with `buffers`; null = there is none
};
CHECK_SIZE(s_parameters, 0x44);

#define k_swap_effect_copy 3

// `multisample`
#define k_multisample_none 0x11
#define MULTISAMPLE_X(samples) ((samples) >> 4 & 0xf)      // samples side by side ..
#define MULTISAMPLE_Y(samples) ((samples) & 0xf)           // .. and one above the other
#define k_multisample_quincunx 0x100            // the filter that makes one pixel out of the samples; without these two k_filter_linear
#define k_multisample_gaussian 0x200
#define k_multisample_by_chip 0x1000            // multisampling: the chip writes several samples; without it supersampling
#define k_multisample_scaled 0x2000             // the back buffer is larger than the picture, so every swap is a copy
#define k_multisample_format 0xf0000            // another format for the back buffer than for the picture: 0, or one of these
#define k_multisample_format_x1r5g5b5 0x10000
#define k_multisample_format_r5g6b5 0x20000
#define k_multisample_format_x8r8g8b8 0x30000
#define k_multisample_format_a8r8g8b8 0x40000

// how the target's samples are arranged: values of _rs_multisample_mode and _rs_target_multisample_mode
#define k_samples_one 0
#define k_samples_two 1
#define k_samples_four 2

// `flags`
#define k_show_wide 0x10
#define k_show_interlaced 0x20
#define k_show_progressive 0x40
#define k_show_fields 0x80                      // each half picture is a picture of its own
#define k_show_pixel_clock 0x100                // asks for a mode with k_mode_pixel_clock
#define k_show_emulate_refresh 0x200            // show with the other one of 50 and 60 hertz, if allowed, and count the wanted rate with the timer

// `interval`
#define k_interval_default 0
#define k_interval_one 1
#define k_interval_two 2
#define k_interval_three 4                      // these are bits; the chip gets the number itself, see flip_command
#define k_interval_at_once 0x80000000           // do not wait for the retrace if the picture is late; without one of the others, never wait

// bits of D3DDevice_Swap
#define k_swap_draw 1                           // draw the back buffer into the front buffer
#define k_swap_target 2                         // only make the front buffer the target; the title draws itself
#define k_swap_finish 4

struct s_setting { int number; dword value; };      // a render state or a texture stage state
CHECK_SIZE(s_setting, 0x8);

#define k_light_count 8                         // of the lights that can be on at once
#define k_matrix_count 10                       // of the matrices that the title sets, see k_matrix_view

struct s_viewport { dword x, y, width, height; float near_z, far_z; }; // title pixels and depth fractions before scaling
CHECK_SIZE(s_viewport, 0x18);

struct s_channel            // the user registers of the push buffer channel
{
	byte unknown_0[0x40];    // other registers
	volatile dword put;      // physical byte address just past the commands offered to the chip
	volatile dword get;      // physical byte address where the chip is reading
};
CHECK_SIZE(s_channel, 0x48);

struct s_registers          // the graphics chip; the driver reaches the other registers with REGISTER (d3d8_miniport.h)
{
	dword dwords[0x3240 / 4];
	volatile dword queue_put;                 // NV_PFIFO_CACHE1_DMA_PUT
	volatile dword queue_get;                 // NV_PFIFO_CACHE1_DMA_GET
	byte registers_from_fifo_reference[0x100410 - 0x3248];  // NV_PFIFO_CACHE1_REF through the bytes before NV_PFB_WBC
	volatile dword write_buffer;              // NV_PFB_WBC
	byte registers_before_graphics_status[0x400700 - 0x100414];  // includes NV_PGRAPH_INTR and the context switches
	volatile dword graphics_status;           // NV_PGRAPH_STATUS, 0 = idle
	byte registers_from_trapped_address[0x400b10 - 0x400704];  // NV_PGRAPH_TRAPPED_ADDR up to the fence mark
	volatile dword mark;                      // NV_PGRAPH_PATT_COLOR0. FENCE_MARK keeps the low push address bits, five fence bits and two wrap bits
};
CHECK_SIZE(s_registers, 0x400b14);

#define k_write_buffer_flush 0x10000            // is set to empty it, and goes out when that is done

struct s_flip { volatile dword pending; volatile dword retrace; dword address; };     // pending until retrace matches, address in physical bytes
CHECK_SIZE(s_flip, 0xc);

// register_object uses handle, instance (in 16-byte units) and engine (k_engine_memory or k_engine_graphics).
// create_memory_object clears unknown_4 and records the NV_DMA_ kind. Neither field is read here
struct s_graphics_object { dword handle; word unknown_4, engine; dword kind; dword instance; };
CHECK_SIZE(s_graphics_object, 0x10);

struct s_list { s_list *next, *previous; };
CHECK_SIZE(s_list, 0x8);

struct s_event              // a kernel event
{
	byte type, absolute, size, inserted; // type is NotificationEvent, size counts dwords
	dword signaled;          // starts set. The waiter clears it before sleeping
	s_list waiting;
};
CHECK_SIZE(s_event, 0x10);

#define k_no_channel 2                          // `graphics_channel` between two channels

struct s_clock { dword divider, multiplier, one, shift; };     // rate = crystal * multiplier / (one << shift) / divider, or 0 if `divider` is 0
CHECK_SIZE(s_clock, 0x10);

struct s_miniport           // the driver: what lies below Direct3D
{
	s_registers *registers;
	dword display_pitch;     // bytes per row. The encoder gets half this for k_mode_fields
	dword display_mode;      // AvSetDisplayMode value, 0 without a cable
	dword display_format;    // linear k_format_ code
	dword instance_memory;   // address for the processor; nothing reads it, nor `chip_id`, `memory_size` and `revision`
	byte interrupt[28 * sizeof(void *)];      // the kernel's KINTERRUPT, for d3d_handle_interrupt. Its size is counted in addresses, as that of the next one
	byte deferred_call[7 * sizeof(void *)];   // the kernel's KDPC, for d3d_handle_deferred
	dword interrupts_enabled;     // 0 until the driver is ready: d3d_handle_interrupt takes no interrupt before
	dword deferred_call_pending;  // 1 after the interrupt handles a field retrace, cleared when deferred work ends
	dword chip_id;
	dword memory_size;       // bytes
	dword field_b0;          // 2, or 3 if bit 8 of a register of the bus is off, see claim_instance_memory; nothing reads it
	dword allowed_interrupts;     // for NV_PMC_INTR_EN_0
	dword unknown_b8;        // nothing uses it
	dword crystal_rate;      // hertz
	dword revision;
	dword clock_rates[3];    // hertz: memory, pixels, core; nothing reads them
	s_clock clocks[3];       // divider and multiplier settings in the same order as clock_rates
	dword channel_number;        // channel opened for the push buffer. open_channel always takes channel 0
	dword dma_channels;      // a bit for each channel that reads a push buffer
	dword used_channels;     // a bit for each channel that was opened
	dword context_instance;  // the state of the channel in the graphics engine: address in instance memory / 16
	dword field_110;         // set to 0 when a channel is opened, as is field_118; nothing reads them
	dword unknown_114;       // nothing uses it
	dword field_118;
	dword fifo_interrupts;   // for NV_PFIFO_INTR_EN_0
	dword fifo_delay;        // for NV_PFIFO_DELAY_0
	dword field_124;         // set to 0x800000; nothing reads it
	dword fifo_contexts;     // register offset of the first channel state in the queue
	dword fifo_contexts_2;   // their second part, never used
	dword handle_table;      // where the chip looks handles up: register offset of its first entry
	dword graphics_channel;  // the current one, or k_no_channel
	dword graphics_contexts[2];   // their states: address in instance memory / 16
	dword context_table;     // the chip's table of them, also / 16
	dword contexts[2];       // 3-D object of each channel in 16-byte units, 0 if absent
	dword saved_config_0;    // registers as they were before the start
	dword saved_config_1;
	dword saved_enable;
	dword saved_interrupts;
	dword unknown_15c;       // nothing uses it
	dword next_instance;     // free instance memory begins here, / 16
	void *shutdown_routine;  // from here on the kernel's HAL_SHUTDOWN_REGISTRATION, with the next two members
	dword shutdown_priority;
	s_list shutdown_entry;
	s_flip flips[2];         // pictures that wait for their retrace: [flip_count & 1] is shown next, [flips_ordered & 1] is filled next
	void (__cdecl *swap_callback)(void *);        // the title's: a picture was ordered, see run_command
	void (__cdecl *retrace_callback)(void *);     // the title's, at each retrace
	s_event retrace_event;   // is set at each retrace
	s_event fence_event;     // is set when the chip reaches the fence for which a thread sleeps
	dword mode_flags;        // k_mode_ bits
	dword mode_pending;      // the mode is chosen, but the encoder does not have it yet
	dword flip_count;        // counts due flips even during a mode change. With k_device_stopped, d3d_kick sets it to swap_count
	dword retrace_count;     // includes timer retraces during emulation. A mode switch can adjust parity for fields
	dword next_flip_retrace; // when the picture after the last one should come
	dword last_flip_retrace; // the retrace of the last picture that was ordered
	dword flips_ordered;     // pictures given to run_command
	dword first_field;       // 1 while the display shows the first half picture
	dword retrace_length;    // processor clocks from one retrace to the next
	dword retrace_clock;     // when the last one was, on the processor's clock
	byte gamma[2][k_gamma_bytes]; // two ramps, each with 256 bytes for red, then green, then blue
	dword gamma_pending[2];  // 1: this table is loaded together with a picture
	dword gamma_index;       // last ramp copied from the title. SetGammaRamp loads it immediately
	byte unknown_7e8[4];     // nothing uses it
	dword debug_registers[11];    // values for them, see start_graphics; the render states change [5] and [6]
	dword timer_running;     // 1 while the timer may interrupt
	dword pad_81c;
	qword retrace_interval;  // nanoseconds, if the timer counts the retraces, else 0
	qword next_retrace_time; // next emulated retrace in nanoseconds on the chip clock
	qword alarms[2];         // times on the chip's clock in nanoseconds, 0 = not set
	int next_alarm;          // slot checked first, initially -1. After a delivery it can point to an empty slot
	int user_alarm;          // the one that is the title's, -1 = none
	void (__cdecl *alarm_callback)(void *); // called once for the title's alarm. Nothing here installs it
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
	void switch_on_and_read_clocks();
	void claim_instance_memory();
	void start_display();
	void reset_overlay();
	void clear_context_table();
	void reset_fifo();
	void start_graphics();
	void wait_for_graphics();
	void switch_graphics_channel(dword channel);
	void start_fifo();
	void switch_fifo_channel(dword channel);
	void open_fifo_channel(dword requests, dword trigger, dword size, s_graphics_object *object);
	void fill_graphics_context();
	void enter_handle(dword channel, dword instance, dword hash, dword handle, dword engine);
	HRESULT choose_video_mode(dword width, dword height, dword refresh, dword flags, dword format, dword pitch);
	int set_tile(dword index, dword memory, dword size, dword pitch, dword flags, dword depth_start, dword depth_offset);
	int free_tile(dword index, dword depth_offset);
};
CHECK_SIZE(s_miniport, 0x850);

// a pixel shader. `definition`: the values of the first k_pixel_shader_states render states, then three dwords, of which only bit 8 of the last is
// looked at (`fits_programs` of the device). The library sets the first two members of its own one to 1 and 0; nothing reads them
struct s_pixel_shader { dword field_0, field_4; const dword *definition; };
CHECK_SIZE(s_pixel_shader, 0xc);

// k_tile_ flags. Size and pitch count bytes. A zero memory address frees the tile. For compressed depth the driver shifts depth_start
// right two bits and combines a nonzero depth_offset with the tile index in a shared register. Both are zero for the library's own tiles
struct s_tile { dword flags; dword memory; dword size, pitch, depth_start, depth_offset; };
CHECK_SIZE(s_tile, 0x18);

#define k_tile_count 8                          // that the chip has
#define k_tile_second_bank 1                    // depth lies in the other bank than color, so that both can be open
#define k_tile_compressed 0x80000000            // depth values are compressed ..
#define k_tile_32_bits 0x4000000                // .. of 32 bits each
#define k_tile_color 0                          // the numbers of the library's own two
#define k_tile_depth 1

struct s_patch               // how to repair recorded commands before they run again, see d3d_run_patches
{
	dword target;             // return address in the push buffer with k_patch_has_data, k_patch_waiting and k_patch_kept (patches.cpp)
	long next;                // short address of the next patch, 0 or -1 ends the chain
	dword *return_jump;       // the end of the recorded commands, where the jump back is written
	dword *data;              // blocks: bytes, offset, contents; k_end_of_patch_data ends them
	byte *base;               // address to which each byte offset in data is added
};
CHECK_SIZE(s_patch, 0x14);

struct s_material { float diffuse[4], ambient[4], specular[4], emissive[4]; float power; };     // the public D3DMATERIAL8; red, green, blue, alpha
CHECK_SIZE(s_material, 0x44);

struct s_rectangle { long left, top, right, bottom; }; // right and bottom are exclusive
CHECK_SIZE(s_rectangle, 0x10);
struct s_point { long x, y; };
CHECK_SIZE(s_point, 0x8);

struct s_device
{
	push_dword *put;             // next free dword of the push buffer
	push_dword *limit;           // from here on begin_push asks for a new segment; see k_push_room
	dword flags;                 // k_device_ bits
	dword texture_kinds[k_stage_count];      // k_kind_ bits of the texture that is set
	dword base_index;            // advances the usual streams by this many vertices for indexed draws. Direct streams ignore it
	dword sent_base;             // the base for which the addresses of the streams were sent
	dword *push_start;
	dword *push_end;             // one past the ring
	dword time;                  // next fence number, always odd and advanced by two
	volatile dword *gpu_time;    // number of the last one that the chip has reached
	dword segment;               // the last segment that was begun
	dword segment_mask;          // number of slots in the segment ring minus one, for wrapping its index
	dword field_3c;              // set to 0 with each fence; nothing reads it
	dword wraps;                 // how often the push buffer began again from the start
	dword wrap_size;             // bytes of it that were used in the round before
	s_fence *segments;           // the fence at the start of each segment, a ring
	dword unknown_4c;            // nothing uses it
	dword patches_waiting;       // how many patch commands are waiting: those for `patches`, and those that count but bring an address
	dword unknown_54[2];         // nothing uses them
	push_dword *cached_get;      // latest known position in the ring, from get or a fence mark while the chip reads elsewhere
	dword cached_wraps;          // `wraps` for that place: in which round it was
	s_fence recent[k_recent_fences];     // the last fences, by RECENT_INDEX of their number
	s_patch patches[64];
	s_resource *recording;       // while k_device_recording: the resource that gets the commands, in place of the push buffer
	dword recorded;              // bytes in completed passes over the recording memory, excluding the current pass
	dword unknown_76c;           // nothing uses it
	dword *outside_put;          // the write position in the push buffer meanwhile
	dword texture_controls[k_stage_count];   // NV097_SET_TEXTURE_CONTROL0 of each stage with a texture
	struct s_pixel_shader *pixel_shader;
	dword final_combiner;        // the pixel shader has a last combiner of its own, if this is not 0
	dword fits_programs;         // the pixel shader wants its texture programs fitted to the textures
	dword texture_programs;      // k_program_ numbers of the pixel shader, 5 bits for each stage
	s_shader *vertex_shader;
	dword vertex_shader_handle;  // odd for a shader address plus one, even for a vertex format code
	dword program_start;         // instruction index in the chip's vertex program memory
	s_resource *indices;         // index buffer held by the device, null clears g_index_data
	void *unused_header_memory;  // 0x7a4: close frees it as _memory_header. Nothing here allocates it.
	dword unknown_7a8;           // nothing uses it
	const struct s_light *lights[k_light_count];
	dword light_kinds;           // two bits for each light (NV097_SET_LIGHT_ENABLE_MASK), 0 = off
	dword color_sources;         // two bits per material color, 0 for the material, 1 for vertex diffuse and 2 for vertex specular
	struct s_report *reports[64];    // results of visibility tests, 256 in each block
	volatile dword tool_command; // k_tool_ command in the high byte or a reply (film.cpp). Zero ends k_tool_wait
	dword tool_state;            // k_tool_films records, k_tool_plays plays back, 0 for neither
	void *tool_data;             // what the command is about; later the memory for a picture
	byte unknown_8e0[0x924 - 0x8e0]; // nothing uses it
	s_pixel_shader own_shader;   // the one that SetPixelShaderProgram fills in
	dword unknown_930;           // nothing uses it
	s_registers *registers;
	dword reference_count;
	float near_w;                // w at the near and at the far plane of the projection
	dword far_w;                 // a float
	float inverse_far_w;
	float depth_scale;           // scale for the last depth format set, k_highest_f24 for 24-bit floating point
	dword depth_pitch;           // bytes per row, retained when the depth buffer is detached
	dword normal_stages;         // a bit for each texture stage whose coordinates are made from the normal
	dword target_width;          // of the part of the target that is used, in pixels of the target; the samples of one pixel count once
	dword target_height;
	float scale_x;               // from the title's pixels to those of the target
	float scale_y;
	float scale;                 // the smaller one
	dword detail_bias;           // a float: g_detail_biases for this scale
	float buffer_scale_x;        // the same as scale_x and scale_y for the back buffer, before multisampling is taken out
	float buffer_scale_y;
	dword unknown_974[3];        // nothing uses them
	float projection_viewport[16]; // projection followed by the viewport transform, scaled for a depth test by w
	byte unknown_9c0[0xb00 - 0x9c0]; // nothing uses it
	dword direct_shader;         // last nonzero handle passed to d3d_set_direct_streams
	dword stream_count;          // direct buffers held. Reset to 0 when the usual sources resume
	s_stream streams[k_stream_count]; // copies of the title's direct streams. The device holds a reference to each buffer
	byte unknown_bc8[0xc60 - 0xbc8];       // nothing uses it
	float matrices[k_matrix_count][16];    // by k_matrix_ number
	dword viewport_x;            // clipped viewport in the title's pixels, followed by its two depth fractions
	dword viewport_y;
	dword viewport_width;
	dword viewport_height;
	float viewport_near;
	float viewport_far;
	float offset_x;              // is added to all positions: k_pixel_offset
	float offset_y;
	s_material materials[2];     // of the front and the back
	s_resource *textures[k_stage_count];
	s_resource *palettes[k_stage_count];
	byte unknown_fa8[0x10a8 - 0xfa8]; // nothing uses it
	dword program[k_vertex_instruction_count][4];       // vertex instructions, four dwords each. Loads skip this copy with k_device_no_copies
	dword constant_mode;         // as given to D3DDevice_SetShaderConstantMode, without k_constants_no_viewport
	// for 2-D copies, [0] selects the format (0 uses the pixel size). [1] is set to NV09F_SET_OPERATION_SRCCOPY
	dword copy_state[8];
	dword field_194c[8];         // set to 0 with it; nothing reads them
	dword multisample;           // k_multisample_ bits
	dword swap_effect;           // k_swap_effect_copy keeps swaps on the copy path even at unit scale
	dword swap_times[2];         // the fences of the last two swaps
	dword stipple[32];           // 32 rows of 32 bits for stippled polygons. k_device_no_copies skips this copy
	void (__cdecl *callback)(dword);     // gets k_wait_ flags before a fence wait, including k_wait_spins for a busy wait
	dword callback_time;         // the fence that is waited for
	s_surface *render_target;
	s_surface *depth_buffer;
	dword target_format;         // NV097_SET_SURFACE_FORMAT for color and depth before d3d_update_scale adds the sample bits
	dword color_buffer_count;    // the back buffers and the front buffer
	s_surface *back_buffer;      // the first of the `color_buffer_count` buffers
	s_surface *front_buffer;
	s_surface *third_buffer;     // used with two back buffers
	s_surface *own_depth_buffer; // depth surface from device setup, supplied by the title or allocated here. May be null
	s_surface buffer_headers[3]; // local headers even when the title supplies the surfaces
	s_surface depth_header;
	void *buffer_memory;
	void *extra_memory;          // of the pictures to be shown, if every swap is a copy
	void *depth_memory;
	s_surface *saved_target;     // while the library draws itself
	s_surface *saved_depth;
	s_surface *saved_textures[k_stage_count];
	s_viewport saved_viewport;
	s_tile tiles[k_tile_count];
	s_rectangle scissors[8];     // up to eight rectangles in the title's pixels before scaling
	dword scissor_count;         // 0 uses the viewport
	dword scissors_exclusive;    // nonzero draws outside the rectangles
	float fixed_clip_near;       // depths outside of these are clipped: for the fixed pipeline ..
	float fixed_clip_far;
	float program_clip_near;     // .. and for programs and transformed vertices
	float program_clip_far;
	byte clip_flags;             // k_clip_ bits
	byte pad_1c19[3];
	dword field_1c1c;            // d3d_answer_question returns it for 0x88000014. Nothing here sets it.
	s_channel *channel;
	dword pad_1c24;
	s_miniport miniport;
	dword swap_count;            // advances on k_swap_draw or k_swap_target for a copy, on k_swap_finish for a flip
	dword color_instance;        // the memory objects for color, depth and the target of copies: address in instance memory / 16; nothing reads them
	dword depth_instance;
	dword copy_instance;
	void *notifiers;             // memory in which the chip answers, 32 bytes for each: *gpu_time, *notifier, *copy_notifier
	dword *copy_notifier;
	dword *notifier;             // for errors
	dword unknown_2494[3];       // nothing uses them

	void close();
};
CHECK_SIZE(s_device, 0x24a0);

// `flags` of the device
#define k_device_noise 1                        // the noise for DXT1 is switched on
#define k_device_affine 2                       // the projection leaves w alone
#define k_device_recording 4                    // the commands go into the resource `recording`, not into the push buffer
#define k_device_no_copies 0x10                 // the title wants a "pure" device (D3DCREATE_PUREDEVICE): some states are not kept
#define k_device_stages_use_specular 0x40       // an argument of a texture stage is the specular color, so it must be calculated
#define k_device_stall_later 0x100              // the chip has not been told yet to wait for the old picture to leave the display
#define k_device_no_viewport_constants 0x200    // k_constants_no_viewport was given
#define k_device_drawing 0x800                  // between begin and end of a primitive: no fence may be written
#define k_device_fence_later 0x1000             // a segment began meanwhile
#define k_device_stopped 0x2000                 // see g_stop_after_kick
#define k_device_swaps_by_copy 0x4000
#define k_device_samples 0x8000                 // the target has several samples for a pixel
#define k_device_bump_stages 0x10000            // a texture stage has a bump operation

// `texture_kinds`: bits of the header, and
#define k_kind_cube k_header_cube
#define k_kind_depth 0x40000000                 // a depth texture, swizzled or linear
#define k_kind_none 0x80000000                  // no texture
#define k_kind_header_bits 0x20f4               // the bits of the header that count
#define k_kind_maybe_depth 0x2000               // bit 5 of the format's number: all depth formats have it, but others too
#define k_dimensions_2 0x20                     // k_header_dimensions
#define k_dimensions_3 0x30

// `offset_x` and `offset_y`: so that a pixel's middle is where Direct3D wants it
#define k_pixel_offset (17.0f / 32.0f)

// `clip_flags`
#define k_clip_fixed_given 1                    // the title has set the range, it is not calculated
#define k_clip_program_given 2

// `matrices`
#define k_matrix_view 0
#define k_matrix_projection 1
#define k_matrix_texture 2                      // one for each texture stage
#define k_matrix_world 6                        // four, for vertex blending

// `mode` of D3DDevice_SetShaderConstantMode
#define k_constants_fixed 0                     // 96 constants, the rest belongs to the fixed pipeline
#define k_constants_all 1                       // all k_vertex_constant_count: the fixed pipeline cannot be used
#define k_constants_no_viewport 0x10            // added to one of them: the library writes no viewport into the constants

// `flags` for d3d_set_fence
#define k_fence_new_segment 1
#define k_fence_no_kick 2

// `flags` for d3d_wait_for_fence; the title's callback gets them too
#define k_wait_for_swap 1
#define k_wait_for_all 2
#define k_wait_for_space 8                      // the fence is in the push buffer after other commands: the chip need not be idle for it
#define k_wait_for_resource 0x10
#define k_wait_spins 0x80000000                 // told to the callback: it is short, the thread does not sleep

// `debug_registers` of the driver: the two that render states change, their registers and bits
#define k_debug_depth 5
#define k_debug_depth_2 6
#define k_register_debug_depth 0x400094
#define k_register_debug_depth_2 0x400b80
#define k_debug_depth_keep_uncompressed 8
#define k_debug_depth_2_always_read 0x100000
#define k_debug_depth_2_read 0x8000000

// `flags` for D3DDevice_Clear
#define k_clear_depth 1
#define k_clear_stencil 2
#define k_clear_color 0xf0                      // red, green, blue, alpha: a bit each

// ---- software commands: the low five bits of the value of NO_OPERATION, the argument above. Some have two arguments, which the methods
// SET_ZSTENCIL_CLEAR_VALUE and SET_COLOR_CLEAR_VALUE leave in the chip's registers
#define k_command_show_picture 1                // these two in the lowest four bits, and the address of the picture
#define k_show_interval 7
#define k_show_at_once 8
#define k_show_address (~0xf)
#define k_command_signal_fence 5
#define k_command_callback 6                    // calls a function; arguments: function, its argument
#define k_command_callback_idle 7               // the same; whoever sends it has put NV097_WAIT_FOR_IDLE in front
typedef void (__cdecl *title_callback)(dword);  // a function of the title that D3DDevice_InsertCallback sends, with its argument
#define k_command_noise 8                       // the noise for DXT1: 1 = on
#define k_command_write_register 9              // arguments: register, value
#define k_command_nothing 11
#define k_command_patch_counted 12              // argument: address of a record for d3d_run_patches
#define k_command_patch_of_device 13            // argument: number of the record in the device
#define k_command_patch 14
#define k_command_bits 5                        // of the number; the argument is above
#define k_command_mask 0x1f
#define COMMAND(number, argument) ((argument) << k_command_bits | (number))

// ---- changes that are sent before the next draw: g_changes
#define CHANGED_TEXTURE(stage) (1 << (stage))
#define k_changed_textures 0xf
#define k_changed_stream_formats 0x10
#define k_changed_streams 0x40
#define k_changed_shader 0x70                   // both, and 0x20, which nothing here looks at
#define k_changed_points 0x100
#define k_changed_matrices 0x200
#define k_changed_texture_matrices 0x400
#define k_changed_combiners 0x800
#define k_changed_lighting 0x1000
#define k_changed_fog 0x2000
#define k_changed_texture_programs 0x4000
#define k_changed_light_colors 0x8000           // the material's: the products for all lights
#define CHANGED_LIGHT(i) (0x10000 << (i))
#define k_changed_lights 0xff0000
// everything that a new device has to get. k_changed_light_colors is not needed for that: a marked light is sent with its colors
#define k_changed_all (k_changed_textures | k_changed_shader | k_changed_points | k_changed_matrices | k_changed_texture_matrices | \
	k_changed_combiners | k_changed_lighting | k_changed_fog | k_changed_texture_programs | k_changed_lights)
#define k_changed_direct_streams 0x40000000     // not a change: the streams come from the title directly
#define k_changed_own_matrices 0x80000000       // not a change: the title sends its matrices itself

// ---- render states. 0 to 91: one command each (g_render_state_headers). 92 to 135: only kept, and up to 123 also marked in g_changes. From 136
// on each has a function. 0 to 56 are the pixel shader's.
enum e_rs
{
	_rs_final_combiner = 8,       // two dwords
	_rs_depth_function = 57, _rs_alpha_function, _rs_blend, _rs_alpha_test, _rs_alpha_reference, _rs_source_blend, _rs_target_blend, _rs_depth_write,
	_rs_dither, _rs_shade_mode, _rs_color_write, _rs_stencil_depth_fail, _rs_stencil_pass, _rs_stencil_function, _rs_stencil_reference,
	_rs_stencil_mask, _rs_stencil_write_mask, _rs_blend_operation, _rs_blend_color, _rs_swath_width, _rs_offset_slope, _rs_offset_units,
	_rs_offset_points, _rs_offset_lines, _rs_offset_areas, _rs_depth_clip, _rs_stipple,
	_rs_fog = 92, _rs_fog_mode, _rs_fog_start, _rs_fog_end, _rs_fog_density, _rs_fog_by_range,
	_rs_wrap_0,                   // for four sets of texture coordinates
	_rs_lighting = 102, _rs_specular, _rs_local_viewer, _rs_color_vertex,
	_rs_back_specular_source, _rs_back_diffuse_source, _rs_back_ambient_source, _rs_back_emissive_source,
	_rs_specular_source, _rs_diffuse_source, _rs_ambient_source, _rs_emissive_source,
	_rs_back_ambient, _rs_ambient, _rs_point_size, _rs_point_size_least, _rs_point_sprite, _rs_point_scale,
	_rs_point_scale_a, _rs_point_scale_b, _rs_point_scale_c, _rs_point_size_most,
	_rs_swap_filter = 126,        // k_filter_ number for the back buffer at a swap by copy
	_rs_interval,                 // k_interval_ number
	_rs_texture_programs = 136, _rs_vertex_blend, _rs_fog_color, _rs_fill_mode, _rs_back_fill_mode, _rs_two_sided, _rs_normalize, _rs_depth_test,
	_rs_stencil, _rs_stencil_fail, _rs_front_face, _rs_cull_mode, _rs_texture_factor, _rs_z_bias, _rs_logic_operation, _rs_edge_antialias,
	_rs_antialias, _rs_multisample_mask, _rs_multisample_mode, _rs_target_multisample_mode, _rs_shadow_function, _rs_line_width, _rs_sample_alpha,
	_rs_noise, _rs_yuv, _rs_occlusion_cull, _rs_stencil_cull, _rs_depth_always_read, _rs_depth_read, _rs_keep_uncompressed, k_rs_count
};
#define k_first_marked_state 92                 // where the second and the third group begin
#define k_first_function_state 136
#define k_pixel_shader_states 57

#define k_depth_test_by_w 2                     // _rs_depth_test
// _rs_fog_mode, the public D3DFOGMODE numbers; what is left is EXP2
#define k_fog_from_vertex 0                     // the fog is the alpha of the vertex's specular color
#define k_fog_exp 1
#define k_fog_linear 3

// ---- texture stage states: the numbers 0 to 11 are about the texture, 12 to 20 about the combiners, the others about coordinates, bump mapping
// and colors
enum e_ts
{
	_ts_address_u, _ts_address_v, _ts_address_w, _ts_magnify, _ts_minify, _ts_mip_filter, _ts_detail_bias, _ts_first_level, _ts_anisotropy,
	_ts_color_key_mode, _ts_color_signs, _ts_alpha_kill, _ts_color_operation, _ts_color_argument_0, _ts_color_argument_1, _ts_color_argument_2,
	_ts_alpha_operation, _ts_alpha_argument_0, _ts_alpha_argument_1, _ts_alpha_argument_2, _ts_result, _ts_transform, _ts_bump_matrix,
	_ts_bump_scale = 26, _ts_bump_offset, _ts_coordinates, _ts_border_color, _ts_color_key, k_ts_count = 32
};

// _ts_magnify, _ts_minify, _ts_mip_filter: the public D3DTEXF_ numbers but 4
#define k_filter_point 1
#define k_filter_linear 2
#define k_filter_anisotropic 3
#define k_filter_quincunx 4                     // five samples; this and the next are a convolution, which then does for smaller and larger pictures
#define k_filter_gaussian 5

// _ts_coordinates: a set of the vertex in the low half, or generated ones (the public D3DTSS_TCI_ numbers and one more)
#define k_coordinates_set 0xffff                // the two halves
#define k_coordinates_generated 0xffff0000
#define k_coordinates_from_normal 0x10000
#define k_coordinates_from_position 0x20000
#define k_coordinates_from_reflection 0x30000
#define k_coordinates_from_object 0x40000

// _ts_transform
#define k_transform_projected 0x100             // divide by the last coordinate; the count is in the low byte

// operations (the public D3DTOP_ meanings, with other numbers from 12 on)
enum e_op { _op_disable = 1, _op_argument_1, _op_argument_2, _op_modulate, _op_modulate_2x, _op_modulate_4x, _op_add, _op_add_signed,
	_op_add_signed_2x, _op_subtract, _op_add_smooth, _op_blend_diffuse_alpha, _op_blend_current_alpha, _op_blend_texture_alpha, _op_blend_factor_alpha,
	_op_blend_texture_alpha_premultiplied, _op_premodulate, _op_modulate_alpha_add_color, _op_modulate_color_add_alpha,
	_op_modulate_inverse_alpha_add_color, _op_modulate_inverse_color_add_alpha, _op_dot_product, _op_multiply_add, _op_interpolate, _op_bump,
	_op_bump_luminance };

// arguments (the public D3DTA_ numbers)
enum e_argument { _argument_diffuse, _argument_current, _argument_texture, _argument_factor, _argument_specular, _argument_temporary };
#define k_argument_kind 0xf
#define k_argument_complement 0x10
#define k_argument_alpha 0x20                   // its alpha in all components

// for d3d_combiner_input. `place`: which of the four inputs of a combiner it is, and how it is read
#define k_input_a 0x30000
#define k_input_b 0x20000
#define k_input_c 0x10000
#define k_input_d 0
#define k_input_complement 0x10                 // as 1 - x
#define k_input_alpha 0x20                      // its alpha, not its color
#define k_input_signed 0x40                     // as 2 * x - 1
// `flags`: the number of the stage in the lowest two bits, and
#define k_stage_number 3
#define k_first_stage 0x10
#define k_alpha_half 0x20                       // the half of the combiner that makes alpha: all of its inputs are alpha
// the result: if the argument is a texture and none is set, the highest byte is this
#define k_missing_texture 0xff000000

// programs of a texture stage in the chip. NV097_SET_SHADER_STAGE_PROGRAM takes one for each stage, that of stage 0 in the lowest bits
#define k_program_bits 5
#define k_program_mask 0x1f
#define k_program_none 0
#define k_program_2d 1
#define k_program_3d 2                          // also for depth textures, whose third coordinate is what they are compared with
#define k_program_cube 3
#define k_program_pass_through 4
#define k_program_clip_plane 5
#define k_program_bump 6
#define k_program_bump_luminance 7
#define k_program_dot_depth 10
#define k_program_dot_3d 13
#define k_program_dot_cube 14
#define k_program_dot_product 17

// the elements of a vertex, by their number in the chip
enum e_element { _element_position, _element_weights, _element_normal, _element_diffuse, _element_specular, _element_fog, _element_point_size,
	_element_back_diffuse, _element_back_specular, _element_coordinates };      // four sets of coordinates

// Puts a color into the order of the chip: the title has red in the bits from 16 on and blue in the lowest eight, the chip the other way
// round.
#define EXCHANGE_RED_BLUE(color) (((color) & 0xff00ff00) | ((color) & 0xff) << 16 | ((color) >> 16) & 0xff)

// ---- commands of the push buffer
#define METHOD(count, method) ((count) << 18 | (method))      // the values go to `method` and the methods after it
#define METHOD_ON(subchannel, count, method) ((count) << 18 | (subchannel) << 13 | (method))      // for another object than the 3-D one
#define REPEATED(method) (0x40000000 | (method))              // all values go to the same method
#define REPEATED_METHOD(count, method) (((count) << 18) + REPEATED(method))      // the same with its count
#define JUMP(address) (((address) & k_physical_bits) + 1)     // the chip reads on at another place, given by its SHORT_ADDRESS

// Dwords that a function may write after one begin_push. `limit` lies as far before the end of the segment, and one dword more for a jump
#define k_push_room 128

#define STAGE_METHODS(stage) ((stage) * 64)      // the NV097_SET_TEXTURE_ methods of a stage are this many bytes after those of stage 0

// what is bound to the subchannels of the push buffer
#define k_subchannel_3d 0
#define k_subchannel_memory_copy 1
#define k_subchannel_blit 2
#define k_subchannel_surfaces 3                 // from where to where a blit goes
#define k_subchannel_pattern 5

#define k_set_object 0                          // which object the subchannel means from now on; for all kinds of objects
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
#define NV097_BREAK_VERTEX_BUFFER_CACHE 0x1710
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
#define k_get_report_pixel_count 0x1000000                      // the method after NV097_SET_ZPASS_PIXEL_COUNT_ENABLE: write a report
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
#define k_occlude_by_depth 1                                    // NV097_SET_OCCLUDE_ZSTENCIL_EN
#define k_occlude_by_stencil 2
#define k_execute_fixed 4                                       // NV097_SET_TRANSFORM_EXECUTION_MODE: the fixed pipeline ..
#define k_execute_program 6                                     // .. or a program
#define NV097_SET_ANTI_ALIASING_CONTROL_ENABLE 1                // the use of alpha in the next three bits, the mask in the high half

#define k_other_stage_input_before 0x210000                     // NV097_SET_SHADER_OTHER_STAGE_INPUT: stage 2 may use stage 1, stage 3 stage 2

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
#define k_encoder_settings 6                    // asks for cable, region and allowed modes, as k_mode_ bits
#define k_encoder_blank 9                       // 1 = the screen stays black
#define k_encoder_flicker_filter 0xb
#define k_encoder_soft_filter 0xe
#define k_encoder_field 0xf                     // asks which half picture is shown

// `mode_flags` of the driver, and the modes in g_video_modes: the kernel's description of a mode
#define k_mode_cable 0xff                       // AV_PACK_ number
#define k_mode_region 0xff00
#define k_mode_wide 0x10000
#define k_mode_720_lines 0x20000                // 1280 x 720
#define k_mode_1080_lines 0x40000               // 1920 x 1080
#define k_mode_480_progressive 0x80000          // 480 lines, all of them in each picture
#define k_mode_high_definition 0xe0000          // one of these three
#define k_mode_always_wide (k_mode_720_lines | k_mode_1080_lines)
#define k_mode_interlaced 0x200000
#define k_mode_60_hertz 0x400000
#define k_mode_50_hertz 0x800000
#define k_mode_fields 0x1000000                 // the title draws half pictures
#define k_mode_pixel_clock 0x2000000            // 640 pixels a line with a pixel clock of their own, see s_miniport::set_pixel_clock

// what NV097_SET_BEGIN_END begins; 0 ends it
#define k_draw_triangles 5

// names under which the chip knows the objects
enum e_object { _object_notifier = 2, _object_memory, _object_memory_write, _object_memory_read, _object_push_buffer, _object_copy_notifier,
	_object_fence, _object_color, _object_depth, _object_copy_target, _object_reports, _object_3d, _object_memory_copy, _object_blit = 16,
	_object_surfaces, _object_pattern, _object_color_key, _object_operation, _object_blend, _object_blend_4, _object_clip = 24, _object_null };

// ---- the globals that the title uses as well. They stay data_ with their address, because the title's link gives them its own names
// (tools/gamelink.py); in the sources they have these
#define g_device data_404fe0                  // the device, of which there is one
#define g_current_device data_407488          // points to it, or null before it was made
#define g_segment_size data_408648            // bytes of a segment of the push buffer
#define g_changes data_407490                 // k_changed_ bits: what has to be sent before the next draw
#define g_stage_states data_404dd0            // by stage and _ts_ number
#define g_render_states data_407498           // by _rs_ number
#define g_shader_constants data_407738        // a copy of the vertex shader constants

namespace D3D
{
	struct CDevice
	{
		void LazySetStateVB(dword base);    // inlined.cpp
	};
	CHECK_SIZE(CDevice, 0x1);
}

extern "C" s_device g_device;
extern "C" s_device *g_current_device;
extern "C" dword g_segment_size;
extern dword g_push_buffer_size;                        // bytes
extern "C" dword g_changes;
extern "C" dword g_stage_states[k_stage_count][k_ts_count];
extern const byte g_format_properties[k_format_count];    // k_property_ bits, by k_format_ number
// Floats: the `detail_bias` of the device, by twice its `scale`, rounded to a whole number: log2(scale). In a target with more pixels the chip would
// take finer levels of the textures; the bias takes that back.
extern const dword g_detail_biases[];
// the vertex's element (e_element) for each input of the chip: k_vertex_input_count without a vertex program of the title,
// then as many with one
extern byte g_vertex_elements[2 * k_vertex_input_count];

// declared with C linkage, because the game writes them too: so the compiler moves no load over a store to them
extern "C" dword g_render_states[k_rs_count];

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
	void __stdcall d3d_set_state_texture_programs(dword value);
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
	void __fastcall D3DDevice_SetRenderState_Simple(dword header, dword value);
	void __stdcall D3DDevice_SetTextureStageState_TexCoordIndex(dword stage, dword value);
	void __stdcall D3DDevice_SetTextureStageState_BumpEnv(dword stage, dword state, dword value);
	void __stdcall D3DDevice_SetTextureStageState_BorderColor(dword stage, dword value);
	void __stdcall D3DDevice_SetTextureStageState_ColorKeyColor(dword stage, dword value);
	void __stdcall D3DDevice_LoadVertexShaderProgram(const dword *code, dword address);
	void __stdcall D3DDevice_SelectVertexShaderDirect(const s_shader::s_slot *slots, dword address);
	void __stdcall D3DDevice_SetShaderConstantMode(dword mode);
	void __fastcall D3DDevice_SetVertexShaderConstant1_3f71d0(dword index, const float *value);      // keeps a copy of the constant
	void __fastcall D3DDevice_SetVertexShaderConstant1_3f7230(dword index, const float *value);      // keeps none
	void __fastcall D3DDevice_SetVertexShaderConstant4_3f7280(dword index, const float *matrix);
	void __fastcall D3DDevice_SetVertexShaderConstants_3f7330(dword index, const void *values, dword count);      // `count` dwords; keeps no copy
	HRESULT __stdcall D3DDevice_Reset(const s_parameters *parameters);
	void __stdcall D3DDevice_SetRenderTarget(s_surface *target, s_surface *depth);
	void __stdcall D3DDevice_SetRenderTargetFast(s_surface *target, s_surface *depth, dword flags);
	void __stdcall D3DDevice_SetViewport(const s_viewport *viewport);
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
	void __stdcall D3DDevice_SetVertexData2f(dword index, float a, float b);
	void __stdcall D3DDevice_SetVertexData4f(int index, float a, float b, float c, float d);
	void __stdcall D3DDevice_SetVertexData2s(dword index, short a, short b);
	void __stdcall D3DDevice_SetVertexData4ub(dword index, byte a, byte b, byte c, byte d);
	void __stdcall D3DDevice_SetVertexDataColor(dword index, dword color);
	void __stdcall D3DDevice_Begin(dword type);
	void __stdcall D3DDevice_End();
	dword __stdcall D3DResource_Release(s_resource *resource);
	dword __stdcall D3DResource_IsBusy(s_resource *resource);
}

int __stdcall d3d_float_to_int(float value);
push_dword *__stdcall d3d_make_space(dword wanted, dword size);
void __stdcall d3d_kick(s_device *device);
dword __stdcall d3d_set_fence(dword flags);
void __stdcall d3d_wait_for_fence(dword time, dword flags);
void __stdcall d3d_flush_write_buffer();

push_dword *__stdcall d3d_push_viewport(s_device *device, push_dword *push);
push_dword *__stdcall d3d_push_control(push_dword *push, s_device *device);
void __stdcall d3d_send_antialiasing(s_device *device);
void __stdcall d3d_send_depth_bits();
void __stdcall d3d_update_scale(s_device *device, const s_viewport *viewport);
void __stdcall d3d_update_projection();
void __stdcall d3d_load_pass_through_program(s_device *device);

// Writes a command with one value. `header` is made with METHOD or one of the macros beside it. The caller moves the place on, here and in the next
// four functions.
__forceinline void push_1(push_dword *push, dword header, dword a)
{
	push[0] = header;
	push[1] = a;
}

// Writes a command with two values.
__forceinline void push_2(push_dword *push, dword header, dword a, dword b)
{
	push[0] = header;
	push[1] = a;
	push[2] = b;
}

// Writes a command with three values.
__forceinline void push_3(push_dword *push, dword header, dword a, dword b, dword c)
{
	push[0] = header;
	push[1] = a;
	push[2] = b;
	push[3] = c;
}

// Writes a command with the four floats of a vector.
__forceinline void push_vector(push_dword *push, dword header, const float *v)
{
	((dword *)push)[0] = header;
	((float *)push)[1] = v[0];
	((float *)push)[2] = v[1];
	((float *)push)[3] = v[2];
	((float *)push)[4] = v[3];
}

// Writes a command with four floats.
__forceinline void push_4_floats(push_dword *push, dword header, float x, float y, float z, float w)
{
	((dword *)push)[0] = header;
	((float *)push)[1] = x;
	((float *)push)[2] = y;
	((float *)push)[3] = z;
	((float *)push)[4] = w;
}

// Return the bits of a float as a number, and a float from its bits.
__forceinline dword as_dword(float value) { return *(dword *)&value; }
__forceinline float as_float(dword value) { return *(float *)&value; }

dword __stdcall d3d_surface_pitch(s_surface *surface);
void __stdcall d3d_select_shader(dword handle, dword address);
void __stdcall d3d_set_matrix(dword index, const float *matrix);
void __stdcall d3d_wait_for_resource(s_resource *resource);
void __stdcall d3d_push_matrix(push_dword *push, dword header, const dword (*matrix)[4]);
#define k_matrix_command 17                     // dwords that it writes: the header and the matrix
#define k_matrix_methods 64                     // from the method for one matrix to that for the next one of the same kind
void __stdcall d3d_destroy_resource(s_resource *resource);
void __stdcall d3d_release_internal(s_resource *resource);
dword __stdcall d3d_add_reference(s_resource *resource);
void __stdcall d3d_free_buffers(s_device *device);
HRESULT __stdcall d3d_create_buffers(const s_parameters *parameters, s_device *device);
dword __stdcall d3d_target_format(s_surface *target, s_surface *depth);
void __stdcall d3d_depth_scale(float *scale, s_surface *depth);
void __stdcall d3d_multiply_matrices(float *result, const float *a, const float *b);

extern s_stream_source g_stream_sources[k_stream_count];
extern s_shader g_format_shader;         // the shader of the current vertex format
extern s_shader g_direct_shader;
extern "C" dword g_shader_constants[k_vertex_constant_count][4];
extern const float g_identity_matrix[16];
extern const s_viewport g_whole_viewport;      // larger than any render target: D3DDevice_SetViewport cuts it to the part that is used

// the states with which the library draws a picture itself, see d3d_set_picture_states
#define k_picture_render_states 20
#define k_picture_stage_states 11
#define k_picture_program_size 8                // dwords of the vertex program for that: two instructions
extern const s_setting g_picture_render_states[k_picture_render_states];
extern const s_setting g_picture_stage_states[k_picture_stage_states];      // of stage 0

// Returns the texture that a surface belongs to, or null.
__forceinline s_resource *parent_of(const s_resource *resource)
{
	return (resource->common & k_resource_type) == k_type_surface ? ((const s_surface *)resource)->parent : 0;
}

// Adds a reference of the title and returns how many it has now. The first one of a surface also holds the texture that it belongs to.
__forceinline dword add_reference(s_resource *resource)
{
	if (!(resource->common & k_resource_references))
	{
		s_resource *parent = parent_of(resource);
		if (parent != 0)
			d3d_add_reference(parent);
	}
	return ++resource->common & k_resource_references;
}

// Gives back a reference of the title and returns how many are left. The last one of a surface also gives back the one to its texture. The last one
// destroys the resource, unless the device still holds it.
__forceinline dword release_reference(s_resource *resource)
{
	if ((resource->common & k_resource_references) == 1)
	{
		s_resource *parent = parent_of(resource);
		if (parent != 0)
			D3DResource_Release(parent);
		if (!(resource->common & k_resource_uses))
		{
			d3d_destroy_resource(resource);
			return 0;
		}
	}
	return --resource->common & k_resource_references;
}

dword __stdcall d3d_linear_format(dword format);
dword __stdcall d3d_resource_type(const s_surface *resource);
dword __stdcall d3d_tile_pitch(dword format, dword width);
dword __stdcall d3d_make_format(dword width, dword height, dword depth, dword levels, dword format, dword pitch, dword cube, dword volume,
	dword *out_format, dword *out_size);
void __stdcall d3d_set_tile(dword index, const s_tile *tile);

enum e_memory                    // what memory is for: headers and lists come from the heap, all else is physical memory
{
	_memory_header,
	_memory_push_buffer,
	_memory_buffer,               // back buffers and depth buffer
	_memory_texture,
	_memory_palette,
	_memory_notifier,
	_memory_film,
	_memory_report,
};

// Takes memory for something of this kind. Returns null if there is none.
__forceinline void *allocate_memory(dword size, e_memory kind)
{
	switch (kind)
	{
	case _memory_header:
		return XMemAllocDefault(size, k_header_memory);
	case _memory_push_buffer:
		return XMemAllocDefault(size, k_push_buffer_memory);
	case _memory_buffer:
		return XMemAllocDefault(size, k_buffer_memory);
	case _memory_texture:
		return XMemAllocDefault(size, k_texture_memory);
	case _memory_palette:
		return XMemAllocDefault(size, k_palette_memory);
	case _memory_notifier:
		return XMemAllocDefault(size, k_notifier_memory);
	case _memory_film:
		return XMemAllocDefault(size, k_film_memory);
	case _memory_report:
		return XMemAllocDefault(size, k_report_memory);
	}
	return 0;
}

// Gives back memory of this kind.
__forceinline void free_memory(void *memory, e_memory kind)
{
	switch (kind)
	{
	case _memory_header:
		XMemFreeDefault(memory, k_header_memory_freed);
		break;
	default:
		XMemFreeDefault(memory, k_physical_memory_freed);
		break;
	}
}

// Takes a tile away, in the chip and in the device.
__forceinline void forget_tile(dword index)
{
	s_device *device = g_current_device;
	device->miniport.free_tile(index, device->tiles[index].depth_offset);
	memset(&device->tiles[index], 0, sizeof(s_tile));
}

// Adds one of the device's own references (k_resource_uses). The first one of a surface also holds the texture that it belongs to.
__forceinline void add_internal_reference(s_resource *resource)
{
	if (!(resource->common & k_resource_uses))
	{
		s_resource *parent = parent_of(resource);
		if (parent != 0)
			parent->common += k_resource_use;
	}
	resource->common += k_resource_use;
}

// Gives back one of the device's own references; the resource is destroyed if nothing holds it anymore. The reference to a texture stays: for a
// surface that belongs to one there is d3d_release_internal.
__forceinline void release_internal_reference(s_resource *resource)
{
	resource->common -= k_resource_use;
	if (!(resource->common & k_resource_held))
		d3d_destroy_resource(resource);
}

// Notes that a surface, or the texture that it belongs to, is in use until the next fence.
__forceinline void touch(s_device *device, s_surface *surface)
{
	s_resource *resource = surface;
	if (surface->parent != 0)
		resource = surface->parent;
	resource->lock = device->time;
}

// Returns 1 while the chip has commands in its queue or draws, else 0.
__forceinline int channel_busy()
{
	s_registers *registers = g_current_device->registers;
	dword put = registers->queue_put;
	dword get = registers->queue_get;
	if (put != get)
		return 1;
	dword status = registers->graphics_status;
	return status != 0;
}

// Waits until the next picture in `flips` is not pending anymore. The driver clears that right before it gives the address to the display: at the
// picture's retrace, or as soon as it runs the command if the picture is late and k_show_at_once is set. Returns at once if no picture is waiting.
__forceinline void wait_for_flip(s_miniport *miniport)
{
	dword index = miniport->flip_count & 1;
	while (miniport->flips[index].pending != 0)
		;
}

// Makes sure that there is room for k_push_room dwords and returns the next free place. The caller writes there and then moves `put`. While commands
// are recorded, a full memory is begun again from its start, whether there is room or not: see d3d_make_space.
__forceinline push_dword *begin_push(s_device *device)
{
	push_dword *put = device->put;
	if (put >= device->limit)
		put = d3d_make_space(g_segment_size >> 1, g_segment_size);
	return put;
}

// Makes sure that there is room for `count` dwords in one piece and returns the next free place. The caller writes there and then moves `put`. While
// commands are recorded, no room is promised, see begin_push.
__forceinline push_dword *reserve_push(dword count)
{
	s_device *device = g_current_device;
	push_dword *push = device->put;
	if (push + count < device->limit + k_push_room)
		return push;
	dword size = g_segment_size;
	dword wanted = g_segment_size >> 1;
	dword bytes = count * 4 + (k_push_room + 1) * 4;
	if (bytes > wanted)
		wanted = bytes;
	if (bytes > size)
		size = bytes;
	return d3d_make_space(wanted, size);
}

extern "C" __declspec(dllimport) void __stdcall AvSendTVEncoderOption(void *registers, dword option, dword value, dword *result);
extern dword g_soft_display_filter, g_flicker_filter;                // what the video encoder has now ..
extern dword g_soft_display_filter_known, g_flicker_filter_known;    // .. 0 = that is not known, so the next value is sent in any case

// Switches the soft filter of the video encoder, if it is not set already.
__forceinline void set_soft_filter(dword enable)
{
	s_device *device = g_current_device;
	if (g_soft_display_filter_known != 0 && g_soft_display_filter == (enable != 0))
		return;
	AvSendTVEncoderOption(device->miniport.registers, k_encoder_soft_filter, enable, 0);
	g_soft_display_filter_known = 1;
	g_soft_display_filter = enable != 0;
}

// Sets the strength of the video encoder's filter against flicker, if it is not set already.
__forceinline void set_flicker_filter(dword value)
{
	s_device *device = g_current_device;
	if (g_flicker_filter_known != 0 && g_flicker_filter == value)
		return;
	AvSendTVEncoderOption(device->miniport.registers, k_encoder_flicker_filter, value, 0);
	g_flicker_filter_known = 1;
	g_flicker_filter = value;
}

extern const dword g_changes_of_stage_states[_ts_bump_matrix];     // k_changed_ bits, by _ts_ number
extern void (__stdcall *const g_render_state_functions[])(dword);      // of the render states from k_first_function_state on
extern const dword g_changes_of_render_states[k_first_function_state - k_first_marked_state];     // k_changed_ bits, from k_first_marked_state on
extern const dword g_render_state_headers[k_first_marked_state];     // the command header of each state before that

// Returns whether the edges are smoothed by samples: the target has several for a pixel, and the title has switched antialiasing on.
__forceinline bool is_antialiased(const s_device *device)
{
	return (device->flags & k_device_samples) && g_render_states[_rs_antialias] != 0;
}

// Returns whether the chip does the work of the fixed pipeline for the vertices that come now: they are not in screen coordinates already, there is
// no vertex program, and the title has not taken all constants away from it (k_constants_all).
__forceinline bool uses_fixed_pipeline(const s_device *device)
{
	return !(device->vertex_shader->flags & (k_shader_transformed | k_shader_program))
		&& (device->constant_mode & ~k_constants_no_viewport) != k_constants_all;
}

// Sets any render state: sends it, marks it, or calls its function.
__forceinline void set_render_state(int state, dword value)
{
	if (state < k_first_marked_state)
	{
		D3DDevice_SetRenderState_Simple(g_render_state_headers[state], value);
		g_render_states[state] = value;
	}
	else if (state < k_first_function_state)
	{
		g_changes |= g_changes_of_render_states[state - k_first_marked_state];
		g_render_states[state] = value;
	}
	else
		g_render_state_functions[state - k_first_function_state](value);
}

// Writes a command with two floats and returns the next free place.
__forceinline push_dword *push_2_floats(push_dword *push, dword header, float a, float b)
{
	((dword *)push)[0] = header;
	((float *)push)[1] = a;
	((float *)push)[2] = b;
	return push + 3;
}

void __stdcall d3d_send_changes();

// Sends the changed states and begins with a kind of primitives; D3DDevice_End ends it.
__forceinline void begin_drawing(dword type)
{
	s_device *device = g_current_device;
	d3d_send_changes();
	push_dword *push = begin_push(device);
	push_1(push, METHOD(1, NV097_SET_BEGIN_END), type);
	device->put = push + 2;
	device->flags |= k_device_drawing;
}

// Notes that the primitive has ended, and sets the fence of a segment that began in the middle of it.
__forceinline void end_drawing(s_device *device)
{
	dword flags = device->flags;
	device->flags = flags & ~(k_device_fence_later | k_device_drawing);
	if (flags & k_device_fence_later)
		d3d_set_fence(k_fence_new_segment);
}
