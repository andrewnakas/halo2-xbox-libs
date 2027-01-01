// The driver of the graphics chip, below Direct3D: the chip's registers and objects, and the inline functions that several files of the driver use.
// The driver's own data is s_miniport in d3d8_lib.h.
//
// The chip's units, whose names begin the names of their registers:
//   PMC      the whole chip: which units are on, which of them interrupts       PGRAPH   the graphics engine, which draws
//   PBUS     the bus                                                             PCRTC    the display: address of the picture, retrace
//   PFIFO    the queue: it fetches commands from the push buffer                 PRMCIO   the display's old VGA registers, through an index
//   PVIDEO   the video overlay, set up but not used to draw                     PRAMDAC  clocks and output
//   PTIMER   the clock, in nanoseconds, with an alarm                            PRMDIO   the gamma table
//   PFB      the memory controller, with the tiles                               PRAMIN   the instance memory: objects and states of channels
//
// Names and numbers of the registers are those of public documents (nouveau, envytools, xemu, nxdk). A register that has none there stays a number.
#pragma once
#include "d3d8_lib.h"
#include <xboxkrnl/xboxkrnl.h>
#undef min
#undef max

#define NV_PMC_INTR_0 0x100
#define NV_PMC_INTR_EN_0 0x140
#define NV_PMC_ENABLE 0x200
// The chip's PCI configuration space, whose layout is that of the PCI standard, is seen from register 0x1800 on
#define NV_PBUS_PCI_NV_0 0x1800                 // manufacturer and device
#define NV_PBUS_PCI_NV_1 0x1804                 // command and status
#define NV_PBUS_PCI_NV_2 0x1808                 // revision
#define k_pbus_pci_latency 0x180c               // in its second byte how long the chip may keep the bus ..
#define k_longest_pci_latency 0xf800            // .. the highest value there: 248 clocks of the bus
#define k_pbus_pci_rom 0x1830                   // address of the chip's ROM, 0 = none
#define k_pbus_pci_own 0x184c                   // the chip's own; what it does is not known. s_miniport::start uses its PCI number, k_pci_own
#define k_pci_own (k_pbus_pci_own - NV_PBUS_PCI_NV_0)
#define NV_PFIFO_DELAY_0 0x2040
#define NV_PFIFO_DMA_TIMESLICE 0x2044
#define NV_PFIFO_TIMESLICE 0x204c
#define NV_PFIFO_CACHE_ERROR 0x2080
#define NV_PFIFO_INTR_0 0x2100
#define NV_PFIFO_INTR_EN_0 0x2140
#define NV_PFIFO_RAMHT 0x2210
#define NV_PFIFO_RAMFC 0x2214
#define NV_PFIFO_RUNOUT_STATUS 0x2400
#define NV_PFIFO_RUNOUT_PUT 0x2410
#define NV_PFIFO_RUNOUT_GET 0x2420
#define NV_PFIFO_CACHES 0x2500
#define NV_PFIFO_MODE 0x2504
#define NV_PFIFO_DMA 0x2508
#define NV_PFIFO_SIZE 0x250c
#define NV_PFIFO_CACHE0_PUSH0 0x3000
#define NV_PFIFO_CACHE0_PULL0 0x3050
#define NV_PFIFO_CACHE0_HASH 0x3058
#define NV_PFIFO_CACHE1_PUSH0 0x3200
#define NV_PFIFO_CACHE1_PUSH1 0x3204
#define NV_PFIFO_CACHE1_PUT 0x3210
#define NV_PFIFO_CACHE1_STATUS 0x3214
#define NV_PFIFO_CACHE1_DMA_PUSH 0x3220
#define NV_PFIFO_CACHE1_DMA_FETCH 0x3224
#define NV_PFIFO_CACHE1_DMA_STATE 0x3228
#define NV_PFIFO_CACHE1_DMA_INSTANCE 0x322c
#define NV_PFIFO_CACHE1_DMA_CTL 0x3230
#define NV_PFIFO_CACHE1_DMA_PUT 0x3240
#define NV_PFIFO_CACHE1_DMA_GET 0x3244
#define NV_PFIFO_CACHE1_REF 0x3248
#define NV_PFIFO_CACHE1_DMA_SUBROUTINE 0x324c
#define NV_PFIFO_CACHE1_PULL0 0x3250
#define NV_PFIFO_CACHE1_PULL1 0x3254
#define NV_PFIFO_CACHE1_HASH 0x3258
#define NV_PFIFO_CACHE1_ACQUIRE_TIMEOUT 0x3260
#define NV_PFIFO_CACHE1_ACQUIRE_TIMESTAMP 0x3264
#define NV_PFIFO_CACHE1_ACQUIRE_VALUE 0x3268
#define NV_PFIFO_CACHE1_SEMAPHORE 0x326c
#define NV_PFIFO_CACHE1_GET 0x3270
#define NV_PFIFO_CACHE1_ENGINE 0x3280
#define NV_PVIDEO_INTR 0x8100
#define NV_PVIDEO_LUMINANCE 0x8910
#define NV_PVIDEO_CHROMINANCE 0x8918
#define NV_PVIDEO_SIZE_IN 0x8928
#define NV_PVIDEO_POINT_IN 0x8930
#define NV_PVIDEO_DS_DX 0x8938
#define NV_PVIDEO_DT_DY 0x8940
#define NV_PTIMER_INTR_0 0x9100
#define NV_PTIMER_INTR_EN_0 0x9140
#define NV_PTIMER_NUMERATOR 0x9200
#define NV_PTIMER_DENOMINATOR 0x9210
#define NV_PTIMER_TIME_0 0x9400
#define NV_PTIMER_TIME_1 0x9410
#define NV_PTIMER_ALARM_0 0x9420
#define NV_PFB_CFG0 0x100200
#define NV_PFB_CFG1 0x100204
#define NV_PFB_CSTATUS 0x10020c
#define NV_PFB_TILE 0x100240
#define NV_PFB_TILE_LIMIT 0x100244
#define NV_PFB_TILE_PITCH 0x100248
#define NV_PFB_ZCOMP 0x100300
#define NV_PGRAPH_DEBUG_0 0x400080
#define NV_PGRAPH_DEBUG_1 0x400084
#define NV_PGRAPH_DEBUG_3 0x40008c
#define NV_PGRAPH_DEBUG_4 0x400090
#define NV_PGRAPH_INTR 0x400100
#define NV_PGRAPH_NSOURCE 0x400108
#define NV_PGRAPH_INTR_EN 0x400140
#define NV_PGRAPH_CTX_CONTROL 0x400144
#define NV_PGRAPH_CTX_USER 0x400148
#define NV_PGRAPH_CTX_SWITCH1 0x40014c
#define NV_PGRAPH_CTX_SWITCH2 0x400150
#define NV_PGRAPH_CTX_SWITCH3 0x400154
#define NV_PGRAPH_CTX_SWITCH4 0x400158
#define NV_PGRAPH_STATUS 0x400700
#define NV_PGRAPH_TRAPPED_ADDR 0x400704
#define NV_PGRAPH_TRAPPED_DATA_LOW 0x400708
#define NV_PGRAPH_INCREMENT 0x40071c
#define NV_PGRAPH_FIFO 0x400720
#define NV_PGRAPH_RDI_INDEX 0x400750
#define NV_PGRAPH_RDI_DATA 0x400754
#define NV_PGRAPH_CHANNEL_CTX_TABLE 0x400780
#define NV_PGRAPH_CHANNEL_CTX_POINTER 0x400784
#define NV_PGRAPH_CHANNEL_CTX_TRIGGER 0x400788
#define NV_PGRAPH_TILE 0x400900
#define NV_PGRAPH_TILE_LIMIT 0x400904
#define NV_PGRAPH_TILE_PITCH 0x400908
#define NV_PGRAPH_ZCOMP 0x400980
#define NV_PGRAPH_CFG0 0x4009a4
#define NV_PGRAPH_CFG1 0x4009a8
#define NV_PGRAPH_COLORCLEARVALUE 0x40186c
#define NV_PGRAPH_ZSTENCILCLEARVALUE 0x401a88
#define NV_PCRTC_INTR_0 0x600100
#define NV_PCRTC_INTR_EN_0 0x600140
#define NV_PCRTC_START 0x600800
#define NV_PCRTC_CONFIG 0x600804
#define NV_PRMCIO_CRX 0x6013d4
#define NV_PRMCIO_CR 0x6013d5
#define NV_PRAMDAC_NVPLL_COEFF 0x680500
#define NV_PRAMDAC_MPLL_COEFF 0x680504
#define NV_PRAMDAC_VPLL_COEFF 0x680508
#define NV_PRMDIO_WRITE_MODE_ADDRESS 0x6813c8
#define NV_PRMDIO_PALETTE_DATA 0x6813c9
#define NV_PRAMIN 0x700000

// bits of the registers
#define NV_PMC_INTR_0_PFIFO 0x100
#define NV_PMC_INTR_0_PGRAPH 0x1000
#define NV_PMC_INTR_0_PVIDEO 0x10000
#define NV_PMC_INTR_0_PTIMER 0x100000
#define NV_PMC_INTR_0_PCRTC 0x1000000         // the retrace
#define NV_PMC_ENABLE_PGRAPH 0x1000
#define NV_PFIFO_RAMHT_SEARCH_128 0x3000000
#define NV_PFIFO_INTR_0_CACHE_ERROR 1
#define NV_PFIFO_INTR_0_RUNOUT 0x10
#define NV_PFIFO_INTR_0_RUNOUT_OVERFLOW 0x100
#define NV_PFIFO_INTR_0_DMA_PUSHER 0x1000
#define NV_PFIFO_INTR_0_DMA_PT 0x10000
#define NV_PFIFO_INTR_0_SEMAPHORE 0x100000
#define NV_PFIFO_INTR_0_ACQUIRE_TIMEOUT 0x1000000
#define NV_PFIFO_CACHE1_PUSH1_CHID 0x1f
#define NV_PFIFO_CACHE1_PUSH1_MODE_DMA 0x100
#define NV_PFIFO_CACHE1_DMA_PUSH_STATE 0x10   // it is reading just now
#define NV_PFIFO_CACHE1_DMA_PUSH_STATUS 0x1000    // it was stopped by an error
#define NV_PFIFO_CACHE1_PULL0_HASH_BUSY 0x1000    // it is looking up a handle just now
#define k_low_mark 0x10                         // of NV_PFIFO_CACHE1_STATUS and NV_PFIFO_RUNOUT_STATUS: empty
#define NV_PGRAPH_INTR_NOTIFY 1
#define NV_PGRAPH_INTR_CONTEXT_SWITCH 0x1000
#define NV_PGRAPH_INTR_ERROR 0x100000
#define NV_PGRAPH_NSOURCE_ILLEGAL_MTHD 0x40
#define NV_PGRAPH_TRAPPED_ADDR_MTHD 0x1ffc
#define NV_PGRAPH_INCREMENT_READ_3D 2         // one more picture has left the display: it ends NV097_FLIP_STALL
#define NV_PGRAPH_CHANNEL_CTX_TRIGGER_READ_IN 1
#define NV_PGRAPH_CHANNEL_CTX_TRIGGER_WRITE_OUT 2
#define NV_PGRAPH_CTX_CONTROL_DEVICE 0x10000000
#define NV_PGRAPH_CTX_CONTROL_CHID 0x10000    // it has a channel
#define NV_PGRAPH_CTX_CONTROL_TIME 0x100

// a register of the engine without a public name: this value goes in when the engine has no channel, and two other bits are taken out when it gets
// one
#define k_pgraph_channel_state 0x400764
#define k_channel_state_none 0x8000000

// NV_PGRAPH_RDI_INDEX and .._DATA reach memory inside the graphics engine: part in the high half, place in the low one. The engine has copies of the
// memory controller's settings there
#define k_rdi_cfg0 0xea0000
#define k_rdi_cfg1 0xea0004
#define k_rdi_zcomp_offset 0xea000c
#define RDI_ENTRY(index, start) ((index) * 4 + (start) & 0x1ffc | 0xea0000)      // of a table that begins at `start`, 4 bytes for each entry
#define RDI_TILE(index) RDI_ENTRY(index, 0x10)
#define RDI_TILE_LIMIT(index) RDI_ENTRY(index, 0x30)
#define RDI_TILE_PITCH(index) RDI_ENTRY(index, 0x50)
#define RDI_ZCOMP(index) RDI_ENTRY(index, 0x90)

// tiles: one more setting for compressed depth, in the memory controller and in the engine. The names are ours
#define k_pfb_zcomp_offset 0x100324
#define k_pgraph_zcomp_offset 0x4009a0
#define k_tile_registers 16                     // bytes from a register of one tile to the same register of the next, in both units
#define k_tile_valid 1
#define k_tile_bank 2
#define k_zcomp_valid 0x80000000

// `display_mode`: which kind of mode it is, as the list of modes shows
#define k_display_kind 0xc0000000
#define k_display_60_hertz 0
#define k_display_50_hertz 0x40000000
#define k_display_high_definition 0x80000000    // the fourth kind is VGA

#define k_queue_no_channel 1                    // the queue is switched to this channel, which has no user, when it has none

#define k_crystal_rate 16666666                 // hertz: the crystal from which the chip makes its clocks

// two places inside the engine that switch the noise for DXT1 textures, for NV_PGRAPH_RDI_INDEX
#define k_rdi_noise 0xe00050
#define k_rdi_noise_2 0xdf0008

#define k_field_port 0x80c0                     // a port of the console: bit 5 tells which half picture is shown

// the kinds of objects in the chip (classes), by their public names
#define NV_DMA_FROM_MEMORY 2                  // memory objects: the chip reads there ..
#define NV_DMA_TO_MEMORY 3                    // .. or writes ..
#define NV_DMA_IN_MEMORY 0x3d                 // .. or both
#define NV_DMA_PAGE_TABLE 0x1000              // their first dword: kind, these bits, the lowest 12 bits of the address in the highest ones
#define NV_DMA_PAGE_ENTRY 0x2000
#define NV_DMA_FLAGS_MAPPING_COHERENCY 0x8000
#define NV_DMA_TARGET_PCI 0x20000
#define NV_DMA_TARGET_AGP 0x30000
#define NV012_CONTEXT_BETA 0x12
#define NV019_CONTEXT_CLIP_RECTANGLE 0x19
#define NV01_NULL 0x30
#define NV039_MEMORY_TO_MEMORY_FORMAT 0x39
#define NV043_CONTEXT_ROP 0x43
#define NV044_CONTEXT_PATTERN 0x44
#define NV057_CONTEXT_COLOR_KEY 0x57
#define NV062_CONTEXT_SURFACES_2D 0x62
#define NV072_CONTEXT_BETA4 0x72
#define NV097_KELVIN_PRIMITIVE 0x97
#define NV09F_IMAGE_BLIT 0x9f

#define k_instance_memory_size 0x5000           // bytes: 20 KB, the last ones of the memory
#define k_last_of_memory (k_highest_address - k_instance_memory_size)     // the last byte in front of them, of 128 MB
#define k_channel_state_size 0x37f0             // the state of a channel in the graphics engine
#define k_kelvin_object_size 0x330              // the 3-D object, all others have 16 bytes
#define INSTANCE(bytes) ((bytes) >> 4)          // instance memory is counted in 16 bytes
#define k_engine_memory 0                       // `engine` of an object: it describes memory ..
#define k_engine_graphics 1                     // .. or belongs to the graphics engine
#define k_handle_entry_size 8                   // bytes of an entry in the table of handles
#define k_handle_table_size (512 * k_handle_entry_size)
#define k_fifo_context_size 64                  // bytes of an s_fifo_context
#define k_fifo_contexts_2_size 32               // bytes of the second part of these contexts, for all channels
#define k_context_table_size 128                // bytes: where the contexts of the graphics engine's channels are
#define k_fifo_channels 2                       // there is room for this many channels: 0, and k_queue_no_channel

// The state of a channel in the queue, as the chip keeps it in instance memory while another channel has the queue: the NV_PFIFO_CACHE1_ registers of
// these names, see s_miniport::switch_fifo_channel
struct s_fifo_context
{
	volatile dword put, get;               // DMA_PUT and DMA_GET: how far the push buffer is written and read
	volatile dword reference;              // REF
	volatile dword instance;               // DMA_INSTANCE: the memory object of the push buffer, address in instance memory / 16
	volatile dword state;                  // DMA_STATE: the command that is being read
	volatile dword fetch;                  // DMA_FETCH, see s_miniport::open_fifo_channel
	volatile dword engine;
	volatile dword pull;                   // PULL1
	volatile dword acquire_value, acquire_time, acquire_timeout;      // ACQUIRE_VALUE, .._TIMESTAMP, .._TIMEOUT
	volatile dword semaphore;
	volatile dword subroutine;             // DMA_SUBROUTINE
	dword unused_34[3];                    // open_fifo_channel clears the whole context
};
CHECK_SIZE(s_fifo_context, k_fifo_context_size);

// the second dword of an entry in the table of handles: channel in the bits from 24 to 30, engine from 16 on, then the address of the object / 16
#define k_handle_valid 0x80000000

#define k_chip_address 0xfd000000               // where the console has the chip's registers
#define k_chip_bus 1                            // its place among the PCI devices: bus and slot
#define k_chip_slot 0
#define k_chip_interrupt 3                      // its interrupt line

// Stands for a register of the graphics chip, by its byte offset.
#define REGISTER(base, offset) (*(volatile dword *)((byte *)(base) + (offset)))
#define REGISTER8(base, offset) (*(volatile byte *)((byte *)(base) + (offset)))

// Reads a register.
__forceinline dword read_register(const void *base, dword offset)
{
	return REGISTER(base, offset);
}

// Reads a register of one byte.
__forceinline byte read_register8(const void *base, dword offset)
{
	return REGISTER8(base, offset);
}

// Call the two functions above, with any pointer to the registers.
#define READ(base, offset) read_register((void *)(base), offset)
#define READ8(base, offset) read_register8((void *)(base), offset)

// Writes a register, or a member that the interrupt reads.
__forceinline void set_register(volatile dword *place, dword value) { *place = value; }

// Writes a register, by its byte offset. s_miniport::stop and handle_timer write to REGISTER themselves, only for the compiler
// (docs/STEERED.md).
#define WRITE(base, offset, value) set_register(&REGISTER(base, offset), value)

void __stdcall d3d_split_address(dword address, dword *base, dword *place, dword agp);
byte __stdcall d3d_handle_interrupt(void *interrupt, s_miniport *miniport);
void __stdcall d3d_handle_deferred(void *call, s_miniport *miniport, void *argument_1, void *argument_2);
dword __stdcall d3d_handle_fifo(s_miniport *miniport);
void __stdcall d3d_shut_down(void **routine);
void __stdcall d3d_stop_on_error(dword type, dword source, dword method, dword data);

// Returns the time on the chip's clock, in nanoseconds. As in the original, the high half is read twice, but the first value is thrown away and
// not compared: if the low half runs over between the last two reads (it does so every 4.29 seconds), the result is 2 to the power of 32 too large
__forceinline qword chip_time(s_registers *registers)
{
	LARGE_INTEGER time;
	time.HighPart = REGISTER(registers, NV_PTIMER_TIME_1);
	time.LowPart = REGISTER(registers, NV_PTIMER_TIME_0);
	time.HighPart = REGISTER(registers, NV_PTIMER_TIME_1);
	return time.QuadPart;
}

extern dword g_video_settings;     // what the kernel says about cable, region and allowed modes (k_mode_ bits), 0 = not asked yet
extern dword g_shown_picture;      // the address of the last picture that show_picture got; for a second half picture the display begins above it

// Waits until the chip has emptied its queue. Calls the functions for interrupts itself meanwhile, because the chip may need them to go on.
__forceinline void drain(s_miniport *miniport, s_registers *registers)
{
	while (!(REGISTER8(registers, NV_PFIFO_CACHE1_STATUS) & k_low_mark) || !(REGISTER8(registers, NV_PFIFO_RUNOUT_STATUS) & k_low_mark)
		|| (REGISTER8(registers, NV_PFIFO_CACHE1_DMA_PUSH) & NV_PFIFO_CACHE1_DMA_PUSH_STATE))
	{
		d3d_handle_fifo(miniport);
		if (REGISTER(registers, NV_PGRAPH_INTR) != 0)
			miniport->handle_graphics();
		if (REGISTER(registers, NV_PMC_INTR_0) & NV_PMC_INTR_0_PCRTC)
			miniport->handle_retrace();
	}
}
