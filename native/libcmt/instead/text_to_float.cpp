//== line: 		carry = lost << (32 - bits);
		// the processor of the console takes a shift by 32 for one by 0; here `& 31` says so. `lost` is 0 then
		carry = lost << (32 - bits & 31);
