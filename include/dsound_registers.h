// The registers of the audio processor and of the codec's bus master, as far as the library shows what they do. All names of the
// audio processor's registers are made up for this source; those of the bus master are the public ones of the AC'97 standard.
#pragma once

// A register by its name, or by its number if nothing shows what it does: APU(VOICE_PITCH), APU_AT(0x1104).
#define APU_BASE 0xfe800000
#define APU_AT(offset) (*(volatile dword *)(APU_BASE + (offset)))
#define APU(name) APU_AT(APU_##name)

// ---- interrupts, and the front end: the part that carries out what is written to the voice registers below. When it meets a command
// ---- that it leaves to the library, a method, it stops ("traps") and raises an interrupt

#define APU_INTERRUPTS              0x1000    // k_interrupt_ bits; a bit that is written is cleared
#define APU_INTERRUPTS_ENABLED      0x1004    // bit 0 = all
#define APU_FRONT_END               0x1100    // k_front_end_ bits
#define APU_SCRATCH_LAST_PAGE_2     0x1148    // always the same as APU_SCRATCH_LAST_PAGE
#define APU_NOTIFICATIONS_ADDRESS   0x115c
#define APU_TRAPPED_METHOD          0x1300    // the method at which the front end has stopped, and the value that was written
#define APU_TRAPPED_VALUE           0x1304
#define APU_MARK_ADDRESS            0x1324    // where the processor writes a mark, see c_processor::wait_for_marks
#define APU_MARK_VALUE              0x1334
#define APU_HOLD                    0x1510    // bit 0 is set while the two registers of a mark are written, and at the shutdown

#define k_interrupt_any               0x01
#define k_interrupt_encoder           0x08      // the encoder's processor has stopped
#define k_interrupt_front_end         0x10      // the front end has stopped at a method
#define k_interrupt_voices            0x40      // notifications of voices were written

#define k_front_end_stopped           0x80
#define k_front_end_state             0xe0      // 0 = it works
#define k_front_end_on                0x1007
#define k_front_end_trapped           0xf00     // all four bits: stopped at a method for the library
#define k_method_voice_ended          0x8000    // in APU_TRAPPED_METHOD; the value is the number of the voice

// ---- the tables in memory

#define APU_RUN                     0x2000    // k_run_on, k_run_on_2 and k_run_low_bits
#define APU_VOICES_ADDRESS          0x202c
#define APU_PAGES_ADDRESS           0x2030    // page table of the voices
#define APU_PIECES_ADDRESS          0x2034    // the pieces of the streams
#define APU_EFFECTS_PAGES_ADDRESS   0x2040    // page tables of the two signal processors and of their scratch memory
#define APU_SCRATCH_PAGES_ADDRESS   0x2044
#define APU_ENCODER_PAGES_ADDRESS   0x2048
#define APU_RING_PAGES_ADDRESS      0x204c
#define APU_LIST_TOP                0x2054    // of the first list of voices; three registers for each of the three lists
#define APU_LIST_CURRENT            0x2058
#define APU_LIST_NEXT               0x205c
#define APU_LIST_STRIDE             0xc       // bytes from a register of one list to the same one of the next
#define APU_EFFECTS_PAGE_COUNT      0x20d4
#define APU_SCRATCH_LAST_PAGE       0x20d8
#define APU_ENCODER_PAGE_COUNT      0x20dc
#define APU_RING_LAST_PAGE          0x20e0

#define k_run_on                      0x08      // voices and effects are processed
#define k_run_on_2                    0x10      // a second bit that also counts as running; what sets it apart does not show here
#define k_run_low_bits                0x07

// ---- the rings between the signal processors and memory: up to four each

#define APU_EFFECTS_RING_START      0x3024
#define APU_EFFECTS_RING_END        0x3028
#define APU_EFFECTS_RING_POSITION   0x302c
#define APU_OUTPUT_RING_START       0x4024
#define APU_OUTPUT_RING_END         0x4028
#define APU_OUTPUT_RING_POSITION    0x402c
#define APU_RING_STRIDE             0x10      // bytes from a register of one ring to the same one of the next

// ---- the queue of the front end. Whoever writes to these registers must first wait until the queue has room

#define APU_QUEUE_ROOM              0x20010   // free bytes; a write takes four
#define k_queue_size                  0x80
#define APU_ASK_NOTIFICATION        0x20104   // the processor writes notification 0 when it comes to this
#define APU_VOICES_ON               0x2010c   // 0 = the lists of voices are passed over
#define APU_VOICE_PLACE             0x20120   // after which voice the next voice comes: its number, or PLACE_AT_HEAD
// The head of a list of voices: the list stands in bits 16 and 17 as its number in e_list plus 1, because 0 there means a place after a voice.
#define PLACE_AT_HEAD(list)         (((list) + 1) << 16 & 0x30000 | k_voice_number_none)
#define APU_VOICE_START             0x20124   // this one and the next three take the number of a voice in the low half
#define APU_VOICE_STOP              0x20128
#define APU_VOICE_RELEASE           0x2012c
#define APU_VOICE_PAUSE             0x20140
#define APU_HEAD_FILTER             0x20160   // the head filter that APU_HEAD_FILTER_VALUES stand for
#define APU_PIECE                   0x20190   // the first of the 64 pieces that APU_PIECE_ADDRESS and APU_PIECE_FORMAT stand for:
#define k_piece_window_mask           0x3fffc0  // these bits of a piece's number,
#define k_piece_slot_mask             0x3f      // and the bits that choose one of the 64
#define APU_MIXBIN_HEADROOM         0x20200   // 32 registers
#define APU_HEADROOM_32             0x20280
#define k_headroom_mask               7         // the bits that count in these 33
#define APU_SPACE_MIXBINS           0x202c0   // the four mix bins of voices in space, a byte each
#define APU_VOICE                   0x202f8   // the voice that the registers below stand for
#define APU_VOICE_LOCK              0x202fc   // 1 = the processor leaves the voice alone while its registers are changed
#define APU_VOICE_MIXBINS           0x20300   // the first six mix bins, five bits each
#define APU_VOICE_FORMAT            0x20304   // k_format_ bits
#define APU_VOICE_ENVELOPE_2_ATTACK 0x20308
#define APU_VOICE_ENVELOPE_2_DECAY  0x2030c
#define APU_VOICE_ENVELOPE_ATTACK   0x20310
#define APU_VOICE_ENVELOPE_DECAY    0x20314
#define APU_VOICE_MODES             0x20318   // release of the first envelope, kind of the filter
#define APU_VOICE_HEAD_FILTER       0x2031c   // number of the head filter to go over to
#define APU_VOICE_PART_0            0x20320   // the list of pieces of a stream's first part, and how many they are
#define APU_VOICE_LFO_DELAY         0x20350
#define APU_VOICE_PART_1            0x2035c
#define APU_VOICE_VOLUMES_0         0x20360   // the volumes in the eight mix bins, 12 bits each
#define APU_VOICE_VOLUMES_1         0x20364
#define APU_VOICE_VOLUMES_2         0x20368
#define APU_VOICE_LFO_DELTA         0x2036c
#define APU_VOICE_LFO_AMOUNT        0x20370
#define APU_VOICE_FILTER_0          0x20374
#define APU_VOICE_FILTER_1          0x20378
#define APU_VOICE_PITCH             0x2037c   // in the high half
#define APU_VOICE_SAMPLES           0x203a0   // where the samples are: page of the table << 12, and the offset in it
#define APU_VOICE_LOOP_START        0x203a4   // this one and the next two in samples
#define APU_VOICE_POSITION          0x203d8
#define APU_VOICE_LAST_SAMPLE       0x203dc
#define k_head_filter_pairs         15
#define k_head_filter_delay_shift   25        // in APU_HEAD_FILTER_LAST
#define APU_HEAD_FILTER_VALUES      0x20400   // 16 registers. The first k_head_filter_pairs hold two values for each ear,
#define APU_HEAD_FILTER_LAST        0x2043c   // this one the last value for each ear and the delay between the ears
#define APU_PIECE_ADDRESS           0x20600   // 64 pairs of registers
#define APU_PIECE_FORMAT            0x20604
#define APU_PAGE                    0x20804   // the entry of the voices' page table that the next write fills
#define APU_PAGE_ADDRESS            0x20808
#define APU_SCRATCH_START           0x21000
#define APU_SCRATCH_SIZE            0x21004
#define APU_SCRATCH_PAGE            0x21800   // as APU_PAGE, for the scratch memory of the effects
#define APU_SCRATCH_PAGE_ADDRESS    0x21808

#define k_voice_number_none           0xffff    // no voice, no head filter
#define k_voice_number_mask           0xffff    // in the registers that name a voice: its number; other bits are above it
#define k_voice_paused                0x40000   // in APU_VOICE_PAUSE

// ---- the signal processors: a program memory and two data memories of their own, and some registers

#define APU_EFFECTS_DATA            0x30000
#define APU_EFFECTS_DATA_2          0x36000
#define APU_EFFECTS_CODE            0x3a000
#define APU_EFFECTS_RESET           0x3fffc   // k_signal_processor_off ..
#define APU_ENCODER_RESET           0x5fffc

#define k_signal_processor_off        0
#define k_signal_processor_halted     1
#define k_signal_processor_runs       3

// ---- the codec, which turns samples into sound, and its bus master, which reads them from memory for it (AC'97)

#define k_codec_base 0xfec00000
#define CODEC(offset) (*(dword *)(k_codec_base + (offset)))
#define CODEC_WORD(offset) (*(word *)(k_codec_base + (offset)))
#define CODEC_BYTE(offset) (*(byte *)(k_codec_base + (offset)))

#define k_codec_global_control        0x12c
#define k_codec_global_status         0x130
#define k_codec_access                0x134
#define k_codec_access_busy           0x1       // a command is under way
#define k_codec_digital_format        0x17c     // the status bits of the digital output (IEC 60958)

#define k_global_control_run          0x2       // 0 = the codec is held in its cold reset
#define k_global_control_warm_reset   0x4
#define k_global_control_link_off     0x8
#define k_global_status_ready         0x100     // the codec answers
#define k_global_status_bit_0         1         // what it says is not known; it is not acknowledged
#define k_global_status_interrupts    0x51      // those of the two channels, and bit 0

// a channel; its registers begin at k_codec_channels + g_channel_registers[index]
#define k_codec_channels              0x100
#define k_channel_blocks              0x0       // physical address of the list of blocks
#define k_channel_current             0x4       // number of the block that is played
#define k_channel_last                0x5       // number of the last valid block
#define k_channel_status              0x6
#define k_channel_samples_left        0x8       // in the current block
#define k_channel_control             0xb

#define k_channel_status_stopped      0x1
#define k_channel_status_block_done   0x8
#define k_channel_control_run         0x01
#define k_channel_control_reset       0x02
#define k_channel_control_interrupts  0x1c      // after the last valid block, after an error, after a block

// a register of the channel `index`
extern const dword g_channel_registers[2];
#define CHANNEL_BYTE(offset) CODEC_BYTE(k_codec_channels + g_channel_registers[index] + (offset))
#define CHANNEL_WORD(offset) CODEC_WORD(k_codec_channels + g_channel_registers[index] + (offset))
#define CHANNEL_DWORD(offset) CODEC(k_codec_channels + g_channel_registers[index] + (offset))

// registers of the codec itself: their numbers divided by two
#define k_codec_master_volume         0x01      // 0 = full volume
#define k_codec_samples_volume        0x0c      // of what the bus master plays
#define k_codec_samples_unchanged     0x808     // neither louder nor quieter
#define k_codec_power                 0x13      // 0 = everything has power

// ---- the lines on which they interrupt

#define k_processor_interrupt         5
#define k_codec_interrupt             6
