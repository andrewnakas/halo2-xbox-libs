//== D3DDevice_SetRenderState_Simple, all of it
	while (g_device.put + 2 >= g_device.limit)
		D3DDevice_MakeSpace();
	push_dword *push = g_device.put;
	push[0] = header;
	push[1] = value;
	g_device.put = push + 2;
