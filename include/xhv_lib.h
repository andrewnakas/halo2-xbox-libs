// The voice engine (namespace XHVNamespace): engine, processing modes, local and remote talkers, microphone proxy,
// voice codecs, packet queue. Offsets are in the comments; names without a meaning are given by offset.
#pragma once
#include <xboxkrnl/xboxkrnl.h>
#include "xl.h"

extern "C"
{
	void *__cdecl memcpy(void *, const void *, unsigned int);
	void *__cdecl memset(void *, int, unsigned int);
	int __cdecl memcmp(const void *, const void *, unsigned int);
	int __stdcall QueryPerformanceCounter(LARGE_INTEGER *);
	int __stdcall QueryPerformanceFrequency(LARGE_INTEGER *);
	DWORD __stdcall GetLastError();
}

#define E_FAIL_ ((HRESULT)0x80004005)
#define E_NOMEMORY_ ((HRESULT)0x8007000e)

#pragma pack(push, 4)
struct _XUID { ULONGLONG id; DWORD flags; };
#pragma pack(pop)

struct _XHV_VOICE_MASK { float values[4]; };
struct _XHV_LOCAL_TALKER_STATUS { BOOL removed; BOOL talking; };

struct s_mixbin_volume { DWORD mixbin; LONG volume; };
struct _DSMIXBINS { DWORD count; s_mixbin_volume *pairs; };

struct s_effect_state           // the parameter block of one effect in the sound processor's image
{
	byte unknown_00[0x14];
	DWORD output_offset;         // 0x14
	byte unknown_18[4];
	DWORD field_1c;
	byte unknown_20[0x14];
	DWORD position;              // 0x34
};

struct _DSEFFECTMAP             // 0x20 bytes
{
	void *code;
	DWORD code_size;
	s_effect_state *state;       // 0x8
	DWORD state_size;
	void *field_10;
	DWORD field_14;
	void *buffer;                // 0x18
	DWORD buffer_size;           // 0x1c
};

struct s_effect_image { DWORD count; DWORD size; _DSEFFECTMAP maps[1]; };

struct _XHV_RUNTIME_PARAMS      // 0x24 bytes
{
	DWORD max_remote_talkers;    // 0x0
	DWORD max_local_talkers;     // 0x4
	DWORD max_packets;           // 0x8
	DWORD field_0c;
	s_effect_image *effects;     // 0x10
	DWORD first_effect;          // 0x14
	DWORD field_18;
	BOOL custom_detection;       // 0x1c
	BOOL headphone;              // 0x20
};

#pragma pack(push, 1)
struct s_wave_format            // 0x12 bytes
{
	word tag, channels;
	DWORD samples_per_second;
	DWORD bytes_per_second;
	word block_align, bits_per_sample;
	word extra_size;
};
#pragma pack(pop)

struct _XMEDIAPACKET            // 0x18 bytes
{
	void *buffer;
	DWORD size;
	DWORD *completed_size;
	DWORD *status;
	void *context;               // 0x10
	void *time;
};

struct IMediaObject
{
	virtual ULONG __stdcall AddRef() = 0;
	virtual ULONG __stdcall Release() = 0;
	virtual HRESULT __stdcall GetInfo(void *) = 0;
	virtual HRESULT __stdcall GetStatus(DWORD *) = 0;
	virtual HRESULT __stdcall Process(const _XMEDIAPACKET *in, const _XMEDIAPACKET *out) = 0;
};

struct ITitleXHV                // what the title implements
{
	virtual HRESULT __stdcall PacketReady(DWORD port, DWORD size, void *data) = 0;
	virtual HRESULT __stdcall DeviceChanged(DWORD port, DWORD event) = 0;
	virtual HRESULT __stdcall unknown_08() = 0;
	virtual HRESULT __stdcall MicrophoneData(DWORD port, DWORD size, void *data, BOOL *talking) = 0;
	virtual HRESULT __stdcall MailRecorded(DWORD port, DWORD duration, DWORD size) = 0;
	virtual HRESULT __stdcall MailStopped(DWORD port) = 0;
};

struct s_sound;                 // the sound device

struct s_stream_description     // 0x18 bytes
{
	DWORD flags;
	DWORD packet_count;
	s_wave_format *format;
	void (__stdcall *callback)(void *stream_context, void *packet_context, DWORD status);
	void *context;
	const _DSMIXBINS *mixbins;
};

// sound library
HRESULT __stdcall sound_create_device(const void *device, s_sound **out, void *);
ULONG __stdcall sound_device_release(s_sound *);
HRESULT __stdcall sound_device_set_effect_data(s_sound *, DWORD effect, DWORD offset, const void *data, DWORD size, DWORD flags);
HRESULT __stdcall sound_device_set_mixbin_headroom(s_sound *, DWORD mixbin, DWORD);
HRESULT __stdcall sound_stream_set_headroom(IMediaObject *stream, DWORD pause);
HRESULT __stdcall sound_stream_set_mixbin_volumes(IMediaObject *stream, const _DSMIXBINS *);
HRESULT __stdcall sound_stream_flush_at(IMediaObject *stream, __int64 time, DWORD flags);
void __stdcall sound_run_events();
HRESULT __stdcall sound_stream_set_mixbins(IMediaObject *stream, const _DSMIXBINS *);
HRESULT __stdcall sound_create_stream(const s_stream_description *, IMediaObject **out);
// devices
struct s_device_type;
extern s_device_type g_microphone_type;    // microphones
extern s_device_type g_earphone_type;    // headphones
DWORD __stdcall input_get_devices(s_device_type *, DWORD *, DWORD *);
HRESULT __stdcall headset_open(s_device_type *, DWORD port, DWORD packet_count, s_wave_format *,
	void (__stdcall *callback)(void *stream_context, void *packet_context, DWORD status), void *context, IMediaObject **out);
// memory
void *__stdcall function_012280(DWORD size, DWORD attributes);
void __stdcall function_0122c0(void *, DWORD attributes);

struct tagNciCodecBlock;
struct NCI_CODEC_IO_BLOCK       // 0x18 bytes
{
	void *input;
	DWORD field_4;
	void *output;                // 0x8
	word field_c;
	word field_e, field_10;
	word field_12;
	DWORD field_14;
};
struct tagVoicePropertiesBlock { DWORD values[21]; };    // 0x54 bytes

struct s_wma_format             // 0x40 bytes
{
	DWORD samples_per_second;    // 0x0
	DWORD bytes_per_second;      // 0x4
	word channels;               // 0x8
	word block_align;            // 0xa
	word tag;                    // 0xc
	word bytes_per_frame;        // 0xe
	byte unknown_10[8];
	word field_18;
	word unknown_1a;
	DWORD unknown_1c[2];
	DWORD field_24;
	DWORD field_28;
	DWORD unknown_2c;
	word field_30;
	word unknown_32;
	DWORD field_34;
	DWORD field_38;
	DWORD field_3c;
};

#pragma pack(push, 1)
struct s_mail_wave_header       // 0x40 bytes, the "fmt " chunk of a voice mail
{
	word tag;                    // 0x0
	word channels;               // 0x2
	DWORD samples_per_second;    // 0x4
	DWORD bytes_per_second;      // 0x8
	word block_align;            // 0xc
	word bits_per_sample;        // 0xe
	word extra_size;             // 0x10
	word valid_bits;             // 0x12
	DWORD channel_mask;          // 0x14
	DWORD field_18, field_1c;
	word field_20;
	word field_22;
	DWORD field_24, field_28, field_2c;
	DWORD field_30, field_34, field_38, field_3c;
};
#pragma pack(pop)

struct s_wma_encoder;
struct s_wma_decoder;
extern "C"
{
	int __cdecl nciEncodeSCMR3200WithDownsampling(void *codec, NCI_CODEC_IO_BLOCK *, tagVoicePropertiesBlock *);
	int __cdecl nciDecodeSCMR3200(void *codec, NCI_CODEC_IO_BLOCK *, tagVoicePropertiesBlock *);
	int __stdcall nciCreateVoiceFont(tagVoicePropertiesBlock *, const _XHV_VOICE_MASK *);
	word __cdecl nciCreateVoiceFontSCMR3200(tagVoicePropertiesBlock *, const _XHV_VOICE_MASK *);
	int __cdecl nciInitEncodeSCMR3200(tagNciCodecBlock **, DWORD);
	HRESULT __stdcall wmavencNew(s_wma_encoder **);
	HRESULT __stdcall wmavencDelete(s_wma_encoder *);
	HRESULT __stdcall wmavencInitFormat(s_wma_format *, DWORD, DWORD, DWORD, DWORD, DWORD);
	HRESULT __stdcall wmavencEncode(s_wma_encoder *, short *, DWORD, DWORD *, DWORD, DWORD, byte *, DWORD, DWORD *, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD);
	HRESULT __stdcall wmavencFlush(s_wma_encoder *, byte *, DWORD, DWORD *, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD);
	HRESULT __stdcall wmavdecNew(s_wma_decoder **);
	HRESULT __stdcall wmavdecDelete(s_wma_decoder *);
	HRESULT __stdcall wmavdecInit(s_wma_decoder *, s_wma_format *);
	HRESULT __stdcall wmavdecFlushSetup(s_wma_decoder *);
	int __stdcall wmavdecDecode(void *, byte *, DWORD, DWORD *, DWORD, __int64, DWORD *);
	int __stdcall wmavdecGetPCM(void *, DWORD *, byte *, DWORD, DWORD *, __int64 *);
}
int __stdcall function_337570(tagNciCodecBlock **, DWORD);
int __stdcall function_337590(tagNciCodecBlock **, DWORD);
void __stdcall function_3375b0(tagNciCodecBlock **);
void __stdcall function_3375c0(tagNciCodecBlock **);
HRESULT __stdcall function_337f67(s_wma_encoder *, s_wma_format *);

// interlocked helpers
inline LONG exchange(volatile LONG *target, LONG value)
{
	__asm
	{
		mov edx, value
		mov ecx, target
		mov eax, [ecx]
again:
		cmpxchg [ecx], edx
		jne again
	}
}

// not zero while a deferred procedure call runs on this processor
inline DWORD in_deferred_call()
{
	__asm mov eax, fs:[0x58]
}

inline LONG increment(volatile LONG *target)
{
	__asm
	{
		mov eax, 1
		mov ecx, target
		xadd [ecx], eax
		inc eax
	}
}

inline LONG decrement(volatile LONG *target)
{
	__asm
	{
		mov eax, 0xffffffff
		mov ecx, target
		xadd [ecx], eax
		dec eax
	}
}

inline void *set_if_empty(void **slot, void *value)
{
	__asm
	{
		mov eax, 0
		mov ecx, slot
		mov edx, value
		cmpxchg [ecx], edx
	}
}

namespace XHVNamespace
{
void *__stdcall XHVSysAlloc(unsigned int size, DWORD tag);
void __stdcall XHVSysFree(void *, DWORD tag);
HRESULT __stdcall InitializeCustomStack();
int __stdcall CallDecoderWithStack(void *stack, int (__cdecl *function)(void *, NCI_CODEC_IO_BLOCK *, tagVoicePropertiesBlock *),
	tagNciCodecBlock *, NCI_CODEC_IO_BLOCK *, tagVoicePropertiesBlock *);
int __stdcall CallWMAVoiceDecodeWithStack(void *stack, int (__stdcall *function)(void *, byte *, DWORD, DWORD *, DWORD, __int64, DWORD *),
	void *, byte *, DWORD, DWORD *, DWORD, __int64, DWORD *);
int __stdcall CallWMAVoiceGetPCMWithStack(void *stack, int (__stdcall *function)(void *, DWORD *, byte *, DWORD, DWORD *, __int64 *),
	void *, DWORD *, byte *, DWORD, DWORD *, __int64 *);
void __stdcall ReleaseCustomStack();

#define XHV_HEAP(tag) \
	static void *operator new(unsigned int size) { return XHVSysAlloc(size, tag); } \
	static void *operator new[](unsigned int size) { return XHVSysAlloc(size, tag); } \
	static void operator delete(void *p) { XHVSysFree(p, tag); } \
	static void operator delete[](void *p) { XHVSysFree(p, tag); }

class CBaseMode;
class CLocalTalker;
class CRemoteTalker;

struct CEncoderInputStream      // 0x68 bytes
{
	CEncoderInputStream();
	byte field_0;                // 0x0  sequence number of the talk spurt, four bits used
	word field_2;                // 0x2
	DWORD spurt_time;            // 0x4  milliseconds of voice in this spurt
	BOOL talking;                // 0x8
	BOOL was_talking;            // 0xc
	DWORD silence_time;          // 0x10
	tagVoicePropertiesBlock font;// 0x14
};

class CVoiceEncoder             // 0x70 bytes
{
public:
	XHV_HEAP(0x8016)
	CVoiceEncoder();
	~CVoiceEncoder() { function_336d51(); }
	HRESULT InitEncoder();
	HRESULT Process(byte *in, DWORD time, byte *out);
	HRESULT SetVoiceMask(const _XHV_VOICE_MASK *);
	BOOL VADPass(byte *);
	void function_336d51();
protected:
	BOOL VADEngine(byte *, DWORD threshold);
public:
	tagNciCodecBlock *codec;     // 0x0
	CEncoderInputStream stream;  // 0x4
	DWORD threshold;             // 0x6c
};

class CWMAVoiceEncoder          // 0x184 bytes
{
public:
	XHV_HEAP(0x8028)
	CWMAVoiceEncoder() : codec(0) {}
	~CWMAVoiceEncoder() { function_336f12(); }
	void function_336f12();
	HRESULT Process(byte *in, byte *out, DWORD size, DWORD *written);
	HRESULT Flush(byte *out, DWORD size, DWORD *written);
	DWORD GenerateWAVHeader(byte *, DWORD size);
	void UpdateWAVFileSize(byte *, DWORD size);
	HRESULT function_3370ca(BOOL restart);

	s_wma_encoder *codec;        // 0x0
	s_wma_format format;         // 0x4
	short samples[0xa0];         // 0x44
};

class CVoiceDecoder             // 4 bytes
{
public:
	XHV_HEAP(0x8017)
	CVoiceDecoder() : codec(0) {}
	~CVoiceDecoder() { function_337157(); }
	void function_337157();
	HRESULT InitDecoder();
	HRESULT Process(byte *in, byte *out);

	tagNciCodecBlock *codec;
};

class CWMAVoiceDecoder          // 0x58 bytes
{
public:
	XHV_HEAP(0x8029)
	CWMAVoiceDecoder() : codec(0), flushed(1), data(0), remaining(0), chunk(0), field_54(0) {}
	~CWMAVoiceDecoder() { function_337262(); }
	void function_337262();
	HRESULT Process(byte *out, DWORD size);
	HRESULT function_33739f(const byte *, DWORD size);
	HRESULT function_3374b0();
	HRESULT InitDecoderFromWAVStream(const byte *, DWORD size);

	s_wma_decoder *codec;        // 0x0
	s_wma_format format;         // 0x4
	DWORD flushed;               // 0x44
	byte *data;                  // 0x48
	DWORD remaining;             // 0x4c
	DWORD chunk;                 // 0x50
	DWORD field_54;
};

class CMicrophoneProxy          // 0x94 bytes
{
public:
	XHV_HEAP(0x801b)
	class CCell                  // 0xc bytes
	{
	public:
		CCell() : data(0), time(0), size(0) {}
		~CCell() { XHVSysFree(data, 0x21); }
		HRESULT Init(DWORD size);
		byte *data;
		DWORD time;
		DWORD size;
	};
	CMicrophoneProxy(BOOL custom_detection);
	~CMicrophoneProxy();
	void function_3361a4();      // does nothing
	HRESULT InitializeMicrophoneProxy();
	HRESULT EnableEncoding();
	void DisableEncoding();
	HRESULT function_334a37();
	void DisableVoiceMailEncoding();
	HRESULT InputPacket(byte *, BOOL talking);
	byte *EncodeOutputPacket();
	HRESULT function_334729(byte *, DWORD, DWORD *);
	HRESULT function_33478e(byte *, DWORD, DWORD *);
	void VADPass();
	BOOL VCOutputPacket();
	BOOL function_3347ce();
	BOOL InactiveOutputPacket();
	BOOL LBOutputPacket();
	HRESULT function_33482b(byte *, DWORD);
	void function_3348ac(byte *, DWORD);
	HRESULT SetVoiceMask(const _XHV_VOICE_MASK *);
	BOOL VoiceDetected();
private:
	BOOL OutputPacket();
public:
	CCell input[2];              // 0x0
	DWORD input_index;           // 0x18
	DWORD output_index;          // 0x1c
	CVoiceEncoder *encoder;      // 0x20
	CCell output;                // 0x24
	CCell encoded;               // 0x30
	DWORD frame;                 // 0x3c  12 bits
	BOOL talking;                // 0x40
	BOOL custom_detection;       // 0x44
	CWMAVoiceEncoder *mail_encoder; // 0x48
	CCell mail_input[4];         // 0x4c
	CCell mail_output;           // 0x7c
	DWORD mail_input_index;      // 0x88
	DWORD mail_output_index;     // 0x8c
	DWORD field_90;
};

class CLocalTalker              // 0x7c bytes
{
public:
	XHV_HEAP(0x8019)
	CLocalTalker();
	~CLocalTalker();
	HRESULT SetProcessingMode(void *mode);
	HRESULT GetLocalTalkerStatus(_XHV_LOCAL_TALKER_STATUS *);
	void SwitchToProcessingMode(CBaseMode *);
	HRESULT OnRemoval();
	HRESULT OnInsertion();
	HRESULT OnDPCRemoval();
	HRESULT OnDPCInsertion();
	void ApplyDeviceChanges(ITitleXHV *);
	HRESULT ResetHeadphone();
	HRESULT ResetMicrophone();
	HRESULT function_33556d();
	void function_334b23();
	void ShutdownInactiveMode();
	HRESULT function_3351d7();
	void function_334b52();
	void LoopbackModeProcessFrame(CRemoteTalker *);
	HRESULT InitializeVoiceChatMode();
	void ShutdownVoiceChatMode();
	HRESULT VADPass();
	void CompressVoiceChatPacketForNetwork();
	void SendOutputData(ITitleXHV *);
	void ResetVCOutputCycle();
	HRESULT function_334e41(const _XHV_VOICE_MASK *);
	HRESULT function_335284();
	void function_334b7e();
	BOOL VoiceMailModeProcessFrame();
	BOOL function_3340bf();
	void function_3353bb();
	void function_334f3a();
	HRESULT function_335017(DWORD duration, DWORD size, byte *buffer);
	HRESULT function_3350a8();
	void FlushVoiceMail();
	HRESULT function_334bc6();
	static void __stdcall function_3351a9(void *talker, void *packet, DWORD status);
	static void __stdcall function_3351c0(void *talker, void *packet, DWORD status);
private:
	HRESULT GetMicrophonePacket(_XMEDIAPACKET *, DWORD index);
	HRESULT GetHeadphonePacket(_XMEDIAPACKET *, DWORD index);
	void MicrophoneCallbackWork(void *);
	void HeadphoneCallbackWork(void *);
public:
	DWORD port;                  // 0x0
	IMediaObject *microphone;    // 0x4
	IMediaObject *headphone;     // 0x8
	DWORD unknown_0c;
	byte *microphone_buffer;     // 0x10
	byte *headphone_buffer;      // 0x14
	CMicrophoneProxy *proxy;     // 0x18
	CBaseMode *mode;             // 0x1c
	CBaseMode *previous_mode;    // 0x20
	volatile BOOL removed;       // 0x24
	volatile DWORD change;       // 0x28  1 removed, 2 inserted, 3 both
	DWORD source_offset;         // 0x2c
	DWORD voice_time;            // 0x30
	byte *packets;               // 0x34
	DWORD max_packets;           // 0x38
	volatile LONG packet_index;  // 0x3c
	volatile LONG packet_count;  // 0x40
	DWORD field_44, field_48, field_4c;
	DWORD field_50, field_54, field_58, field_5c, field_60;
	DWORD mail_state;            // 0x64
	byte *mail_buffer;           // 0x68
	DWORD mail_written;          // 0x6c
	DWORD mail_size;             // 0x70
	DWORD mail_max_time;         // 0x74
	DWORD mail_time;             // 0x78
};

struct QueueConfig              // 0x28 bytes
{
	DWORD packet_time;           // 0x0
	DWORD packet_size;           // 0x4
	DWORD field_8;
	DWORD field_c;
	DWORD field_10;
	DWORD unknown_14;
	double field_18;
	DWORD field_20;
	DWORD unknown_24;
};

struct DLBufferList             // 0x18 bytes
{
	XHV_HEAP(0x8025)
	DLBufferList();
	~DLBufferList() {}
	ULONGLONG time;              // 0x0
	byte *data;                  // 0x8
	DLBufferList *previous;      // 0xc
	DLBufferList *next;          // 0x10
};

struct BackupBuffer
{
	BackupBuffer() : data(0), used(0) {}
	void Shutdown();
	BOOL Initialize(DWORD size);
	byte *data;
	BOOL used;
};

class CNetworkQueue             // 0xb0 bytes
{
public:
	XHV_HEAP(0x8024)
	enum StateOfPacket { packet_valid, packet_late, packet_out_of_range };
	CNetworkQueue() :
		lists(0), memory(0), free_list(0), first(0), last(0), output_time(0), start_time(0), start_index(0xffff), in_use(0),
		started(0), losses(0), synchronized(1), out_of_range(0), max_out_of_range(0)
	{
		frequency.QuadPart = 0;
	}
	~CNetworkQueue() { Shutdown(); }
	HRESULT InitializeQueue(QueueConfig *);
	HRESULT Flush();
	HRESULT InputProcess(byte *);
	HRESULT OutputProcess(byte *, DWORD *size);
	BOOL IsHWMReached();
protected:
	ULONGLONG GetTickCount();
	void SetHighWaterMark(ULONGLONG);
	static void __stdcall SetActivationTime(ULONGLONG, DWORD);
	static ULONGLONG __stdcall GetRealOutputTime(ULONGLONG);
	void SetConfigDefaults(QueueConfig *);
	StateOfPacket GetTimestamp(DWORD, ULONGLONG *);
	DLBufferList *RemoveFirstBuffer(DLBufferList **first, DLBufferList **last);
	BOOL IsTimeStampInList(ULONGLONG);
	HRESULT AddInUseBuffer(DLBufferList *);
	DLBufferList *GetOutputWorkingBuffer(BOOL *);
	void AddFreeBuffer(DLBufferList *);
	void RecomputeQueueParameters();
	void Shutdown();
	void Reset(DWORD);
	DLBufferList *GetInputWorkingBuffer();
public:
	DLBufferList *lists;         // 0x0
	byte *memory;                // 0x4
	DWORD buffer_count;          // 0x8
	DWORD packet_time;           // 0xc
	DWORD packet_size;           // 0x10
	DLBufferList *free_list;     // 0x14
	DLBufferList *first;         // 0x18
	DLBufferList *last;          // 0x1c
	ULONGLONG output_time;       // 0x20
	ULONGLONG start_time;        // 0x28
	DWORD start_index;           // 0x30
	DWORD unknown_34;
	ULONGLONG high_water;        // 0x38
	ULONGLONG initial_high_water;// 0x40
	DWORD high_water_packets;    // 0x48
	DWORD field_4c;
	DWORD field_50;
	DWORD in_use;                // 0x54
	BOOL started;                // 0x58
	double *losses;              // 0x5c
	DWORD loss_count;            // 0x60
	DWORD unknown_64;
	double field_68;
	double field_70;
	double field_78;
	DWORD received;              // 0x80
	byte spurt;                  // 0x84
	byte unknown_85[3];
	DWORD late;                  // 0x88
	DWORD unknown_8c;
	LARGE_INTEGER frequency;     // 0x90
	BOOL synchronized;           // 0x98
	BackupBuffer backup;         // 0x9c
	DWORD out_of_range;          // 0xa4
	DWORD max_out_of_range;      // 0xa8
	DWORD unknown_ac;
};

class CRemoteTalker             // 0x60 bytes
{
public:
	XHV_HEAP(0x801c)
	CRemoteTalker() :
		index(-1), decoder(0), queue(0), packet_size(0), stream(0), stream_buffer(0), packet(0), samples(0), pairs(0),
		field_48(0), talking(0), mail_decoder(0), field_58(0), state(4)
	{
		memset(&xuid, 0, sizeof(xuid));
		memset(&mixbins, 0, sizeof(mixbins));
	}
	~CRemoteTalker() {}
	void Reset();
	void StartStream();
	void ShutdownStream();
	HRESULT InitializeStream(_DSMIXBINS *, DWORD max_pairs, DWORD buffer_count);
	HRESULT InitializeLoopbackMode(_DSMIXBINS *);
	void LoopbackModeProcessFrame();
	HRESULT InitializeVoiceChatMode(_DSMIXBINS *);
	void ShutdownVoiceChatMode();
	HRESULT function_336116(_DSMIXBINS *);
	void ShutdownVoiceMailMode();
	HRESULT SubmitIncomingVoicePacket(void *, DWORD size);
	void GetStreamPacket(_XMEDIAPACKET *, DWORD index);
	void QueryQueueForOutput();
	void DecompressVoiceChatPacketForPlayback();
	void StreamCallbackTriggerPacketsWork(void *);
	void StreamCallbackDoubleBufferingWork(void *);
	DWORD GetFirstPriority();
	HRESULT SetPlaybackPriority(DWORD port, DWORD priority);
	HRESULT SetMixBinMapping(DWORD port, const _DSMIXBINS *);
	void Suspend(DWORD port);
	void Restart(DWORD port);
	HRESULT function_335c63(DWORD size, const byte *data, BOOL);
	void function_335cf1();
	void function_335d22();
	static void __stdcall function_335d82(void *talker, void *packet, DWORD status);
	static void __stdcall function_335d99(void *talker, void *packet, DWORD status);

	_XUID xuid;                  // 0x0
	CVoiceDecoder *decoder;      // 0xc
	CNetworkQueue *queue;        // 0x10
	DWORD packet_size;           // 0x14
	IMediaObject *stream;        // 0x18
	byte *stream_buffer;         // 0x1c
	byte *packet;                // 0x20
	byte *samples;               // 0x24
	DWORD priorities[5];         // 0x28
	s_mixbin_volume *pairs;      // 0x3c
	_DSMIXBINS mixbins;          // 0x40
	BOOL field_48;
	volatile BOOL talking;       // 0x4c
	DWORD index;                 // 0x50  -1: not in use
	CWMAVoiceDecoder *mail_decoder; // 0x54
	DWORD field_58;
	DWORD state;                 // 0x5c
};

class CBaseMode                 // 0x10 bytes
{
public:
	virtual DWORD GetId();
	virtual HRESULT InitializeMode(CLocalTalker *) = 0;
	virtual void Shutdown();
	virtual void ShutdownMode(CLocalTalker *) = 0;
	virtual void ProcessFrame() = 0;
	virtual HRESULT ValidateSet() = 0;
	virtual BOOL UsesHeadphone();
	virtual HRESULT RegisterRemoteTalker(_XUID);
	virtual HRESULT UnregisterRemoteTalker(_XUID);
	virtual HRESULT GetRemoteTalkers(DWORD *count, _XUID *);
	virtual HRESULT AdditionalInitialize();
	virtual void AddLocalTalker(CLocalTalker *);
	virtual void RemoveLocalTalker(CLocalTalker *);
	virtual void ResetLocalTalker(CLocalTalker *);
	virtual void DoWork();
	virtual HRESULT SubmitIncomingVoicePacket(_XUID, void *, DWORD size);
	virtual HRESULT unknown_40(DWORD);
	virtual DWORD unknown_44();
	virtual BOOL IsTalking(_XUID);
	virtual HRESULT SetMixBinMapping(_XUID, DWORD port, const _DSMIXBINS *);
	virtual HRESULT SetMixBinVolumes(_XUID, const _DSMIXBINS *);
	virtual HRESULT SetVoiceMask(CLocalTalker *, const _XHV_VOICE_MASK *);
	virtual HRESULT SetPlaybackPriority(_XUID, DWORD port, DWORD priority);
	virtual HRESULT SetMaxPlaybackStreamsCount(DWORD);
	virtual HRESULT VoiceMailRecord(CLocalTalker *, DWORD duration, DWORD size, byte *buffer);
	virtual HRESULT VoiceMailPlay(CLocalTalker *, DWORD size, const byte *data, BOOL);
	virtual HRESULT VoiceMailStop(CLocalTalker *, BOOL);

	DWORD max_talkers;           // 0x4
	CLocalTalker **talkers;      // 0x8
	DWORD talker_count;          // 0xc
};

class CInactiveMode : public CBaseMode
{
public:
	virtual HRESULT InitializeMode(CLocalTalker *);
	virtual void ShutdownMode(CLocalTalker *);
	virtual void ProcessFrame();
	virtual HRESULT ValidateSet();
};

class CLoopbackMode : public CBaseMode      // 0x18 bytes
{
public:
	virtual DWORD GetId();
	virtual HRESULT InitializeMode(CLocalTalker *);
	virtual void Shutdown();
	virtual void ShutdownMode(CLocalTalker *);
	virtual void ProcessFrame();
	virtual HRESULT ValidateSet();
	virtual BOOL UsesHeadphone();
	virtual HRESULT AdditionalInitialize();
	virtual void ResetLocalTalker(CLocalTalker *);
	virtual HRESULT SetVoiceMask(CLocalTalker *, const _XHV_VOICE_MASK *);
	HRESULT function_333330();

	s_sound *sound;              // 0x10
	CRemoteTalker *remote;       // 0x14  one per port
};

class CVoiceChatMode : public CBaseMode     // 0x108 bytes
{
public:
	virtual DWORD GetId();
	virtual HRESULT InitializeMode(CLocalTalker *);
	virtual void Shutdown();
	virtual void ShutdownMode(CLocalTalker *);
	virtual void ProcessFrame();
	virtual HRESULT ValidateSet();
	virtual BOOL UsesHeadphone();
	virtual HRESULT RegisterRemoteTalker(_XUID);
	virtual HRESULT UnregisterRemoteTalker(_XUID);
	virtual HRESULT GetRemoteTalkers(DWORD *count, _XUID *);
	virtual HRESULT AdditionalInitialize();
	virtual void AddLocalTalker(CLocalTalker *);
	virtual void RemoveLocalTalker(CLocalTalker *);
	virtual void DoWork();
	virtual HRESULT SubmitIncomingVoicePacket(_XUID, void *, DWORD size);
	virtual BOOL IsTalking(_XUID);
	virtual HRESULT SetMixBinMapping(_XUID, DWORD port, const _DSMIXBINS *);
	virtual HRESULT SetMixBinVolumes(_XUID, const _DSMIXBINS *);
	virtual HRESULT SetVoiceMask(CLocalTalker *, const _XHV_VOICE_MASK *);
	virtual HRESULT SetPlaybackPriority(_XUID, DWORD port, DWORD priority);
	virtual HRESULT SetMaxPlaybackStreamsCount(DWORD);

	HRESULT DSoundInitialize();
	HRESULT SetSRCGain(DWORD port, float gain);
	void DoDPCWork(BOOL all);
	void function_333d31(CLocalTalker *);
	void function_333d58(CLocalTalker *);
private:
	void ScheduleEncoding(CLocalTalker *);
	void ScheduleDecoding(CRemoteTalker *);
	void UnscheduleEncoding(CLocalTalker *);
	void UnscheduleDecoding(CRemoteTalker *);
	void ScheduleCompressPacketsForNetwork();
	void ScheduleDecompressPacketsForPlayback();
	CRemoteTalker *GetRemoteTalker(_XUID);
	DWORD GetRemoteTalkerIndex(_XUID);
	CRemoteTalker *GetFirstAvailableRemoteTalker();
	void RearrangePriorities(DWORD index);
	HRESULT ScanLocalTalkersForVoice();
	HRESULT ScanRemoteTalkersForVoice();
	void DoubleBuffering();
	static void __stdcall VoiceChatDpc(_KDPC *, void *, void *, void *);
public:
	struct s_work { DWORD type; void *talker; };   // 1: encode a local talker, 2: decode a remote one

	CRemoteTalker *remote_memory;// 0x10
	DWORD remote_count;          // 0x14
	DWORD max_remote;            // 0x18
	DWORD max_streams;           // 0x1c
	CRemoteTalker **remote;      // 0x20
	s_sound *sound;              // 0x24
	KTIMER timer;                // 0x28
	KDPC dpc;                    // 0x50
	s_work work[18];             // 0x6c
	DWORD work_count;            // 0xfc
	DWORD work_time;             // 0x100
};

class CVoiceMailMode : public CBaseMode     // 0x9c bytes
{
public:
	virtual DWORD GetId();
	virtual HRESULT InitializeMode(CLocalTalker *);
	virtual void Shutdown();
	virtual void ShutdownMode(CLocalTalker *);
	virtual void ProcessFrame();
	virtual HRESULT ValidateSet();
	virtual BOOL UsesHeadphone();
	virtual HRESULT AdditionalInitialize();
	virtual void AddLocalTalker(CLocalTalker *);
	virtual void RemoveLocalTalker(CLocalTalker *);
	virtual void ResetLocalTalker(CLocalTalker *);
	virtual void DoWork();
	virtual HRESULT VoiceMailRecord(CLocalTalker *, DWORD duration, DWORD size, byte *buffer);
	virtual HRESULT VoiceMailPlay(CLocalTalker *, DWORD size, const byte *data, BOOL);
	virtual HRESULT VoiceMailStop(CLocalTalker *, BOOL);

	BOOL function_3340f3(DWORD type, void *value);
	HRESULT function_334148();
	void function_3343ae(DWORD port);
	void function_3343ec(CLocalTalker *);
	void function_334476(CLocalTalker *);
	void function_3344bc(CLocalTalker *);

	struct s_work { DWORD type; void *value; };

	s_sound *sound;              // 0x10
	CRemoteTalker *remote;       // 0x14
	s_work work[8];              // 0x18
	s_work done[8];              // 0x58
	DWORD work_count;            // 0x98
};

class CXHVEngine                // 0x80 bytes
{
public:
	XHV_HEAP(0x801a)
	CXHVEngine();
	~CXHVEngine() { ShutdownEngine(); }
	_DSEFFECTMAP *GetEffectMap(DWORD index);
	HRESULT __stdcall EnableProcessingMode(void *mode);
	HRESULT __stdcall RegisterLocalTalker(DWORD port);
	HRESULT __stdcall UnregisterLocalTalker(DWORD port);
	HRESULT __stdcall function_33286e(DWORD port, void *mode);
	HRESULT __stdcall SetVoiceMask(DWORD port, const _XHV_VOICE_MASK *);
	HRESULT __stdcall function_3328cb(DWORD port, _XHV_LOCAL_TALKER_STATUS *);
	HRESULT __stdcall RegisterRemoteTalker(_XUID);
	HRESULT __stdcall UnregisterRemoteTalker(_XUID);
	HRESULT __stdcall GetRemoteTalkers(DWORD *count, _XUID *);
	HRESULT __stdcall SubmitIncomingVoicePacket(_XUID, void *, DWORD size);
	BOOL __stdcall IsTalking(_XUID);
	HRESULT __stdcall SetMixBinMapping(_XUID, DWORD port, const _DSMIXBINS *);
	HRESULT __stdcall SetPlaybackPriority(_XUID, DWORD port, DWORD priority);
	HRESULT __stdcall SetMaxPlaybackStreamsCount(DWORD);
	HRESULT __stdcall function_332ce1(DWORD port, DWORD duration, DWORD size, byte *buffer);
	HRESULT __stdcall function_332d1e(DWORD port, DWORD size, const byte *data, BOOL);
	HRESULT __stdcall function_332d5b(DWORD port);
	HRESULT __stdcall DoWork();
	ULONG __stdcall Release();
	CBaseMode *GetProcessingMode(DWORD id);
	void ScheduleWork(DWORD milliseconds);
	HRESULT CheckDeviceChanges();
	HRESULT NotifyDeviceChanges();
	void DisableLocalTalker(DWORD port);
	HRESULT GetSRCInfo(DWORD port, DWORD *size, void **buffer, DWORD *position);
	HRESULT DoDPCWork();
	HRESULT InitEngine(_XHV_RUNTIME_PARAMS *);
protected:
	void ShutdownProcessingModes();
	void ShutdownEngine();
public:
	ITitleXHV *title;            // 0x0
	_XHV_RUNTIME_PARAMS params;  // 0x4
	CLocalTalker *talkers[4];    // 0x28  by port
	CLocalTalker *talker_memory; // 0x38
	DWORD talker_count;          // 0x3c
	CBaseMode *modes[5];         // 0x40  by mode id
	DWORD microphones;           // 0x54  bits by port
	DWORD headphones;            // 0x58
	DWORD last_microphones;      // 0x5c
	DWORD last_headphones;       // 0x60
	DWORD field_64;
	LARGE_INTEGER next_time;     // 0x68
	DWORD unknown_70[2];
	LONG references;             // 0x78
};
}

extern KTIMER data_484248;
extern KDPC data_484270;
extern XHVNamespace::CXHVEngine *data_48428c;
extern ULONGLONG data_484398;        // time the first queue started
extern ULONGLONG data_4843a0;        // its packet time
extern s_wave_format data_484290;
extern BOOL data_484390;             // some mode plays through the headphones
extern void *data_484394;            // top of the stack the codecs run on
extern void *const data_417370;// the inactive mode

// Destructors and array helpers the compiler makes. The linker folded equal functions of different classes.
// @symbol ??1CLocalTalker@XHVNamespace@@QAE@XZ 0x3361a4
// @symbol ??1CRemoteTalker@XHVNamespace@@QAE@XZ 0x3361a4
// @symbol ??1DLBufferList@XHVNamespace@@QAE@XZ 0x3361a4
// @symbol ??1CMicrophoneProxy@XHVNamespace@@QAE@XZ 0x335161
// @symbol ??0CMicrophoneProxy@XHVNamespace@@QAE@H@Z 0x3350e8
// @symbol ??0CCell@CMicrophoneProxy@XHVNamespace@@QAE@XZ 0x334ab2
// @symbol ??_GCVoiceDecoder@XHVNamespace@@QAEPAXI@Z 0x33578e
// Virtual members whose retail names are not known; equal ones share one address.
// @symbol ?RegisterRemoteTalker@CBaseMode@XHVNamespace@@UAEJU_XUID@@@Z 0x3330fd
// @symbol ?ResetLocalTalker@CBaseMode@XHVNamespace@@UAEXPAVCLocalTalker@2@@Z 0x333105
// @symbol ?GetId@CBaseMode@XHVNamespace@@UAEKXZ 0x333108
// @symbol ?IsTalking@CBaseMode@XHVNamespace@@UAEHU_XUID@@@Z 0x33310b
// @symbol ?unknown_40@CBaseMode@XHVNamespace@@UAEJK@Z 0x333118
// @symbol ?GetRemoteTalkers@CBaseMode@XHVNamespace@@UAEJPAKPAU_XUID@@@Z 0x333128
// @symbol ?UsesHeadphone@CBaseMode@XHVNamespace@@UAEHXZ 0x333130
// @symbol ?InitializeMode@CInactiveMode@XHVNamespace@@UAEJPAVCLocalTalker@2@@Z 0x333224
// @symbol ?ShutdownMode@CInactiveMode@XHVNamespace@@UAEXPAVCLocalTalker@2@@Z 0x33324f
// @symbol ?InitializeMode@CLoopbackMode@XHVNamespace@@UAEJPAVCLocalTalker@2@@Z 0x3332be
// @symbol ?ShutdownMode@CLoopbackMode@XHVNamespace@@UAEXPAVCLocalTalker@2@@Z 0x3332ca
// @symbol ?Shutdown@CLoopbackMode@XHVNamespace@@UAEXXZ 0x333456
// @symbol ?ShutdownMode@CVoiceChatMode@XHVNamespace@@UAEXPAVCLocalTalker@2@@Z 0x333553
// @symbol ?SubmitIncomingVoicePacket@CVoiceChatMode@XHVNamespace@@UAEJU_XUID@@PAXK@Z 0x333a70
// @symbol ?SetMixBinMapping@CVoiceChatMode@XHVNamespace@@UAEJU_XUID@@KPBU_DSMIXBINS@@@Z 0x333b08
// @symbol ?GetId@CVoiceMailMode@XHVNamespace@@UAEKXZ 0x334304
// @symbol ?UsesHeadphone@CVoiceMailMode@XHVNamespace@@UAEHXZ 0x334308
// @symbol ?InitializeMode@CVoiceMailMode@XHVNamespace@@UAEJPAVCLocalTalker@2@@Z 0x3340db
// @symbol ?ShutdownMode@CVoiceMailMode@XHVNamespace@@UAEXPAVCLocalTalker@2@@Z 0x3340e7
// @symbol ?Shutdown@CVoiceMailMode@XHVNamespace@@UAEXXZ 0x334222
// @symbol ?DoWork@CVoiceMailMode@XHVNamespace@@UAEXXZ 0x33426e
// @symbol ?VoiceMailRecord@CVoiceMailMode@XHVNamespace@@UAEJPAVCLocalTalker@2@KKPAE@Z 0x334322
// @symbol ?VoiceMailPlay@CVoiceMailMode@XHVNamespace@@UAEJPAVCLocalTalker@2@KPBEH@Z 0x334363
// @symbol ?AdditionalInitialize@CVoiceMailMode@XHVNamespace@@UAEJXZ 0x33442a
// @symbol ?RemoveLocalTalker@CVoiceMailMode@XHVNamespace@@UAEXPAVCLocalTalker@2@@Z 0x334531
// @symbol ?ProcessFrame@CVoiceMailMode@XHVNamespace@@UAEXXZ 0x3345b5
// @symbol ??_I@YGXPAXIHP6EX0@Z@Z 0x0318d0
// @symbol ??_H@YGXPAXIHP6EPAX0@Z@Z 0x020670
