// gpu_write handles register writes. Writing CHANNEL_PUT lets run_push_buffer read commands up to that address.
// Follow step to execute and draw for the methods that need a reply. The chip logs commands without rendering pixels.
#include <string.h>
#include "graphics_chip.h"

enum
{
	// Register offsets in bytes. See include/d3d8_miniport.h and include/d3d8_lib.h.
	INTERRUPTS = 0x100, INTERRUPTS_ON = 0x140,
	FIFO_INTERRUPTS = 0x2100, FIFO_HANDLES = 0x2210,
	QUEUE_STATUS = 0x3214, RUNOUT_STATUS = 0x2400, QUEUE_PUT = 0x3240, QUEUE_GET = 0x3244,
	OVERLAY_INTERRUPTS = 0x8100,
	TIMER_INTERRUPTS = 0x9100, TIMER_ON = 0x9140, TIME_LOW = 0x9400, TIME_HIGH = 0x9410, ALARM = 0x9420,
	WRITE_BUFFER = 0x100410,
	ENGINE_INTERRUPTS = 0x400100, ENGINE_SOURCE = 0x400108, ENGINE_STATUS = 0x400700, TRAPPED_METHOD = 0x400704, TRAPPED_VALUE = 0x400708,
	PICTURE_LEFT = 0x40071c, MARK = 0x400b10, CLEAR_COLOR = 0x40186c, CLEAR_DEPTH = 0x401a88,
	DISPLAY_INTERRUPTS = 0x600100, DISPLAY_ON = 0x600140,
	DISPLAY_INDEX = 0x6013d4, DISPLAY_DATA = 0x6013d5,             // the VGA registers of the display, one byte each
	CHANNEL_PUT = 0x800040, CHANNEL_GET = 0x800044,
	// bits in them
	k_empty = 0x10, k_flush = 0x10000, k_one_picture = 2, k_engine_error = 0x100000, k_source_notify = 1, k_source_data = 2, k_source_method = 0x40,
	k_queue_no_object = 1, k_queue_no_command = 0x1000,
	// kinds of objects: drawing, and the one that keeps the mark of the last fence
	k_kelvin = 0x97, k_pattern = 0x44,
	k_software_command = 0x100,                                   // the method NO_OPERATION, with a value
	k_begin = 0x17fc, k_last_primitive = 10,                      // the method that begins with triangles or another kind of figure
	k_no_method = 0x1ffc,                                         // the last place for one, which stands for all that the object does not have
	k_retrace_time = 16683350,                                    // nanoseconds from one retrace to the next, at 59.94 hertz
};

// The interrupts of the units, each with its bit in INTERRUPTS.
static const struct { uint32_t place, bit; } k_units[] = { { FIFO_INTERRUPTS, 0x100 }, { ENGINE_INTERRUPTS, 0x1000 }, { OVERLAY_INTERRUPTS, 0x10000 },
	{ TIMER_INTERRUPTS, 0x100000 }, { DISPLAY_INTERRUPTS, 0x1000000 } };
// Simulated startup values for PCI device and revision, 64 MB of memory and the NVPLL, MPLL and VPLL clock registers.
static const struct { uint32_t place, value; } k_startup_registers[] = { { 0x1800, 0x02a010de }, { 0x1808, 0xa1 }, { 0x10020c, 64 << 20 }, { 0x680500, 0x00011c01 },
	{ 0x680504, 0x0001c60d }, { 0x680508, 0x0001e304 } };

#define COUNT(array) (sizeof(array) / sizeof((array)[0]))
#define REGISTER(place) gpu->registers[(place) >> 2]

static void give_up(s_gpu *gpu, const char *why)
{
	if (gpu->trouble == 0)
		gpu->trouble = why;
}

static uint32_t *memory_at(s_gpu *gpu, uint32_t physical) { return (uint32_t *)(gpu->memory + (physical & 0x3fffffc)); }

void gpu_start(s_gpu *gpu)
{
	uint32_t i;

	gpu->pictures = 1;
	for (i = 0; i < COUNT(k_startup_registers); i++)
		REGISTER(k_startup_registers[i].place) = k_startup_registers[i].value;
}

uint32_t gpu_size(void) { return sizeof(s_gpu); }

// ---- the objects in the instance memory

// Finds the object with this handle by the table that the driver has made. Returns its three dwords.
static const uint32_t *find_object(s_gpu *gpu, uint32_t handle)
{
	static const uint32_t k_none[3] = { 0, 0, 0 };
	const uint32_t *entry = (const uint32_t *)(gpu->instance + (REGISTER(FIFO_HANDLES) & 0x1f0) * 256);
	uint32_t i;

	for (i = 0; i < 512; i++, entry += 2)
		if (entry[0] == handle && (entry[1] & 0x80000000))
			return (const uint32_t *)(gpu->instance + (entry[1] & 0xffff) * 16);
	give_up(gpu, "there is no object with this handle for the chip");
	return k_none;
}

uint32_t gpu_kind_of(s_gpu *gpu, uint32_t handle) { return find_object(gpu, handle)[0] & 0xff; }

// Returns the physical address of the memory that an object stands for.
static uint32_t memory_of(s_gpu *gpu, uint32_t handle)
{
	const uint32_t *object = find_object(gpu, handle);

	return (object[2] & 0xfffff000) + (object[0] >> 20);
}

// ---- interrupts

static uint32_t interrupts(s_gpu *gpu)
{
	uint32_t bits = 0, i;

	for (i = 0; i < COUNT(k_units); i++)
		if (REGISTER(k_units[i].place) != 0)
			bits |= k_units[i].bit;
	return bits;
}

static void run_push_buffer(s_gpu *gpu, uint32_t word_limit);

uint32_t gpu_interrupts(s_gpu *gpu) { return REGISTER(INTERRUPTS_ON) != 0 && interrupts(gpu) != 0; }

// Interrupts the processor, if the driver has not switched that off. The chip stands still until the driver is done.
static void ask_for_processor(s_gpu *gpu)
{
	if (gpu_interrupts(gpu))
	{
		uint32_t before = gpu->running;

		gpu->running = 1;
		gpu->interrupt();
		gpu->running = before;
		if (gpu->pace == 0)
			run_push_buffer(gpu, 0);
	}
}

void gpu_raise(s_gpu *gpu, uint32_t place, uint32_t bits)
{
	REGISTER(place) |= bits;
	ask_for_processor(gpu);
}

// ---- the push buffer

// Stops the engine and tells the driver at which method. source: why.
static void stop_engine(s_gpu *gpu, uint32_t source, uint32_t method, uint32_t value)
{
	gpu->stopped = 1;
	REGISTER(TRAPPED_METHOD) = method;
	REGISTER(TRAPPED_VALUE) = value;
	REGISTER(ENGINE_SOURCE) = source;
	gpu_raise(gpu, ENGINE_INTERRUPTS, k_engine_error);
}

// Stops the queue, which feeds the engine, and tells the driver.
static void stop_queue(s_gpu *gpu, uint32_t bits)
{
	gpu->stopped = 1;
	gpu_raise(gpu, FIFO_INTERRUPTS, bits);
}

// Carries out the few methods of the object for drawing to which the chip has to answer.
static void draw(s_gpu *gpu, uint32_t method, uint32_t value)
{
	uint32_t *report;

	switch (method)
	{
	case k_software_command:
		if (value != 0)
			stop_engine(gpu, k_source_notify, method, value);
		break;
	case k_begin:
		if (value > k_last_primitive && gpu->reports_errors)
			stop_engine(gpu, k_source_data, method, value);
		break;
	case k_no_method:
		if (gpu->reports_errors)
			stop_engine(gpu, k_source_method, method, value);
		break;
	// the pictures: which one is shown, which one is drawn, how many there are
	case 0x120: gpu->read_picture = value; break;
	case 0x124: gpu->write_picture = value; break;
	case 0x128: gpu->pictures = value; break;
	case 0x12c: gpu->write_picture = (gpu->write_picture + 1) % gpu->pictures; break;
	case 0x130: gpu->stalled = gpu->read_picture == gpu->write_picture; break;
	case 0x1a4: gpu->fence_memory = value; break;
	case 0x1a8: gpu->report_memory = value; break;
	case 0x1d6c: gpu->fence_place = value; break;
	case 0x1d70:                                                  // a fence
		*memory_at(gpu, memory_of(gpu, gpu->fence_memory) + gpu->fence_place) = value;
		break;
	// the values for clearing; software commands have their arguments there
	case 0x1d8c: REGISTER(CLEAR_DEPTH) = value; break;
	case 0x1d90: REGISTER(CLEAR_COLOR) = value; break;
	case 0x1810:                                                  // DRAW_ARRAYS
		gpu->vertices += (value >> 24) + 1;
		break;
	case 0x17d0:                                                  // a report: the time, and the number of visible pixels, here a made-up one
		gpu->time += 1000;
		report = memory_at(gpu, memory_of(gpu, gpu->report_memory) + (value & 0xffffff));
		report[0] = (uint32_t)gpu->time;
		report[1] = (uint32_t)(gpu->time >> 32);
		report[2] = gpu->vertices * 100;
		report[3] = 0;
		break;
	}
}

static void execute(s_gpu *gpu, uint32_t method, uint32_t value)
{
	uint32_t kind = gpu->objects[gpu->subchannel];

	if (method == 0)
		gpu->objects[gpu->subchannel] = gpu_kind_of(gpu, value);
	else if (kind == k_pattern && method == 0x310)
		REGISTER(MARK) = value;
	else if (kind == k_kelvin)
		draw(gpu, method, value);
}

// Reads one dword of the push buffer: a value of the present command, a jump, or the head of the next command.
static void step(s_gpu *gpu, uint32_t word)
{
	if (gpu->left != 0)
	{
		uint32_t method = gpu->method;

		gpu->get += 4;
		gpu->left--;
		if (!gpu->repeated)
			gpu->method += 4;
		gpu->tell(k_gpu_value, word, 0, 0);
		execute(gpu, method, word);
	}
	else if ((word & 3) == 1)
	{
		gpu->tell(k_gpu_jump, word - 1, 0, 0);
		gpu->get = word - 1;
	}
	else if ((word & 0xa0030003) != 0)
	{
		if (gpu->reports_errors)
			stop_queue(gpu, k_queue_no_command);                  // the driver has the chip go on behind it
		else
			give_up(gpu, "a dword in the push buffer is no command");
	}
	else
	{
		gpu->get += 4;
		gpu->left = word >> 18 & 0x7ff;
		gpu->repeated = word >> 30 & 1;
		gpu->subchannel = word >> 13 & 7;
		gpu->method = word & 0x1ffc;
		gpu->tell(k_gpu_command, gpu->objects[gpu->subchannel], gpu->method, gpu->left << 1 | gpu->repeated);
		if (gpu->objects[gpu->subchannel] == 0 && gpu->method != 0 && gpu->reports_errors)
			stop_queue(gpu, k_queue_no_object);
	}
}

static int is_idle(const s_gpu *gpu) { return gpu->get == gpu->put && gpu->left == 0; }

// Read up to word_limit dwords. Zero lets the chip run until it catches up or has to wait.
static void run_push_buffer(s_gpu *gpu, uint32_t word_limit)
{
	uint32_t count = 0;

	if (gpu->running)                                             // the driver works for the chip just now
		return;
	gpu->running = 1;
	while (!is_idle(gpu) && !gpu->stalled && !gpu->stopped && gpu->trouble == 0 && (!word_limit || count < word_limit))
	{
		if (gpu->get == gpu->put)
			give_up(gpu, "the push buffer ends within a command");
		else
			step(gpu, *memory_at(gpu, gpu->get));
		if (++count > 4000000)
			give_up(gpu, "the push buffer goes in circles");
	}
	gpu->running = 0;
}

// ---- time

void gpu_go_on(s_gpu *gpu, uint32_t nanoseconds) { gpu->time += nanoseconds; }

void gpu_retrace(s_gpu *gpu)
{
	gpu->retraces++;
	if (gpu->wait == 0)
		gpu->time += k_retrace_time;
	gpu->tell(k_gpu_retrace, 0, 0, 0);
	if (REGISTER(DISPLAY_ON) != 0)
		REGISTER(DISPLAY_INTERRUPTS) = 1;
	if (REGISTER(TIMER_ON) != 0 && REGISTER(ALARM) <= (uint32_t)gpu->time)
		REGISTER(TIMER_INTERRUPTS) = 1;
	ask_for_processor(gpu);
}

// If the read pointer stays put, call the wait function or retrace on every second such look.
void gpu_pass_time(s_gpu *gpu)
{
	uint32_t previous_get = gpu->get;

	gpu->time += 1000;
	if (gpu->running)
		return;
	run_push_buffer(gpu, gpu->pace);
	if (gpu->get != previous_get)
		return;
	if (gpu->wait != 0)
		gpu->wait();
	else if (++gpu->looks % 2 == 0)
		gpu_retrace(gpu);
}

void gpu_finish(s_gpu *gpu)
{
	uint32_t get, left;

	do
	{
		get = gpu->get;
		left = gpu->left;
		run_push_buffer(gpu, 0);
	}
	while (!is_idle(gpu) && !gpu->stalled && !gpu->stopped && (gpu->get != get || gpu->left != left));
}

// ---- the registers

static uint32_t value_of(s_gpu *gpu, uint32_t place)
{
	switch (place)
	{
	case INTERRUPTS: return interrupts(gpu);
	case RUNOUT_STATUS: return k_empty;
	case QUEUE_STATUS: return is_idle(gpu) ? k_empty : 0;
	case QUEUE_PUT:
	case CHANNEL_PUT: return gpu->put;
	case QUEUE_GET:
	case CHANNEL_GET: return gpu->get;
	case ENGINE_STATUS: return !gpu->stopped && !is_idle(gpu);    // while it is stopped the driver works on the registers of the engine
	case TIME_LOW: return (uint32_t)(gpu->time += 100);
	case TIME_HIGH: return (uint32_t)((gpu->time += 100) >> 32);
	}
	return REGISTER(place);
}

// Whoever looks how far the chip is gives it time to go on.
static int tells_how_far(uint32_t place)
{
	return place == CHANNEL_GET || place == QUEUE_PUT || place == QUEUE_STATUS || place == ENGINE_STATUS || place == MARK;
}

uint32_t gpu_read(s_gpu *gpu, uint32_t place, uint32_t size)
{
	uint32_t value;

	if (tells_how_far(place))
		gpu_pass_time(gpu);
	if (place == DISPLAY_DATA)
		return gpu->display[REGISTER(DISPLAY_INDEX) & 0xff];
	value = value_of(gpu, place & ~3u) >> 8 * (place & 3);
	return size == 4 ? value : value & ((1u << 8 * size) - 1);
}

// Puts a value into a register, which may be only a part of a dword.
static void write_register(s_gpu *gpu, uint32_t place, uint32_t size, uint32_t value)
{
	memcpy((uint8_t *)gpu->registers + place, &value, size);
}

void gpu_write(s_gpu *gpu, uint32_t place, uint32_t size, uint32_t value)
{
	uint32_t i;

	gpu->tell(k_gpu_register, place, value, size);
	for (i = 0; i < COUNT(k_units); i++)
		if (place == k_units[i].place)                            // a 1 takes the interrupt away
		{
			REGISTER(place) &= ~value;
			if (REGISTER(ENGINE_INTERRUPTS) == 0 && REGISTER(FIFO_INTERRUPTS) == 0)
				gpu->stopped = 0;
			return;
		}
	switch (place)
	{
	case DISPLAY_DATA:
		gpu->display[REGISTER(DISPLAY_INDEX) & 0xff] = (uint8_t)value;
		return;
	case QUEUE_GET:
		gpu->get = value;
		return;
	case QUEUE_PUT:
	case CHANNEL_PUT:
		gpu->put = value;
		if (place == CHANNEL_PUT)
			run_push_buffer(gpu, gpu->pace);
		return;
	case WRITE_BUFFER:
		value &= ~k_flush;                                        // is done at once
		break;
	case PICTURE_LEFT:
		if (value & k_one_picture)
		{
			value &= ~k_one_picture;
			gpu->flips++;
			gpu->read_picture = (gpu->read_picture + 1) % gpu->pictures;
			if (gpu->read_picture != gpu->write_picture)
				gpu->stalled = 0;
		}
		break;
	}
	write_register(gpu, place, size, value);
	if (place == INTERRUPTS_ON && value != 0)
		ask_for_processor(gpu);
}
