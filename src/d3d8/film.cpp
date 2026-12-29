// Makes pictures and films of the game for a tool on another computer. Begin with d3d_film_after_swap. The tool is not known; what it does is seen
// only here. It writes a command into `tool_command` of the device and an address into `tool_data`; the library looks there at each swap and answers
// in `tool_command`. A frame is the front buffer, whole or made smaller, behind a header of 64 bytes. It goes to the tool, which fetches it from
// memory, or into a file on the drive t:, which can be played back to the tool afterwards.
// @flags /O2 /Ob1 /Gz
#include "d3d8_lib.h"
#include <xboxkrnl/xboxkrnl.h>
#include "layout_checks.h"
#undef min
#undef max

void __cdecl d3d_debug_print(const char *text, ...);
void __stdcall Sleep(dword milliseconds);
void __stdcall d3d_make_surface_header(dword width, dword height, dword format, dword data, dword pitch, s_surface *surface);
void __stdcall d3d_draw_scaled_copy(s_surface *target, s_surface *texture, float scale);
extern "C" dword __stdcall WaitForSingleObject(void *object, dword milliseconds);
extern "C" int __stdcall QueryPerformanceCounter(LARGE_INTEGER *value);
extern "C" int __stdcall QueryPerformanceFrequency(LARGE_INTEGER *value);
extern "C" int __stdcall GetDiskFreeSpaceExA(const char *path, LARGE_INTEGER *available, LARGE_INTEGER *total, LARGE_INTEGER *free);
extern "C" dword __stdcall GetLastError();
extern "C" int __stdcall SetFilePointerEx(void *file, LARGE_INTEGER distance, LARGE_INTEGER *position, dword method);
extern "C" int __stdcall SetEndOfFile(void *file);
extern "C" int __cdecl sprintf(char *text, const char *format, ...);

// `tool_command`: the high byte, for errors with a number below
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
#define k_film_shift 3                          // the size: whole, a half, a quarter, an eighth
#define k_film_true_color 4                     // 32 bits for each pixel and not 16
#define k_film_interval 0x70                    // which interval the swaps get meanwhile, 0 = the title's
#define k_film_to_file 0x80

#define SECTORS(bytes) ((bytes) + 0x1ff & ~0x1ff)      // files are read and written in units of 512 bytes
#define WAIT_TIMEOUT 0x102                    // of WaitForSingleObject
#define k_no_interval 0xffffffff                // g_film_saved_interval

struct s_picture_file        // in front of each picture
{
	int64 time;              // clock and rate of QueryPerformanceCounter
	int64 frequency;
	dword unknown_10[2];
	long frame;              // its number; counts down when the film is played
	byte unknown_1c[0x40 - 0x1c];
};
CHECK_SIZE(s_picture_file, 0x40);

extern dword g_film_frame_size;          // bytes of a frame, header and picture
extern dword g_film_question;            // the last one of the tool
extern IO_STATUS_BLOCK g_film_status;
extern dword g_film_order_flags;         // `flags` of the last order
extern dword g_film_saved_interval;      // the title's interval while the film has its own, or k_no_interval
extern int64 g_film_last_time;           // when the last frame was taken, on the clock of QueryPerformanceCounter; 0 = none yet
extern long g_film_frame_count;          // frames that were taken; while the film is played, those that are left
extern int64 g_film_interval;            // from one frame to the next, on the same clock
extern dword g_film_order_last;          // `last` of the last order
extern LARGE_INTEGER g_film_position;    // where in the file the next frame is written or read
extern void *g_film_file;                // the file, k_no_file or null
extern dword g_film_options;             // k_film_ bits, from the tool
extern OBJECT_STRING g_film_file_name;

// Tells the tool that a frame is there and waits until it has it. After 10,001 waits of a millisecond it gives up: it takes the command back, ends a
// film that is being made, and takes one off the number of frames, because the caller counts this one all the same. While a film is played, the
// caller has counted already; then the next frame gets a number that is lower by two.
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
// file is still busy with the last frame after a second, this one is left out, and the next is due only after another interval. A frame of the film
// that cannot be read has the number 0; one that takes longer than a second is read again at the next swap.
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
		dword bytes = SECTORS(g_film_frame_size);
		NTSTATUS status = NtReadFile(g_film_file, 0, 0, 0, &g_film_status, device->tool_data, bytes, &g_film_position);
		long *frame = &((s_picture_file *)device->tool_data)->frame;
		if (status < 0)
			*frame = 0;
		else
		{
			if (WaitForSingleObject(g_film_file, 1000) == WAIT_TIMEOUT)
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
	// is it time for the next frame, and is the file ready?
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
		if (WaitForSingleObject(g_film_file, 1000) == WAIT_TIMEOUT)
		{
			d3d_debug_print("Wait for image write timed-out\n");
			return;
		}
	}
	// draw it behind the header, and fill in the header
	s_surface *front = g_current_device->front_buffer;
	add_reference(front);
	dword shift = g_film_options & k_film_shift;
	dword true_color = g_film_options & k_film_true_color;
	dword height = front->height();
	dword width = front->width();
	s_surface target;
	d3d_make_surface_header(width >> shift, height >> shift, true_color != 0 ? k_format_linear_x8r8g8b8 : k_format_linear_x1r5g5b5,
		(dword)device->tool_data + sizeof(s_picture_file) & k_physical_bits, 0, &target);
	d3d_draw_scaled_copy(&target, front, scales[shift]);
	D3DResource_Release(front);
	d3d_wait_for_fence(g_current_device->time, k_wait_for_all);
	LARGE_INTEGER *times = (LARGE_INTEGER *)device->tool_data;
	QueryPerformanceCounter(times);
	times++;
	QueryPerformanceFrequency(times);
	((s_picture_file *)(times - 1))->frame = g_film_frame_count;
	if (g_film_options & k_film_to_file)
	{
		dword bytes = SECTORS(g_film_frame_size);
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

// Exchanges the presentation interval for the tool's while a film is made.
// @retail 0x4015e0
void __stdcall d3d_film_before_swap()
{
	if ((g_current_device->tool_state & k_tool_films) && (g_film_options & k_film_interval) && g_film_saved_interval == k_no_interval)
	{
		g_film_saved_interval = g_render_states[_rs_interval];
		switch (g_film_options >> 4 & 7)
		{
		case 1:
			g_render_states[_rs_interval] = k_interval_one;
			break;
		case 2:
			g_render_states[_rs_interval] = k_interval_two;
			break;
		case 3:
			g_render_states[_rs_interval] = k_interval_four;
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
			g_render_states[_rs_interval] = k_interval_at_once | k_interval_four;
			break;
		}
	}
}

#define k_largest_file 0x40000000

#define k_no_file ((void *)-1)                   // g_film_file before a file is opened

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

// Restores the title's interval and does what the tool has asked for: begin a film, end it, play it back, answer a question. Without a command, or
// after one to wait, takes or plays the next frame. To begin a film it reads the tool's order, calculates the size of a frame, takes memory for one,
// whose address replaces that of the order in `tool_data`, and makes the file if the order wants one. To play it back, it closes the file and opens
// it again for reading.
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
	switch (command & k_tool_command_mask)      // the order of the cases is the original's
	{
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
			XMemFreeDefault(device->tool_data, k_physical_memory_freed);
		device->tool_data = 0;
		break;
	case k_tool_start:
	{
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
		dword shift = g_film_options & k_film_shift;
		dword true_color = g_film_options & k_film_true_color;
		dword height = front->height();
		dword width = front->width();
		s_surface target;
		d3d_make_surface_header(width >> shift, height >> shift, true_color != 0 ? k_format_linear_x8r8g8b8 : k_format_linear_x1r5g5b5, 0, 0, &target);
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
		header.bits = true_color != 0 ? 24 : 16;      // as in the original: with true color the frames have 32
		header.dots_y = 0;
		header.colors = 0;
		header.pitch = d3d_surface_pitch(&target);
		D3DResource_Release(front);
		// memory for one frame
		const dword &size = SECTORS(bytes);      // a reference only for the compiler
		void *memory = XMemAllocDefault(size, k_film_memory);
		device->tool_data = memory;
		if (memory == 0)
		{
			device->tool_command = k_tool_no_memory;
			return;
		}
		*(s_bitmap_header *)memory = header;      // only for the start; the first frame writes over it
		if (g_film_options & k_film_to_file)      // the file
		{
			LARGE_INTEGER space;
			g_film_file = k_no_file;
			if (!GetDiskFreeSpaceExA("t:", &space, 0, 0))      // as in the original: it goes on, and `space` is what the stack holds
				d3d_debug_print("GetDiskFreeSpaceEx failed with %08x\n", GetLastError());
			if (space.QuadPart > k_largest_file)
				space.QuadPart = k_largest_file;
			OBJECT_ATTRIBUTES attributes;
			attributes.RootDirectory = 0;
			attributes.Attributes = OBJ_CASE_INSENSITIVE;
			attributes.ObjectName = &g_film_file_name;
			// makes it new, for writing; `space` bytes, at most k_largest_file, are set aside for it at once
			NTSTATUS status = NtCreateFile(&g_film_file, GENERIC_WRITE | SYNCHRONIZE | FILE_WRITE_ATTRIBUTES, &attributes, &g_film_status, &space, 0, 0,
				FILE_SUPERSEDE, FILE_NO_INTERMEDIATE_BUFFERING | FILE_NON_DIRECTORY_FILE);
			if (status < 0)
			{
				d3d_debug_print("createfile error - st=%08x\n", status);
				device->tool_command = k_tool_no_file;
				return;
			}
			g_film_position.QuadPart = 0;
			SetFilePointerEx(g_film_file, space, 0, 0);
			SetEndOfFile(g_film_file);
			SetFilePointerEx(g_film_file, g_film_position, 0, 0);
		}
		device->tool_state |= k_tool_films;
		device->tool_command = k_tool_started;
		g_film_frame_count = 0;
		break;
	}
	case k_tool_wait:
		while (command != 0)
		{
			Sleep(1);
			command = device->tool_command;
		}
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
			sprintf((char *)data[1], "%s:%s", "1.00.5849.1", "Release");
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
		device->tool_state = device->tool_state & ~k_tool_films | k_tool_plays;
		if (WaitForSingleObject(g_film_file, 1000) == WAIT_TIMEOUT)
		{
			d3d_debug_print("Wait for image write timed-out\n");
			if (g_film_frame_count > 0)
				g_film_frame_count--;
		}
		g_film_order_flags &= ~1;      // nothing here reads it
		NtClose(g_film_file);
		g_film_file = k_no_file;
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
