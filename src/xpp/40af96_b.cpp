// USB host stack: walking the tree of nodes.
// @flags /O1 /Oi
#include "xl.h"
#include "xpp_lib.h"

c_node *c_node::function_40b0d2()
{
	if (parent != 0x80)
		return &data_484090.nodes[parent];
	return 0;
}

c_node *c_node::function_40b0e9()
{
	if (child != 0x80)
		return &data_484090.nodes[child];
	return 0;
}

c_node *c_node::function_40b100()
{
	if (sibling != 0x80)
		return &data_484090.nodes[sibling];
	return 0;
}
