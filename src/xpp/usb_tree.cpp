// Walks the tree of nodes: parent, first child, next sibling. The three functions are in a file of their own because the
// compiler must not see their bodies when it compiles the callers: it would use what it learns from them and make other code.
// @flags /O1 /Oi /Ob1
#include "xl.h"
#include "xpp_lib.h"

// Returns the node above this one: the hub or the device that it belongs to. Returns 0 for a root hub, and for a node that was
// taken out of the tree. Not for a free node, which keeps the link of the free list in this place.
// @retail 0x40b0d2
c_node *c_node::get_parent()
{
	if (parent != k_node_none)
		return &g_usb_nodes.nodes[parent];
	return 0;
}

// Returns the first node below this one, or 0 if there is none. Not for a node that stands for an interface: it keeps the number
// of the interface in the place of this link.
// @retail 0x40b0e9
c_node *c_node::get_child()
{
	if (child != k_node_none)
		return &g_usb_nodes.nodes[child];
	return 0;
}

// Returns the next node with the same parent, or 0 if this is the last one.
// @retail 0x40b100
c_node *c_node::get_sibling()
{
	if (sibling != k_node_none)
		return &g_usb_nodes.nodes[sibling];
	return 0;
}
