// XGetAudioFlags: the sound settings of the console. It belongs to the functions of src/xapilib/settings.cpp, but lies among
// those of the C library.
// @flags /O1

extern "C"
{
	long __stdcall ExQueryNonVolatileSetting_2d6f9c(unsigned long index, unsigned long *type, void *data, unsigned long size,
		unsigned long *result_size);                    // ExQueryNonVolatileSetting
	unsigned long __cdecl video_cable_kind();            // src/dsound/video_cable.cpp
}

enum
{
	k_setting_audio = 9,
	k_video_cable_one_channel = 3,  // from video_cable_kind; the names tell what happens below
	k_video_cable_no_encoded_sound = 6,
	k_speakers_kind = 0xffff,       // these are explained in dsound_parameters.h
	k_speakers_mono = 1
};

// The sound settings of the owner, corrected for the video cable that is plugged in. Settings
// that cannot be read count as 0, which is stereo.
// @retail 0x3739fa
extern "C" unsigned long __stdcall XGetAudioFlags()
{
	unsigned long flags, type;
	if (ExQueryNonVolatileSetting_2d6f9c(k_setting_audio, &type, &flags, sizeof(flags), 0) < 0)
		flags = 0;
	switch (video_cable_kind())
	{
	case k_video_cable_one_channel:
		flags = k_speakers_mono;
		break;
	case k_video_cable_no_encoded_sound:
		flags &= k_speakers_kind;
		break;
	}
	return flags;
}
