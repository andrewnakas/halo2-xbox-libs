//== in front
// The value of a polynomial at one step of the search in lpc_to_lsf: the first cosine, the weighted remaining cosines and the constant term.
static double value_at_step(const float *row, const float *polynomial, int half)
{
	double sum = row[0];
	int k;

	for (k = 1; k < half; k++)
		sum += (double)row[k] * polynomial[k - 1];
	return sum + polynomial[half - 1];
}
//== lpc_to_lsf
			here = (float)value_at_step((const float *)g_cosines_10 + 5 * i, polynomial, 5);
			i++;
//== lpc_to_lsf, piece 2
				reference = before = (float)value_at_step((const float *)g_cosines_10 + 5 * (i - 1), polynomial, 5);
//== lpc_to_lsf, piece 3
			here = (float)value_at_step((const float *)g_cosines_16 + 8 * i, polynomial, 8);
			i++;
//== lpc_to_lsf, piece 4
				reference = before = (float)value_at_step((const float *)g_cosines_16 + 8 * (i - 1), polynomial, 8);
