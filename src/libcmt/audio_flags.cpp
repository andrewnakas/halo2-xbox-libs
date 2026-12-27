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
	SETTING_AUDIO = 9,
	VIDEO_CABLE_ONE_CHANNEL = 3,  // from video_cable_kind; the names tell what happens below
	VIDEO_CABLE_NO_ENCODED_SOUND = 6,
	SPEAKERS_KIND = 0xffff,       // these are explained in dsound_parameters.h
	SPEAKERS_MONO = 1
};

// The sound settings of the owner, corrected for the video cable that is plugged in. Settings
// that cannot be read count as 0, which is stereo.
// @retail 0x3739fa
extern "C" unsigned long __stdcall XGetAudioFlags()
{
	unsigned long flags, type;
	if (ExQueryNonVolatileSetting_2d6f9c(SETTING_AUDIO, &type, &flags, sizeof(flags), 0) < 0)
		flags = 0;
	switch (video_cable_kind())
	{
	case VIDEO_CABLE_ONE_CHANNEL:
		flags = SPEAKERS_MONO;
		break;
	case VIDEO_CABLE_NO_ENCODED_SOUND:
		flags &= SPEAKERS_KIND;
		break;
	}
	return flags;
}
