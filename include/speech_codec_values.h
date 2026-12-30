// What the speech codec says to the voice engine, which keeps voice mails with it: for wmav_lib.h, the header of the codec in C, and
// src/xvoice/voice_codecs.cpp, the side of the engine in C++. Only macros, which declare nothing.
#pragma once

#define k_wmav_nothing_left 4                             // no failure: the packet, or the whole stream, is used up
#define k_wmav_fail ((long)0x80004005)
#define k_wmav_need_data ((long)0x80040004)               // the packet is used up: give the next one, or go on without if it was the last

#define k_wmav_speech_only 1                              // s_wmav_format::mode: no music
