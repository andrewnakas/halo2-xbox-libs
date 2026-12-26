// Start of the USB host stack: what the drivers need, the controllers, the tree of nodes.
// @flags /O1 /Oi /Ob1
#include "xl.h"
#include "xpp_lib.h"

extern byte data_484088;          // number of host controllers

void __stdcall function_408c57(dword count, s_preallocation *types)
{
	c_needs needs(count, types);
	for (s_driver **driver = data_4086d4; driver < data_4086ec; driver++)
		if (*driver != 0)
			(*driver)->start(&needs);
	needs.function_408f92();
	function_40917e(&needs.pool);
	data_484090.function_4090db(needs.node_count, needs.field_a1);
	data_484088 = 0;
	function_40918a();
}

void __stdcall function_408cd0(s_resources *resources, dword size)
{
	dword total = size + sizeof(s_controller);
	s_controller *controller = (s_controller *)function_40c1e9(total, 'DBSU');
	if (controller != 0)
	{
		memset(controller, 0, total);
		data_484088++;
		controller->index = data_484088;
		controller->root = data_484090.function_40aff0();
		controller->root->type = 0;
		controller->root->child = 0x80;
		controller->root->parent = 0x80;
		controller->root->sibling = 0x80;
		controller->root->controller = controller;
		function_4091cc(HOST(controller), (byte)controller->index, resources);
	}
}

dword c_needs::function_408d4d(void *type)
{
	if (types == 0)
		return 0;
	for (dword i = 0; i < type_count; i++)
		if (types[i].type == type)
			return types[i].count;
	return 0;
}

long c_needs::function_408d84()
{
	return types == 0;
}

__forceinline void raise(byte *most, byte value)
{
	if (value > *most)
		*most = value;
}

// keeps the four largest values of a field, sorted downwards, together with `count` new ones
#define INSERT(field) \
{ \
	i = 0; \
	left = count; \
	while (left && i < 4) \
	{ \
		if (list[i].field > need->field) \
			i++; \
		else \
		{ \
			for (dword j = 4; j > i; j--) \
				list[j].field = list[j - 1].field; \
			list[i++].field = need->field; \
			left--; \
		} \
	} \
}

void c_needs::function_408d90(s_need *need)
{
	dword i, left;
	dword count = need->count;
	s_need *list;
	switch (need->type)
	{
	case 2:
		list = other;
		raise(&more[0].field_2, need->field_2);
		if (need->count > 4)
		{
			need->count -= 4;
			need->type = 1;
			function_408d90(need);
			need->count += 4;
			count -= 4;
			need->type = 2;
		}
		break;
	case 1:
		list = more;
		break;
	case 0:
		list = normal;
		break;
	}
	raise(&list[0].field_2, need->field_2);
	INSERT(field_3)
	INSERT(field_4)
	INSERT(field_5)
	INSERT(field_8)
	raise(&pool.field_c, need->field_6);
	raise(&pool.field_d, need->field_7);
	raise(&pool.field_e, need->field_9);
}

void c_needs::function_408f92()
{
	dword a = 0;
	dword b = 0;
	dword c = 0;

	node_count = 0x10;
	if (data_4086f0)
		node_count = 0x30;
	s_need *needs = normal;       // the three lists in one
	node_count += (needs[0].field_2 + needs[5].field_2 + needs[10].field_2) * 4 + 3;
	raise(&field_a1, normal[0].field_2);
	raise(&field_a1, other[0].field_2);
	raise(&field_a1, more[0].field_2);
	node_count += field_a1;
	for (dword i = 0; i < 4; i++)
	{
		c += normal[i].field_5 + other[i].field_5 + more[i].field_5;
		a += normal[i].field_3 + other[i].field_3 + more[i].field_3;
		b += normal[i].field_4 + other[i].field_4 + more[i].field_4;
		pool.field_4 += normal[i].field_8;
		pool.field_4 += other[i].field_8;
		pool.field_4 += more[i].field_8;
	}
	if (data_4086f0)
	{
		c += 13;
		a += 13;
	}
	else
	{
		c += 5;
		a += 5;
	}
	a++;
	if (pool.field_c < 13)
		pool.field_c = 13;
	dword endpoints = a + b;
	pool.field_8 = endpoints + c * 3 + pool.field_d + pool.field_c;
	pool.field_0 = endpoints + c;
}

__forceinline void *operator new[](unsigned int size, dword tag) { return function_40c1e9(size, tag); }

extern "C" void __stdcall function_40cf98(KDPC *, void *, void *, void *);

void c_nodes::function_4090db(dword node_count, dword field)
{
	busy = 0;
	free = 0;
	count = (byte)node_count;
	waiting = 0;
	current = 0;
	nodes = new('DBSU') c_node[count];
	field_7b = (byte)field;
	for (signed char i = 0; i < count - 1; i++)
		nodes[i].parent = i + 1;
	KeInitializeDpc(&dpc, function_40cf98, 0);
	KeInitializeTimerEx(&timer, (TIMER_TYPE)0);
}

