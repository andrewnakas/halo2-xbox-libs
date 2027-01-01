//== round_float
	(void)result;
	return (int)llrint(x);          // to 32 bits in two steps: a number that is too large loses its upper half, as in the original
