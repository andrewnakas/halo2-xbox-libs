//== line: 	high = (s16)(1 << ((s8)total - 1));
	high = (s16)(1 << ((s8)total - 1 & 31));          // the old processor counts so by itself. With a `total` of 0 nothing looks at the result
