// Walking the tree of nodes: parent, first child, next sibling. Each returns 0 if there is none. A file of its own: the callers must
// not see these bodies, or the compiler would use what it learns from them.
// @flags /O1 /Oi /Ob1
#include "xl.h"
#include "xpp_lib.h"

// Returns the node above this one: the hub or the device that it belongs to.
// @retail 0x40b0d2
c_node *c_node::get_parent()
{
	if (parent != k_node_none)
		return &g_usb_nodes.nodes[parent];
	return 0;
}

// Returns the first node below this one.
// @retail 0x40b0e9
c_node *c_node::get_child()
{
	if (child != k_node_none)
		return &g_usb_nodes.nodes[child];
	return 0;
}

// Returns the next node with the same parent.
// @retail 0x40b100
c_node *c_node::get_sibling()
{
	if (sibling != k_node_none)
		return &g_usb_nodes.nodes[sibling];
	return 0;
}
