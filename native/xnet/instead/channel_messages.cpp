//== line: 			channel->remote_port = (word)(dword &)port;    // read as a whole dword: only this gives the code of the original (docs/STEERED.md)
			channel->remote_port = port;                   // which has 16 bits
