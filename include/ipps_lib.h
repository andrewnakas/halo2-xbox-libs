// Intel's signal processing library as far as the chat codec uses it: the Fourier transform of real numbers and a few vector functions.
// The names that begin with ipps are the public ones; those inside the library are ours. The files with these functions are fft_*.asm and
// vector_*.asm in src/xvoice.
#pragma once

// Where a transform divides by its length, for ippsFFTInitAlloc_R_32f. (1: forward, 4: both by its root; not used here.)
#define k_fft_divide_inverse 2
#define k_fft_no_division 8

typedef struct s_fft_spec s_fft_spec;   // see fft_real.asm

// All return 0, or a number below 0 for a wrong argument or without memory; a count below 1 is a wrong argument. A transform takes n = 2^order
// real numbers, order 0 to 30. `out` of the forward one gets n / 2 + 1 complex numbers, real part first, so it needs room for n + 2 floats
// (for order 0 one number, 2 floats); these are `in` of the inverse one, which does not look at the imaginary parts of the first and the
// last. `in` and `out` may be the same. `work` is ippsFFTGetBufSize_R_32f bytes long, or 0:
// then the transform allocates it itself.
int __stdcall ippsFFTInitAlloc_R_32f(s_fft_spec **spec, int order, int flag, int hint);
int __stdcall ippsFFTGetBufSize_R_32f(const s_fft_spec *spec, int *size);
int __stdcall ippsFFTFree_R_32f(s_fft_spec *spec);
int __stdcall ippsFFTFwd_RToCCS_32f(const float *in, float *out, const s_fft_spec *spec, unsigned char *work);
int __stdcall ippsFFTInv_CCSToR_32f(const float *in, float *out, const s_fft_spec *spec, unsigned char *work);
int __stdcall ippsCopy_16sc(const void *in, void *out, int count);     // elements of 4 bytes
int __stdcall ippsDotProd_32f(const float *a, const float *b, int count, float *sum);
// Finds the largest element, the first of several; if that is 0 and the vector has -0 too, it may be a later one. index: 0 if it is not wanted.
// The table of functions names it MinIndx, which would be the smallest; so the callers here use a name that is true.
int __stdcall ippsMinIndx_32f(const float *values, int count, float *value, int *index);
#define vector_find_largest ippsMinIndx_32f

// For the checker: the functions of the .asm files.
// @symbol _ippsCopy_16sc@12 0x352998
// @symbol _copy_bytes_by_page 0x352a38
// @symbol _fft_complex_1 0x352b78
// @symbol _fft_complex_scaled_1 0x352b98
// @symbol _fft_complex_2 0x352bc8
// @symbol _fft_complex_scaled_2 0x352c18
// @symbol _fft_complex_forward_4 0x352c88
// @symbol _fft_complex_inverse_4 0x352d48
// @symbol _fft_complex_forward_scaled_4 0x352e08
// @symbol _fft_complex_inverse_scaled_4 0x352ef8
// @symbol _fft_complex_forward_8 0x352fe8
// @symbol _fft_complex_inverse_8 0x3532c8
// @symbol _fft_complex_forward_scaled_8 0x3535a8
// @symbol _fft_complex_inverse_scaled_8 0x3538d8
// @symbol _fft_split_1 0x353c08
// @symbol _fft_split_scaled_1 0x353c28
// @symbol _fft_split_2 0x353c68
// @symbol _fft_split_scaled_2 0x353cc8
// @symbol _fft_split_forward_4 0x353d38
// @symbol _fft_split_inverse_4 0x353e08
// @symbol _fft_split_forward_scaled_4 0x353ed8
// @symbol _fft_split_inverse_scaled_4 0x353fc8
// @symbol _fft_split_forward_8 0x3540b8
// @symbol _fft_split_inverse_8 0x354368
// @symbol _fft_split_forward_scaled_8 0x354618
// @symbol _fft_split_inverse_scaled_8 0x354908
// @symbol _fft_real_2 0x354bf8
// @symbol _fft_real_scaled_2 0x354c28
// @symbol _fft_real_forward_4 0x354c68
// @symbol _fft_real_inverse_4 0x354cc8
// @symbol _fft_real_forward_scaled_4 0x354d38
// @symbol _fft_real_inverse_scaled_4 0x354da8
// @symbol _fft_real_forward_8 0x354e28
// @symbol _fft_real_inverse_8 0x354f28
// @symbol _fft_real_forward_scaled_8 0x355058
// @symbol _fft_real_inverse_scaled_8 0x355188
// @symbol _fft_make_complex_tables 0x3552d8
// @symbol _fft_delete_spec 0x3553e8
// @symbol _ippsFFTInitAlloc_R_32f@16 0x3554b8
// @symbol _ippsFFTFwd_RToCCS_32f@16 0x355708
// @symbol _ippsFFTInv_CCSToR_32f@16 0x3559f8
// @symbol _ippsFFTGetBufSize_R_32f@8 0x355cf8
// @symbol _ippsFFTFree_R_32f@4 0x355d38
// @symbol _fft_real_scaled_1 0x355d78
// @symbol _fft_real_1 0x355d98
// @symbol _ippsDotProd_32f@16 0x355db8
// @symbol _ippsMinIndx_32f@16 0x356e24
// @symbol _find_largest_float 0x356ec4
// @symbol _copy_bytes 0x35bb50
// @symbol _clear_bytes 0x35bd62
// @symbol _fill_bytes 0x35be95
// @symbol _fill_words 0x35bfd3
// @symbol _fill_dwords 0x35c140
// @symbol _fill_qwords 0x35c290
// @symbol _fill_qword_pairs 0x35c3a0
// @symbol _prefetch_for_one_use 0x35c4a0
// @symbol _prefetch_to_all_caches 0x35c4f0
// @symbol _stream_copy_bytes 0x35c540
// @symbol _stream_clear_bytes 0x35c682
// @symbol _stream_fill_bytes 0x35c7b3
// @symbol _stream_fill_words 0x35c8f1
// @symbol _stream_fill_dwords 0x35ca60
// @symbol _stream_fill_qwords 0x35cbc0
// @symbol _stream_fill_qword_pairs 0x35ccd0
// @symbol _fft_make_swap_table 0x35cdc4
// @symbol _fft_make_order_table 0x35cec4
// @symbol _fft_make_sine_table 0x35cf74
// @symbol _fft_make_joining_factors 0x35d034
// @symbol _fft_forward_halves 0x35d264
// @symbol _fft_inverse_halves 0x35d3a4
// @symbol _fft_forward_by_halves 0x35d4e4
// @symbol _fft_inverse_by_halves 0x35d534
// @symbol _fft_make_matrix_factors 0x35d584
// @symbol _fft_make_long_tables 0x35da74
// @symbol _fft_forward_matrix 0x35db14
// @symbol _fft_forward_long 0x35de04
// @symbol _fft_inverse_matrix 0x35de74
// @symbol _fft_inverse_long 0x35e164
// @symbol _fft_make_pass_factors 0x35e1d4
// @symbol _ippsMalloc_8u@4 0x35e6b4
// @symbol _ippsMalloc_32u@4 0x35e6f4
// @symbol _ippsFree@4 0x35e734
// @symbol _fft_make_real_factors 0x35e764
// @symbol _fft_make_spectrum_factors 0x35e994
// @symbol _swap_order_4 0x35eb50
// @symbol _swap_order_8 0x35ec40
// @symbol _swap_order_16 0x35edd0
// @symbol _swap_order_complex 0x35ef60
// @symbol _swap_order_double 0x35f0d0
// @symbol _swap_order_complex_double 0x35f170
// @symbol _copy_order_4 0x35f240
// @symbol _copy_order_8 0x35f320
// @symbol _copy_order_16 0x35f480
// @symbol _copy_order_float 0x35f6d0
// @symbol _copy_order_complex 0x35f790
// @symbol _copy_order_double 0x35f990
// @symbol _copy_order_complex_double 0x35fa50
// @symbol _fft_radix4_forward_to 0x35fba0
// @symbol _fft_radix4_forward 0x360710
// @symbol _fft_radix4_inverse_to 0x3612c0
// @symbol _fft_radix4_inverse 0x361e30
// @symbol _fft_split_radix4_forward_to 0x3629e0
// @symbol _fft_split_radix4_forward 0x363450
// @symbol _fft_split_radix4_inverse_to 0x364070
// @symbol _fft_split_radix4_inverse 0x364ae0
// @symbol _scale_floats 0x365700
// @symbol _multiply_complex 0x365790
// @symbol _fft_recombine_real 0x3659b0
// @symbol _fft_recombine_real_to 0x365c20
// @symbol _sum_products_float 0x365ee0
// @symbol _sum_products_complex 0x366020
// @symbol _sum_products_real_complex 0x366120
// @symbol _sum_products_short_scaled 0x366230
// @symbol _sum_products_complex_short_scaled 0x366370
// @symbol _sum_products_real_complex_short_scaled 0x366480
// @symbol _sum_products_short 0x366590
// @symbol _sum_products_real_complex_short 0x366680
// @symbol _sum_products_complex_short 0x366780
// @symbol _ippsMax_32f@12 0x366b4c
// @symbol _smallest_short_of_blocks 0x366ba2
// @symbol _largest_short_of_blocks 0x366c12
// @symbol _find_short 0x366c83
// @symbol _smallest_float_of_blocks 0x366d42
// @symbol _largest_float_of_blocks 0x366da1
// @symbol _find_dword 0x366e03
// @symbol _find_smallest_float_x87 0x366eb4
// @symbol _find_largest_float_x87 0x366efd
// @symbol _find_smallest_double_x87 0x366f4d
// @symbol _find_largest_double_x87 0x366f9d
// @symbol _fft_columns_to_rows 0x36a180
// @symbol _fft_split_columns_to_rows 0x36a700
// @symbol _fft_rows_to_columns 0x36acf0
// @symbol _fft_split_rows_to_columns 0x36aea0
// @symbol _fft_forward_join_halves 0x36af90
// @symbol _fft_inverse_join_halves 0x36b3d0
// @symbol _fft_split_forward_join_halves 0x36b810
// @symbol _fft_split_inverse_join_halves 0x36ba60
// @symbol _vector_smallest_float 0x36bcb0
// @symbol _vector_smallest_double 0x36bda0
// @symbol _vector_smallest_short 0x36bfa0
// @symbol _vector_largest_float 0x36c070
// @symbol _vector_largest_double 0x36c160
// @symbol _vector_largest_short 0x36c360
