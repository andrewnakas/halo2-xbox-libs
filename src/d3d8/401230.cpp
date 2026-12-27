// Direct3D: pictures and films for a tool on another computer: commands in the device's debug words, frames copied small and written to a file.
// @flags /O2 /Ob1 /Gz
#include "d3d8_lib.h"
#include <xboxkrnl/xboxkrnl.h>
#undef min
#undef max

void __cdecl function_403320(const char *text, ...);
void __stdcall function_2d6426(dword milliseconds);
void __stdcall function_4011e0(dword width, dword height, dword format, dword data, dword pitch, s_surface *surface);
void __stdcall function_3f9f00(s_surface *target, s_surface *texture, float scale);
extern "C" dword __stdcall WaitForSingleObject(void *object, dword milliseconds);
extern "C" int __stdcall QueryPerformanceCounter(LARGE_INTEGER *value);
extern "C" int __stdcall QueryPerformanceFrequency(LARGE_INTEGER *value);
extern "C" int __stdcall GetDiskFreeSpaceExA(const char *path, LARGE_INTEGER *available, LARGE_INTEGER *total, LARGE_INTEGER *free);
extern "C" dword __stdcall GetLastError();
extern "C" int __stdcall SetFilePointerEx(void *file, LARGE_INTEGER distance, LARGE_INTEGER *position, dword method);
extern "C" int __stdcall SetEndOfFile(void *file);
extern "C" int __cdecl sprintf(char *text, const char *format, ...);

struct s_picture_file        // in front of each picture
{
	int64 time;
	int64 frequency;
	long frame;
	dword unknown_14;
	long next_frame;
	byte unknown_1c[0x40 - 0x1c];
};

extern dword data_408654;            // bytes of a frame
extern dword data_408658;
extern IO_STATUS_BLOCK data_40865c;
extern dword data_408664;
extern dword data_408668;            // the presentation interval before the capture, or -1
extern int64 data_408670;            // when the last frame was taken
extern long data_408678;             // number of frames
extern int64 data_408680;            // ticks between frames
extern dword data_408688;
extern LARGE_INTEGER data_408690;    // where the next frame goes
extern void *data_408698;            // the film
extern dword data_40869c;            // what is wanted: size in the low bits, 16 bits a pixel, interval, film
extern OBJECT_STRING data_475d78;

// a frame taken by the other side
__forceinline void wait_for_frame(s_device *device)
{
	device->field_8d4 = 0x26000000;
	dword i = 0;
	do
	{
		function_2d6426(1);
		if (i++ >= 10000)
		{
			device->field_8d4 = 0;
			device->field_8d8 &= ~0x10;
			data_408678--;
		}
	}
	while (device->field_8d4 == 0x26000000);
}

void __stdcall function_401230()
{
	s_device *device = data_407488;
	float scales[4];
	dword mode = device->field_8d8;
	scales[0] = 1.0f;
	scales[1] = 2.0f;
	scales[2] = 4.0f;
	scales[3] = 8.0f;
	if (mode & 0x20)
	{
		dword bytes = data_408654 + 0x1ff & ~0x1ff;
		NTSTATUS status = NtReadFile(data_408698, 0, 0, 0, &data_40865c, *(void **)device->unknown_8dc, bytes, &data_408690);
		long *frame = &((s_picture_file *)*(void **)device->unknown_8dc)->next_frame;
		if (status < 0)
			*frame = 0;
		else
		{
			if (WaitForSingleObject(data_408698, 1000) == 0x102)
			{
				function_403320("Wait for image read timed-out\n");
				return;
			}
			data_408690.QuadPart += bytes;
			data_408678--;
			*frame = data_408678;
		}
		if (device->field_8d4 == 0)
			wait_for_frame(device);
		return;
	}
	if (!(mode & 0x10))
		return;
	if (data_408670 != 0)
	{
		LARGE_INTEGER now;
		QueryPerformanceCounter(&now);
		if (now.QuadPart - data_408670 < data_408680)
			return;
		data_408670 = now.QuadPart;
	}
	else
		QueryPerformanceCounter((LARGE_INTEGER *)&data_408670);
	if (data_40869c & 0x80)
	{
		if (WaitForSingleObject(data_408698, 1000) == 0x102)
		{
			function_403320("Wait for image write timed-out\n");
			return;
		}
	}
	s_surface *front = data_407488->front_buffer;
	add_reference(front);
	dword shift = data_40869c & 3;
	dword narrow = data_40869c & 4;
	dword height = front->height();
	dword width = front->width();
	s_surface target;
	function_4011e0(width >> shift, height >> shift, narrow != 0 ? 0x1e : 0x1c, *(dword *)device->unknown_8dc + 0x40 & 0xfffffff, 0, &target);
	function_3f9f00(&target, front, scales[shift]);
	function_3fb640(front);
	function_3fa970(data_407488->time, 2);
	LARGE_INTEGER *times = *(LARGE_INTEGER **)device->unknown_8dc;
	QueryPerformanceCounter(times);
	times++;
	QueryPerformanceFrequency(times);
	((dword *)times)[4] = data_408678;
	if (data_40869c & 0x80)
	{
		dword bytes = data_408654 + 0x1ff & ~0x1ff;
		if (NtWriteFile(data_408698, 0, 0, 0, &data_40865c, *(void **)device->unknown_8dc, bytes, &data_408690) >= 0)
		{
			data_408678++;
			data_408690.QuadPart += bytes;
		}
		return;
	}
	if (device->field_8d4 == 0)
	{
		wait_for_frame(device);
		data_408678++;
	}
}

void __stdcall function_4015e0()
{
	if ((data_407488->field_8d8 & 0x10) && (data_40869c & 0x70) && data_408668 == 0xffffffff)
	{
		data_408668 = data_407498[127];
		switch (data_40869c >> 4 & 7)
		{
		case 1:
			data_407498[127] = 1;
			break;
		case 2:
			data_407498[127] = 2;
			break;
		case 3:
			data_407498[127] = 4;
			break;
		case 4:
			data_407498[127] = 0x80000000;
			break;
		case 5:
			data_407498[127] = 0x80000001;
			break;
		case 6:
			data_407498[127] = 0x80000002;
			break;
		case 7:
			data_407498[127] = 0x80000004;
			break;
		}
	}
}

struct s_command { dword wanted, milliseconds, field_8, field_c; };

struct s_bitmap_header
{
	dword bytes;
	dword width, height;
	word planes, bits;
	dword compression, image_bytes, field_18, field_1c, field_20, pitch;
};

// does what the other computer asks for
__forceinline dword width_of(const s_surface *surface) { return surface->width(); }
__forceinline dword height_of(const s_surface *surface) { return surface->height(); }
void __stdcall function_401690()
{
	OBJECT_ATTRIBUTES again;
	s_device *device = data_407488;
	if (data_408668 != 0xffffffff && (device->field_8d8 & 0x10))
	{
		data_407498[127] = data_408668;
		data_408668 = 0xffffffff;
	}
	dword command = device->field_8d4;
	switch (command & 0xff000000)
	{
	case 0x23000000:
		if ((data_40869c & 0x80) && data_408698 != 0)
		{
			byte remove = 1;
			NtSetInformationFile(data_408698, &data_40865c, &remove, 1, (FILE_INFORMATION_CLASS)13);
			NtClose(data_408698);
			data_408698 = 0;
		}
		device->field_8d8 &= ~0x30;
		device->field_8d4 = 0x24000000;
		if (*(void **)device->unknown_8dc != 0)
			XMemFreeDefault(*(void **)device->unknown_8dc, 0xa1800000);
		*(void **)device->unknown_8dc = 0;
		break;
	case 0x21000000:
	{
		const s_command *order = *(s_command **)device->unknown_8dc;
		dword wanted = order->wanted;
		dword value_8 = order->field_8;
		dword milliseconds = order->milliseconds;
		dword value_c = order->field_c;
		data_40869c = wanted;
		data_408664 = value_8;
		data_408688 = value_c;
		data_408668 = 0xffffffff;
		LARGE_INTEGER frequency;
		QueryPerformanceFrequency(&frequency);
		data_408680 = frequency.QuadPart * milliseconds / 1000;
		data_408670 = 0;
		s_surface *front = data_407488->front_buffer;
		add_reference(front);
		dword shift = data_40869c & 3;
		dword narrow = data_40869c & 4;
		dword height = front->height();
		dword width = front->width();
		s_surface target;
		function_4011e0(width >> shift, height >> shift, narrow != 0 ? 0x1e : 0x1c, 0, 0, &target);
		dword bytes = function_3f7600(&target) * target.height() + 0x40;
		s_bitmap_header header;
		header.bytes = 0x28;
		dword columns = target.width();
		header.width = columns;
		dword rows = target.height();
		header.height = rows;
		header.planes = 1;
		header.compression = 0;
		header.image_bytes = bytes;
		data_408654 = bytes;
		header.field_18 = 0;
		header.bits = narrow != 0 ? 24 : 16;
		header.field_1c = 0;
		header.field_20 = 0;
		header.pitch = function_3f7600(&target);
		function_3fb640(front);
		const dword &size = bytes + 0x1ff & ~0x1ff;
		void *memory = XMemAllocDefault(size, 0xae800000);
		*(void **)device->unknown_8dc = memory;
		if (memory == 0)
		{
			device->field_8d4 = 0x25000003;
			return;
		}
		*(s_bitmap_header *)memory = header;
		if (data_40869c & 0x80)
		{
			LARGE_INTEGER space;
			data_408698 = (void *)-1;
			if (!GetDiskFreeSpaceExA("t:", &space, 0, 0))
				function_403320("GetDiskFreeSpaceEx failed with %08x\n", GetLastError());
			if (space.QuadPart > 0x40000000)
				space.QuadPart = 0x40000000;
			OBJECT_ATTRIBUTES attributes;
			attributes.RootDirectory = 0;
			attributes.Attributes = 0x40;
			attributes.ObjectName = &data_475d78;
			NTSTATUS status = NtCreateFile(&data_408698, 0x40100100, &attributes, &data_40865c, &space, 0, 0, 0, 0x48);
			if (status < 0)
			{
				function_403320("createfile error - st=%08x\n", status);
				device->field_8d4 = 0x25000004;
				return;
			}
			data_408690.QuadPart = 0;
			SetFilePointerEx(data_408698, space, 0, 0);
			SetEndOfFile(data_408698);
			SetFilePointerEx(data_408698, data_408690, 0, 0);
		}
		device->field_8d8 |= 0x10;
		device->field_8d4 = 0x22000000;
		data_408678 = 0;
		break;
	}
	case 0x28000000:
		while (command != 0)
		{
			function_2d6426(1);
			command = device->field_8d4;
		}
	case 0:
		function_401230();
		break;
	case 0x41000000:
	{
		dword *data = *(dword **)device->unknown_8dc;
		data_408658 = data[0];
		switch (data_408658)
		{
		case 1:
			sprintf((char *)data[1], "%s:%s", "1.00.5849.1", "Release");
			device->field_8d4 = 0x43000000;
			break;
		default:
			device->field_8d4 = 0x44000004;
			break;
		}
		break;
	}
	case 0x29000000:
	{
		device->field_8d8 = device->field_8d8 & ~0x10 | 0x20;
		if (WaitForSingleObject(data_408698, 1000) == 0x102)
		{
			function_403320("Wait for image write timed-out\n");
			if (data_408678 > 0)
				data_408678--;
		}
		data_408664 &= ~1;
		NtClose(data_408698);
		data_408698 = (void *)-1;
		again.RootDirectory = 0;
		again.Attributes = 0x40;
		again.ObjectName = &data_475d78;
		NTSTATUS status = NtCreateFile(&data_408698, 0x80110000, &again, &data_40865c, 0, 0, 0, 1, 0xc);
		if (status < 0)
		{
			function_403320("Unable to re-open movie cache file, status=%08x\n", status);
			device->field_8d4 = 0x25000004;
			return;
		}
		data_408690.QuadPart = 0;
		device->field_8d4 = 0x2a000000;
		break;
	}
	}
}
