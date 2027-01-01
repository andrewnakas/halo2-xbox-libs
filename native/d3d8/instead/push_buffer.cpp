//== d3d_wait_for_fence
			// Nothing: it leaves MMX mode, which the code here does not use.
//== d3d_wait_for_fence, piece 2
		// Nothing, see above.
//== d3d_flush_write_buffer
	// Nothing: the processor would finish its writes to memory. Here nobody looks at the memory at the same time.
//== copy_pairs
	memcpy((void *)(push + 1), indices, pairs * 4);
//== copy_blocks
	memcpy((void *)(push + 1), indices, pairs * 4);
//== D3DDevice_DrawIndexedVertices
		// Nothing, see d3d_wait_for_fence.
