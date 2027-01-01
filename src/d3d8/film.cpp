// Makes pictures and films of the game for a tool on another computer. Begin with d3d_film_after_swap. The tool is not known; what it does shows only
// here. It writes a command into `tool_command` of the device and an address into `tool_data`; the library looks there whenever a swap finishes and
// answers in `tool_command`. A frame is the front buffer, whole or made smaller, after a header of 64 bytes. It goes to the tool, which fetches it
// from memory, or into a file on the hard disk (g_film_file_name), which can be played back to the tool afterward.
// @flags /O2 /Ob1 /Gz
#include "d3d8_lib.h"
#include <xboxkrnl/xboxkrnl.h>
#include "layout_checks.h"
#include "win32_functions.h"
#undef min
#undef max

void __cdecl d3d_debug_print(const char *format, ...);                                      // patches.cpp
void __stdcall d3d_draw_scaled_copy(s_surface *target, s_surface *texture, float scale);    // swap_and_clear.cpp
extern "C" int __stdcall QueryPerformanceCounter(LARGE_INTEGER *counter);                   // src/xapilib/time.cpp
extern "C" int __stdcall QueryPerformanceFrequency(LARGE_INTEGER *frequency);               // src/xapilib/time.cpp
extern "C" int __stdcall GetDiskFreeSpaceExA(const char *path, LARGE_INTEGER *available, LARGE_INTEGER *total, LARGE_INTEGER *free);    // src/xapilib/disk.cpp
extern "C" int __stdcall SetFilePointerEx(void *file, LARGE_INTEGER distance, LARGE_INTEGER *position, dword method);    // src/xapilib/file_io.cpp
extern "C" int __cdecl sprintf(char *text, const char *format, ...);                        // src/libcmt/print.cpp

// `tool_command`: the high byte is the command. An error has its number in the low bytes.
#define k_tool_command_mask 0xff000000
// from the tool:
#define k_tool_start 0x21000000                 // begin a film; the data is an s_order
#define k_tool_stop 0x23000000
#define k_tool_wait 0x28000000                  // stand still until the tool writes 0
#define k_tool_play 0x29000000                  // send the frames of the file
#define k_tool_question 0x41000000              // the data: number of the question, where the answer goes
// to the tool:
#define k_tool_started 0x22000000
#define k_tool_stopped 0x24000000
#define k_tool_no_memory 0x25000003
#define k_tool_no_file 0x25000004
#define k_tool_frame 0x26000000                 // a frame is ready; the tool writes 0 when it has it
#define k_tool_playing 0x2a000000
#define k_tool_answer 0x43000000
#define k_tool_no_answer 0x44000004

// `tool_state`
#define k_tool_films 0x10
#define k_tool_plays 0x20

// g_film_options
#define k_film_shift_mask 3                     // the size: whole, a half, a quarter, an eighth
#define k_film_true_color 4                     // 32 bits for each pixel and not 16
#define k_film_interval 0x70                    // which interval the swaps get meanwhile (d3d_film_before_swap), 0 = the title's
#define k_film_interval_shift 4
#define k_film_to_file 0x80

#define ROUND_TO_SECTORS(bytes) ((bytes) + 0x1ff & ~0x1ff)      // to a multiple of 512 bytes: files are read and written in such units
#define k_file_wait_milliseconds 1000           // how long the file may take for a frame
#define WAIT_TIMEOUT 0x102                      // of WaitForSingleObject
#define k_no_interval 0xffffffff                // g_film_saved_interval: the title has its own interval
#define k_largest_file 0x40000000               // upper limit in bytes on the space requested for a film

struct s_picture_file        // in front of each picture
{
	int64 time;              // clock and rate of QueryPerformanceCounter
	int64 frequency;
	dword unused_10[2];      // part of the frame on disk
	long frame;              // its number; counts down when the film is played
	byte unused_1c[0x40 - 0x1c];  // the rest of the 64-byte header
};
CHECK_SIZE(s_picture_file, 0x40);

extern dword g_film_frame_size;          // bytes of a frame, header and picture
extern dword g_film_question;            // the last one of the tool
extern IO_STATUS_BLOCK g_film_status;
extern dword g_film_order_flags;         // flags of the last order, with bit 0 cleared on playback
extern dword g_film_saved_interval;      // the title's interval while the film has its own, or k_no_interval
extern int64 g_film_last_time;           // capture time before the file wait, even for a skipped write. Zero before the first frame
extern long g_film_frame_count;          // frames submitted to the file or handed to the tool. Counts down on playback and can go below 0
extern int64 g_film_interval;            // from one frame to the next, on the same clock
extern dword g_film_order_last;          // `last` of the last order
extern LARGE_INTEGER g_film_position;    // where in the file the next frame is written or read
extern void *g_film_file;                // the file, INVALID_HANDLE_VALUE or null
extern dword g_film_options;             // k_film_ bits, from the tool
extern OBJECT_STRING g_film_file_name;

// Fills in the header of a surface, but takes no memory for it. `data` is the physical address of the picture, or 0 as long as only its size is of
// interest; `pitch` is its bytes for a line or 0 for the usual ones.
// @retail 0x4011e0
void __stdcall d3d_make_surface_header(dword width, dword height, dword format, dword data, dword pitch, s_surface *surface)
{
	d3d_make_format(width, height, 1, 1, format, pitch, 0, 0, &surface->format, &surface->size);
	surface->common = k_type_surface | 1;
	surface->lock = 0;
	surface->data = data;
	surface->parent = 0;
}

// Makes the header of a surface for a frame, whose pixels are at `data`: a picture of this size in half, a quarter or an eighth of it (`shift`, 0 =
// whole), with 32 bits for a pixel if `true_color` is not 0, else 16.
__forceinline void make_frame_surface(dword width, dword height, dword shift, dword true_color, dword data, s_surface *target)
{
	d3d_make_surface_header(width >> shift, height >> shift, true_color != 0 ? k_format_linear_x8r8g8b8 : k_format_linear_x1r5g5b5, data, 0, target);
}

// Tells the tool that a frame is there and waits until it has it. After 10,001 waits of a millisecond it gives up: it takes the command back, ends a
// film that is being made, and takes one off the number of frames, because the caller counts this one anyway. While a film is played, the caller has
// counted already if it could read the frame; then the number of the next frame is lower by two and not by one.
__forceinline void wait_for_frame(s_device *device)
{
	device->tool_command = k_tool_frame;
	dword i = 0;
	do
	{
		Sleep(1);
		if (i++ >= 10000)
		{
			device->tool_command = 0;
			device->tool_state &= ~k_tool_films;
			g_film_frame_count--;
		}
	}
	while (device->tool_command == k_tool_frame);
}

// Takes a frame, or reads the next one of the film while it is played (k_tool_plays). A new frame is the front buffer, drawn into the tool's memory
// in the size that the tool wants; it goes into the file, or the tool fetches it. Nothing happens if the time for the next frame has not come. If the
// file is still busy with the last frame after a second, this one is left out. The next interval starts at the clock reading before
// the wait. A frame that the kernel refuses to read has the number 0. A read that times out is tried again at the next opportunity.
// As in the original an error that only comes up while the frame is being read is not noticed: the tool gets what is in memory.
// @retail 0x401230
void __stdcall d3d_film_frame()
{
	s_device *device = g_current_device;
	float scales[4];
	dword mode = device->tool_state;
	scales[0] = 1.0f;
	scales[1] = 2.0f;
	scales[2] = 4.0f;
	scales[3] = 8.0f;
	if (mode & k_tool_plays)
	{
		// playing: reads the next frame of the file
		dword bytes = ROUND_TO_SECTORS(g_film_frame_size);
		NTSTATUS status = NtReadFile(g_film_file, 0, 0, 0, &g_film_status, device->tool_data, bytes, &g_film_position);
		long *frame = &((s_picture_file *)device->tool_data)->frame;
		if (status < 0)
			*frame = 0;
		else
		{
			if (WaitForSingleObject(g_film_file, k_file_wait_milliseconds) == WAIT_TIMEOUT)
			{
				d3d_debug_print("Wait for image read timed-out\n");
				return;
			}
			g_film_position.QuadPart += bytes;
			g_film_frame_count--;
			*frame = g_film_frame_count;
		}
		if (device->tool_command == 0)
			wait_for_frame(device);
		return;
	}
	if (!(mode & k_tool_films))
		return;
	// making the film: is it time for the next frame, and is the file ready?
	if (g_film_last_time != 0)
	{
		LARGE_INTEGER now;
		QueryPerformanceCounter(&now);
		if (now.QuadPart - g_film_last_time < g_film_interval)
			return;
		g_film_last_time = now.QuadPart;
	}
	else
		QueryPerformanceCounter((LARGE_INTEGER *)&g_film_last_time);
	if (g_film_options & k_film_to_file)
	{
		if (WaitForSingleObject(g_film_file, k_file_wait_milliseconds) == WAIT_TIMEOUT)
		{
			d3d_debug_print("Wait for image write timed-out\n");
			return;
		}
	}
	// draw it after the header, and fill in the header
	s_surface *front = g_current_device->front_buffer;
	add_reference(front);
	dword shift = g_film_options & k_film_shift_mask;
	dword true_color = g_film_options & k_film_true_color;
	dword height = front->height();
	dword width = front->width();
	s_surface target;
	make_frame_surface(width, height, shift, true_color, SHORT_ADDRESS(device->tool_data) + sizeof(s_picture_file) & k_physical_bits, &target);
	d3d_draw_scaled_copy(&target, front, scales[shift]);
	D3DResource_Release(front);
	// Wait for the chip to finish the copy before recording its time.
	d3d_wait_for_fence(g_current_device->time, k_wait_for_all);
	LARGE_INTEGER *times = (LARGE_INTEGER *)device->tool_data;
	QueryPerformanceCounter(times);
	times++;
	QueryPerformanceFrequency(times);
	((s_picture_file *)(times - 1))->frame = g_film_frame_count;
	// Round a file write up to whole sectors. Otherwise the tool takes the frame from memory.
	if (g_film_options & k_film_to_file)
	{
		dword bytes = ROUND_TO_SECTORS(g_film_frame_size);
		if (NtWriteFile(g_film_file, 0, 0, 0, &g_film_status, device->tool_data, bytes, &g_film_position) >= 0)
		{
			g_film_frame_count++;
			g_film_position.QuadPart += bytes;
		}
		return;
	}
	if (device->tool_command == 0)
	{
		wait_for_frame(device);
		g_film_frame_count++;
	}
}

// Uses the tool's interval during capture if the order specifies one.
// @retail 0x4015e0
void __stdcall d3d_film_before_swap()
{
	if ((g_current_device->tool_state & k_tool_films) && (g_film_options & k_film_interval) && g_film_saved_interval == k_no_interval)
	{
		g_film_saved_interval = g_render_states[_rs_interval];
		switch (g_film_options >> k_film_interval_shift & 7)
		{
		case 1:
			g_render_states[_rs_interval] = k_interval_one;
			break;
		case 2:
			g_render_states[_rs_interval] = k_interval_two;
			break;
		case 3:
			g_render_states[_rs_interval] = k_interval_three;
			break;
		case 4:
			g_render_states[_rs_interval] = k_interval_at_once;
			break;
		case 5:
			g_render_states[_rs_interval] = k_interval_at_once | k_interval_one;
			break;
		case 6:
			g_render_states[_rs_interval] = k_interval_at_once | k_interval_two;
			break;
		case 7:
			g_render_states[_rs_interval] = k_interval_at_once | k_interval_three;
			break;
		}
	}
}

struct s_order { dword options, milliseconds, flags, last; };      // what the last two are for is not known
CHECK_SIZE(s_order, 0x10);

struct s_bitmap_header       // the public BITMAPINFOHEADER; only its last member has another use
{
	dword bytes;
	dword width, height;
	word planes, bits;
	dword compression, image_bytes, dots_x, dots_y, colors, pitch;
};
CHECK_SIZE(s_bitmap_header, 0x28);

// Creates a film file for writing and requests `space` bytes. Returns false if the kernel does not make the file.
// The calls that set the length are unchecked.
__forceinline bool create_film_file(LARGE_INTEGER &space)
{
	OBJECT_ATTRIBUTES attributes;
	attributes.RootDirectory = 0;
	attributes.Attributes = OBJ_CASE_INSENSITIVE;
	attributes.ObjectName = &g_film_file_name;
	NTSTATUS status = NtCreateFile(&g_film_file, GENERIC_WRITE | SYNCHRONIZE | FILE_WRITE_ATTRIBUTES, &attributes, &g_film_status, &space, 0, 0,
		FILE_SUPERSEDE, FILE_NO_INTERMEDIATE_BUFFERING | FILE_NON_DIRECTORY_FILE);
	if (status < 0)
	{
		d3d_debug_print("createfile error - st=%08x\n", status);
		return false;
	}
	g_film_position.QuadPart = 0;
	SetFilePointerEx(g_film_file, space, 0, 0);
	SetEndOfFile(g_film_file);
	SetFilePointerEx(g_film_file, g_film_position, 0, 0);
	return true;
}

// Restores the title's interval and does what the tool has asked for: begin a film, end it, play it back, answer a question. Without a command, or
// after one to wait, takes or plays the next frame.
// To begin a film it reads the tool's order, calculates the size of a frame, takes memory for one, whose address replaces that of the order in
// `tool_data`, and makes the file if the order wants one. Without memory it answers k_tool_no_memory, and `tool_data` is null. If the file cannot be
// made, it answers k_tool_no_file and keeps the memory. In both cases no film begins.
// To play the film back, it closes the file and opens it again for reading. If that fails, it answers k_tool_no_file, and the device stays in the
// state k_tool_plays.
// @retail 0x401690
void __stdcall d3d_film_after_swap()
{
	OBJECT_ATTRIBUTES playback_attributes;
	s_device *device = g_current_device;
	if (g_film_saved_interval != k_no_interval && (device->tool_state & k_tool_films))
	{
		g_render_states[_rs_interval] = g_film_saved_interval;
		g_film_saved_interval = k_no_interval;
	}
	dword command = device->tool_command;
	switch (command & k_tool_command_mask)      // an answer that the tool has not taken away yet is none of these: then nothing is done
	{
	// ends the film: its memory goes, and its file is closed
	case k_tool_stop:
		if ((g_film_options & k_film_to_file) && g_film_file != 0)
		{
			// asks the kernel to delete the file when it is closed. Only the handle for playing was opened with the right to do that
			byte remove = 1;
			NtSetInformationFile(g_film_file, &g_film_status, &remove, 1, FileDispositionInformation);
			NtClose(g_film_file);
			g_film_file = 0;
		}
		device->tool_state &= ~(k_tool_films | k_tool_plays);
		device->tool_command = k_tool_stopped;
		if (device->tool_data != 0)
			free_memory(device->tool_data, _memory_film);
		device->tool_data = 0;
		break;
	case k_tool_start:
	{
		// begins a film: copies the order, which is in the memory of the tool
		const s_order *order = (s_order *)device->tool_data;
		dword options = order->options;
		dword flags = order->flags;
		dword milliseconds = order->milliseconds;
		dword last = order->last;
		g_film_options = options;
		g_film_order_flags = flags;
		g_film_order_last = last;
		g_film_saved_interval = k_no_interval;
		// how often a frame is taken
		LARGE_INTEGER frequency;
		QueryPerformanceFrequency(&frequency);
		g_film_interval = frequency.QuadPart * milliseconds / 1000;
		g_film_last_time = 0;
		// how large it is, and a header that says so to the tool
		s_surface *front = g_current_device->front_buffer;
		add_reference(front);
		dword shift = g_film_options & k_film_shift_mask;
		dword true_color = g_film_options & k_film_true_color;
		dword height = front->height();
		dword width = front->width();
		s_surface target;
		make_frame_surface(width, height, shift, true_color, 0, &target);
		dword bytes = d3d_surface_pitch(&target) * target.height() + sizeof(s_picture_file);
		s_bitmap_header header;
		header.bytes = sizeof(header);
		dword columns = target.width();
		header.width = columns;
		dword rows = target.height();
		header.height = rows;
		header.planes = 1;
		header.compression = 0;
		header.image_bytes = bytes;
		g_film_frame_size = bytes;
		header.dots_x = 0;
		header.bits = true_color != 0 ? 24 : 16;      // as in the original: the tool is told 24 bits for each pixel, but the frames have 32
		header.dots_y = 0;
		header.colors = 0;
		header.pitch = d3d_surface_pitch(&target);
		D3DResource_Release(front);
		// memory for one frame
		void *memory = allocate_memory(ROUND_TO_SECTORS(bytes), _memory_film);
		device->tool_data = memory;
		if (memory == 0)
		{
			device->tool_command = k_tool_no_memory;
			return;
		}
		*(s_bitmap_header *)memory = header;      // for the tool, which has to read it before the first frame: that one writes its times over it
		if (g_film_options & k_film_to_file)      // the file
		{
			LARGE_INTEGER space;
			g_film_file = INVALID_HANDLE_VALUE;
			if (!GetDiskFreeSpaceExA("t:", &space, 0, 0))      // as in the original it goes on: `space`, the size of the new file, is then what the stack holds
				d3d_debug_print("GetDiskFreeSpaceEx failed with %08x\n", GetLastError());
			if (space.QuadPart > k_largest_file)
				space.QuadPart = k_largest_file;
			if (!create_film_file(space))
			{
				device->tool_command = k_tool_no_file;
				return;
			}
		}
		device->tool_state |= k_tool_films;
		device->tool_command = k_tool_started;
		g_film_frame_count = 0;
		break;
	}
	case k_tool_wait:
		// Wait for the tool to clear its command, then handle a frame in this same call.
		while (command != 0)
		{
			Sleep(1);
			command = device->tool_command;
		}
		// falls through to the next case
	case 0:
		d3d_film_frame();
		break;
	case k_tool_question:
	{
		dword *data = (dword *)device->tool_data;
		g_film_question = data[0];
		switch (g_film_question)
		{
		case 1:      // which version is this
			sprintf(FROM_SHORT_ADDRESS(char, data[1]), "%s:%s", "1.00.5849.1", "Release");
			device->tool_command = k_tool_answer;
			break;
		default:
			device->tool_command = k_tool_no_answer;
			break;
		}
		break;
	}
	case k_tool_play:
	{
		// waits until the last frame is written, but for a second at most, and opens the file again, this time to read it from the start
		device->tool_state = device->tool_state & ~k_tool_films | k_tool_plays;
		if (WaitForSingleObject(g_film_file, k_file_wait_milliseconds) == WAIT_TIMEOUT)
		{
			d3d_debug_print("Wait for image write timed-out\n");
			if (g_film_frame_count > 0)
				g_film_frame_count--;
		}
		g_film_order_flags &= ~1;      // no later test here uses this bit
		NtClose(g_film_file);
		g_film_file = INVALID_HANDLE_VALUE;
		playback_attributes.RootDirectory = 0;
		playback_attributes.Attributes = OBJ_CASE_INSENSITIVE;
		playback_attributes.ObjectName = &g_film_file_name;
		NTSTATUS status = NtCreateFile(&g_film_file, GENERIC_READ | SYNCHRONIZE | DELETE, &playback_attributes, &g_film_status, 0, 0, 0, FILE_OPEN,
			FILE_NO_INTERMEDIATE_BUFFERING | FILE_SEQUENTIAL_ONLY);
		if (status < 0)
		{
			d3d_debug_print("Unable to re-open movie cache file, status=%08x\n", status);
			device->tool_command = k_tool_no_file;
			return;
		}
		g_film_position.QuadPart = 0;
		device->tool_command = k_tool_playing;
		break;
	}
	}
}
