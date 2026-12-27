// Walking the tree of nodes. A file of its own: the callers do not see these functions.
// @flags /O1 /Oi /Ob1
#include "xl.h"
#include "xpp_lib.h"

// @retail 0x40b0d2
c_node *c_node::get_parent()
{
	if (parent != 0x80)
		return &g_usb_nodes.nodes[parent];
	return 0;
}

// @retail 0x40b0e9
c_node *c_node::get_child()
{
	if (child != 0x80)
		return &g_usb_nodes.nodes[child];
	return 0;
}

// @retail 0x40b100
c_node *c_node::get_sibling()
{
	if (sibling != 0x80)
		return &g_usb_nodes.nodes[sibling];
	return 0;
}
