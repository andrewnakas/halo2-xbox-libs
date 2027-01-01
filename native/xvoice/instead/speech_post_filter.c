//== #define EXP2_OF_PRODUCT
//== keep_loudness
	{
		double in = 0.0, out = 0.0;

		for (i = 0; i < left; i++)
		{
			in += fabs(input[i]);
			out += fabs(values[i]);
		}
		in_sum = (float)in;
		out_sum = (float)out;
	}
//== formant_filter_response
	spectrum[0] = (float)(g_log10_of_2 * log2(fabs(spectrum[0])) * g_decibels_of_amplitude);
	for (i = 1; i < k_spectrum_values - 1; i++)
	{
		double power = (double)spectrum[2 * i] * spectrum[2 * i] + (double)spectrum[2 * i + 1] * spectrum[2 * i + 1];

		spectrum[i] = (float)(g_log10_of_2 * log2(power) * g_decibels_of_power);
	}
	spectrum[i] = (float)(g_log10_of_2 * log2(fabs(spectrum[2 * i])) * g_decibels_of_amplitude);
//== formant_filter_response, piece 2
	for (i = 0; i < k_spectrum_values; i++)
		spectrum[i] = (float)exp2(exponent * log2(((double)spectrum[i] - least) * one_by_range + g_tenth));
//== formant_filter_response, piece 3
	for (i = 0; i < k_spectrum_values; i++)
		spectrum[i] = (float)exp2((double)spectrum[i] * to_power_of_10 * log2(g_ten));
//== formant_filter_response, piece 4
	for (i = 0; i < k_spectrum_values; i++)
	{
		response[2 * i] = (float)(cos(phases[i]) * amplitudes[i]);
		response[2 * i + 1] = (float)(sin(phases[i]) * amplitudes[i]);
	}
