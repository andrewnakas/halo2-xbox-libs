// The C versions of the assembly inside of the two voice codecs: the one for the chat (chat_), and the one for voice mail (speech_). The words are
// those of include/chat_codec.h and include/wmav_lib.h.
#ifndef IN_C_XVOICE_CODECS_H
#define IN_C_XVOICE_CODECS_H

// speech_vectors.c, speech_lsf.c, speech_post_filter.c, speech_filters.c
float float_dot_product(const float *a, const float *b, short count);
float chebyshev_value(float x, const float *polynomial, int order);
void spectrum_multiply(float *spectrum, const float *factor);
void synthesis_filter(float *to, const float *from, const float *filter, float *history, short count, short order, short load, short save);
int prediction_filter(float *to, const float *from, const float *filter, float *history, unsigned short count, unsigned short order);

// chat_pitch_list.c
#define k_pitch_count 89                 // pitches that are tried
float pitch_rate(float pitch, const int *peaks, int peak_count, const float *levels, int count, float scale);
void pitch_rate_all(float *scores, const int *peaks, int peak_count, const float *levels, int count, float scale);

#endif
