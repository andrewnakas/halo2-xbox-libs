//== log2_fast
	int exponent;
	double part = frexp(value, &exponent);      // from 0.5 to below 1

	return (float)(exponent - 1 + (2.0 * part - 1.0));
//== exp2_fast
	float rest;

	bits = (int)value;
	rest = (float)((double)value - bits + 1.0);
	bits = ((bits + k_float_bias) << k_float_fraction_bits) & k_float_exponent;
	bits |= *(int *)&rest & k_float_fraction;
	return *(float *)&bits;
