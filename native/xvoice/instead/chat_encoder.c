//== line: 			*out = envelope[(short)(i * scale)];
			// Left out: this value may come from behind the end of `envelope`, and the next lines store the right one over it. A compiler
			// of today may take the read as a proof that the index is small enough, and drop the test below.
