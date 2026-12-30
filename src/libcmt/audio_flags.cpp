// XGetAudioFlags: the sound settings of the console. It belongs to the functions of src/xapilib/settings.cpp, but lies among
// those of the C library.
// @flags /O1

extern "C"
{
	long __stdcall ExQueryNonVolatileSetting_2d6f9c(unsigned long index, unsigned long *type, void *data, unsigned long size,
		unsigned long *result_size);                    // src/imports: the jump to the kernel's ExQueryNonVolatileSetting
	unsigned long __stdcall video_cable_kind();           // src/dsound/video_cable.cpp
}

enum
{
	XC_AUDIO = 9,                   // the number of the setting, a public name (nxdk)
	k_video_cable_one_channel = 3,  // from video_cable_kind; the names tell what happens below
	k_video_cable_no_encoded_sound = 6,
	k_speakers_kind = 0xffff,       // the bits that say which speakers there are; include/dsound_parameters.h explains all of them
	k_speakers_mono = 1
};

// Returns the owner's sound settings, corrected for the video cable that the console found when it started. A cable with one sound
// channel makes the result mono; with one that carries no encoded sound only the kind of the speakers counts. Settings that cannot
// be read count as 0, which is stereo, and are corrected for the cable, too.
// @retail 0x3739fa
extern "C" unsigned long __stdcall XGetAudioFlags()
{
	unsigned long flags, type;
	if (ExQueryNonVolatileSetting_2d6f9c(XC_AUDIO, &type, &flags, sizeof(flags), 0) < 0)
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
