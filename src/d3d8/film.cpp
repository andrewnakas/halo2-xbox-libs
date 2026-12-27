// Pictures and films of the game for a tool on another computer. The tool is not known; what it does is seen only here. It writes a command into
// `tool_command` of the device and an address into `tool_data`; the library looks there at each swap (d3d_film_after_swap, where to begin) and
// answers in `tool_command`. A frame is the front buffer, made smaller, behind a header of 64 bytes. It goes to the tool, which fetches it from
// memory, or into a file on the drive t:, which can be played back to the tool afterwards.
// @flags /O2 /Ob1 /Gz
#include "d3d8_lib.h"
#include <xboxkrnl/xboxkrnl.h>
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

// `tool_command`: the high byte, for errors with a number below. From the tool:
#define TOOL_START 0x21000000                 // begin a film; the data is an s_order
#define TOOL_STOP 0x23000000
#define TOOL_WAIT 0x28000000                  // stand still until the tool writes something else
#define TOOL_PLAY 0x29000000                  // send the frames of the file
#define TOOL_QUESTION 0x41000000              // the data: number of the question, where the answer goes
// to the tool:
#define TOOL_STARTED 0x22000000
#define TOOL_STOPPED 0x24000000
#define TOOL_NO_MEMORY 0x25000003
#define TOOL_NO_FILE 0x25000004
#define TOOL_FRAME 0x26000000                 // a frame is ready; the tool writes 0 when it has it
#define TOOL_PLAYING 0x2a000000
#define TOOL_ANSWER 0x43000000
#define TOOL_NO_ANSWER 0x44000004

// `tool_state`
#define TOOL_FILMS 0x10
#define TOOL_PLAYS 0x20

// g_film_options
#define FILM_SHIFT 3                          // the size: whole, a half, a quarter, an eighth
#define FILM_TRUE_COLOR 4                     // 32 bits for each pixel and not 16
#define FILM_INTERVAL 0x70                    // which interval the swaps get meanwhile, 0 = the title's
#define FILM_TO_FILE 0x80

#define SECTORS(bytes) ((bytes) + 0x1ff & ~0x1ff)      // files are read and written in units of 512 bytes
#define WAIT_TIMEOUT 0x102                    // of WaitForSingleObject
#define NO_INTERVAL 0xffffffff                // g_film_saved_interval

struct s_picture_file        // in front of each picture
{
	int64 time;              // clock and rate of QueryPerformanceCounter
	int64 frequency;
	dword unknown_10[2];
	long frame;              // its number; counts down when the film is played
	byte unknown_1c[0x40 - 0x1c];
};

extern dword g_film_frame_size;            // bytes of a frame
extern dword g_film_question;
extern IO_STATUS_BLOCK g_film_status;
extern dword g_film_order_flags;
extern dword g_film_saved_interval;            // the title's interval while the film has its own, or NO_INTERVAL
extern int64 g_film_last_time;            // when the last frame was taken
extern long g_film_frame_count;             // number of frames
extern int64 g_film_interval;            // ticks between frames
extern dword g_film_order_last;
extern LARGE_INTEGER g_film_position;    // where the next frame goes
extern void *g_film_file;            // the film
extern dword g_film_options;            // FILM_ bits, from the tool
extern OBJECT_STRING g_film_file_name;

// tells the tool that a frame is there and waits until it has it; after ten seconds the film ends
__forceinline void wait_for_frame(s_device *device)
{
	device->tool_command = TOOL_FRAME;
	dword i = 0;
	do
	{
		Sleep(1);
		if (i++ >= 10000)
		{
			device->tool_command = 0;
			device->tool_state &= ~TOOL_FILMS;
			g_film_frame_count--;
		}
	}
	while (device->tool_command == TOOL_FRAME);
}

// Takes a frame for the tool: draws the front buffer small into the tool's memory and writes it to the film, or reads the
// next one of the film.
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
	if (mode & TOOL_PLAYS)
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
	if (!(mode & TOOL_FILMS))
		return;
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
	if (g_film_options & FILM_TO_FILE)
	{
		if (WaitForSingleObject(g_film_file, 1000) == WAIT_TIMEOUT)
		{
			d3d_debug_print("Wait for image write timed-out\n");
			return;
		}
	}
	s_surface *front = g_current_device->front_buffer;
	add_reference(front);
	dword shift = g_film_options & FILM_SHIFT;
	dword true_color = g_film_options & FILM_TRUE_COLOR;
	dword height = front->height();
	dword width = front->width();
	s_surface target;
	d3d_make_surface_header(width >> shift, height >> shift, true_color != 0 ? FORMAT_LINEAR_X8R8G8B8 : FORMAT_LINEAR_X1R5G5B5,
		(dword)device->tool_data + sizeof(s_picture_file) & PHYSICAL_BITS, 0, &target);
	d3d_draw_scaled_copy(&target, front, scales[shift]);
	D3DResource_Release(front);
	d3d_wait_for_fence(g_current_device->time, WAIT_FOR_ALL);
	LARGE_INTEGER *times = (LARGE_INTEGER *)device->tool_data;
	QueryPerformanceCounter(times);
	times++;
	QueryPerformanceFrequency(times);
	((dword *)times)[4] = g_film_frame_count;      // `frame`
	if (g_film_options & FILM_TO_FILE)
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
	if ((g_current_device->tool_state & TOOL_FILMS) && (g_film_options & FILM_INTERVAL) && g_film_saved_interval == NO_INTERVAL)
	{
		g_film_saved_interval = g_render_states[RS_INTERVAL];
		switch (g_film_options >> 4 & 7)
		{
		case 1:
			g_render_states[RS_INTERVAL] = INTERVAL_ONE;
			break;
		case 2:
			g_render_states[RS_INTERVAL] = INTERVAL_TWO;
			break;
		case 3:
			g_render_states[RS_INTERVAL] = INTERVAL_FOUR;
			break;
		case 4:
			g_render_states[RS_INTERVAL] = INTERVAL_AT_ONCE;
			break;
		case 5:
			g_render_states[RS_INTERVAL] = INTERVAL_AT_ONCE | INTERVAL_ONE;
			break;
		case 6:
			g_render_states[RS_INTERVAL] = INTERVAL_AT_ONCE | INTERVAL_TWO;
			break;
		case 7:
			g_render_states[RS_INTERVAL] = INTERVAL_AT_ONCE | INTERVAL_FOUR;
			break;
		}
	}
}

#define LARGEST_FILE 0x40000000

// for NtCreateFile
#define CASE_INSENSITIVE 0x40
#define OPEN_EXISTING 1
#define SEQUENTIAL 4
#define UNBUFFERED 8
#define NOT_A_DIRECTORY 0x40

struct s_order { dword options, milliseconds, flags, last; };      // what the last two are for is not known

struct s_bitmap_header       // the public BITMAPINFOHEADER; only its last member has another use
{
	dword bytes;
	dword width, height;
	word planes, bits;
	dword compression, image_bytes, dots_x, dots_y, colors, pitch;
};

// Restores the title's interval and does what the tool has asked for: begin a film, end it, play it back, answer a question.
// Otherwise takes the next picture.
// @retail 0x401690
void __stdcall d3d_film_after_swap()
{
	OBJECT_ATTRIBUTES again;
	s_device *device = g_current_device;
	if (g_film_saved_interval != NO_INTERVAL && (device->tool_state & TOOL_FILMS))
	{
		g_render_states[RS_INTERVAL] = g_film_saved_interval;
		g_film_saved_interval = NO_INTERVAL;
	}
	dword command = device->tool_command;
	switch (command & 0xff000000)      // the order of the cases is the original's
	{
	case TOOL_STOP:
		if ((g_film_options & FILM_TO_FILE) && g_film_file != 0)
		{
			byte remove = 1;
			NtSetInformationFile(g_film_file, &g_film_status, &remove, 1, (FILE_INFORMATION_CLASS)13);      // the file is deleted when it is closed
			NtClose(g_film_file);
			g_film_file = 0;
		}
		device->tool_state &= ~(TOOL_FILMS | TOOL_PLAYS);
		device->tool_command = TOOL_STOPPED;
		if (device->tool_data != 0)
			XMemFreeDefault(device->tool_data, PHYSICAL_MEMORY_FREED);
		device->tool_data = 0;
		break;
	case TOOL_START:
	{
		const s_order *order = (s_order *)device->tool_data;
		dword options = order->options;
		dword flags = order->flags;
		dword milliseconds = order->milliseconds;
		dword last = order->last;
		g_film_options = options;
		g_film_order_flags = flags;
		g_film_order_last = last;
		g_film_saved_interval = NO_INTERVAL;
		LARGE_INTEGER frequency;
		QueryPerformanceFrequency(&frequency);
		g_film_interval = frequency.QuadPart * milliseconds / 1000;
		g_film_last_time = 0;
		s_surface *front = g_current_device->front_buffer;
		add_reference(front);
		dword shift = g_film_options & FILM_SHIFT;
		dword true_color = g_film_options & FILM_TRUE_COLOR;
		dword height = front->height();
		dword width = front->width();
		s_surface target;
		d3d_make_surface_header(width >> shift, height >> shift, true_color != 0 ? FORMAT_LINEAR_X8R8G8B8 : FORMAT_LINEAR_X1R5G5B5, 0, 0, &target);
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
		header.bits = true_color != 0 ? 24 : 16;      // as in the original: the frames have 32
		header.dots_y = 0;
		header.colors = 0;
		header.pitch = d3d_surface_pitch(&target);
		D3DResource_Release(front);
		const dword &size = SECTORS(bytes);      // a reference only for the compiler
		void *memory = XMemAllocDefault(size, FILM_MEMORY);
		device->tool_data = memory;
		if (memory == 0)
		{
			device->tool_command = TOOL_NO_MEMORY;
			return;
		}
		*(s_bitmap_header *)memory = header;      // only for the start; the first frame writes over it
		if (g_film_options & FILM_TO_FILE)
		{
			LARGE_INTEGER space;
			g_film_file = (void *)-1;
			if (!GetDiskFreeSpaceExA("t:", &space, 0, 0))
				d3d_debug_print("GetDiskFreeSpaceEx failed with %08x\n", GetLastError());
			if (space.QuadPart > LARGEST_FILE)
				space.QuadPart = LARGEST_FILE;
			OBJECT_ATTRIBUTES attributes;
			attributes.RootDirectory = 0;
			attributes.Attributes = CASE_INSENSITIVE;
			attributes.ObjectName = &g_film_file_name;
			// makes it new
			NTSTATUS status = NtCreateFile(&g_film_file, 0x40100100, &attributes, &g_film_status, &space, 0, 0, 0, UNBUFFERED | NOT_A_DIRECTORY);
			if (status < 0)
			{
				d3d_debug_print("createfile error - st=%08x\n", status);
				device->tool_command = TOOL_NO_FILE;
				return;
			}
			g_film_position.QuadPart = 0;
			SetFilePointerEx(g_film_file, space, 0, 0);
			SetEndOfFile(g_film_file);
			SetFilePointerEx(g_film_file, g_film_position, 0, 0);
		}
		device->tool_state |= TOOL_FILMS;
		device->tool_command = TOOL_STARTED;
		g_film_frame_count = 0;
		break;
	}
	case TOOL_WAIT:
		while (command != 0)
		{
			Sleep(1);
			command = device->tool_command;
		}
	case 0:
		d3d_film_frame();
		break;
	case TOOL_QUESTION:
	{
		dword *data = (dword *)device->tool_data;
		g_film_question = data[0];
		switch (g_film_question)
		{
		case 1:      // which version is this
			sprintf((char *)data[1], "%s:%s", "1.00.5849.1", "Release");
			device->tool_command = TOOL_ANSWER;
			break;
		default:
			device->tool_command = TOOL_NO_ANSWER;
			break;
		}
		break;
	}
	case TOOL_PLAY:
	{
		device->tool_state = device->tool_state & ~TOOL_FILMS | TOOL_PLAYS;
		if (WaitForSingleObject(g_film_file, 1000) == WAIT_TIMEOUT)
		{
			d3d_debug_print("Wait for image write timed-out\n");
			if (g_film_frame_count > 0)
				g_film_frame_count--;
		}
		g_film_order_flags &= ~1;      // nothing here reads it
		NtClose(g_film_file);
		g_film_file = (void *)-1;
		again.RootDirectory = 0;
		again.Attributes = CASE_INSENSITIVE;
		again.ObjectName = &g_film_file_name;
		NTSTATUS status = NtCreateFile(&g_film_file, 0x80110000, &again, &g_film_status, 0, 0, 0, OPEN_EXISTING, UNBUFFERED | SEQUENTIAL);
		if (status < 0)
		{
			d3d_debug_print("Unable to re-open movie cache file, status=%08x\n", status);
			device->tool_command = TOOL_NO_FILE;
			return;
		}
		g_film_position.QuadPart = 0;
		device->tool_command = TOOL_PLAYING;
		break;
	}
	}
}
