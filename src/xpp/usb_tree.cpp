// Walking the tree of nodes. A file of its own: the callers do not see these functions.
// @flags /O1 /Oi /Ob1
#include "xl.h"
#include "xpp_lib.h"

c_node *c_node::get_parent_40b0d2()
{
	if (parent != 0x80)
		return &usb_nodes_484090.nodes[parent];
	return 0;
}

c_node *c_node::get_child_40b0e9()
{
	if (child != 0x80)
		return &usb_nodes_484090.nodes[child];
	return 0;
}

c_node *c_node::get_sibling_40b100()
{
	if (sibling != 0x80)
		return &usb_nodes_484090.nodes[sibling];
	return 0;
}
