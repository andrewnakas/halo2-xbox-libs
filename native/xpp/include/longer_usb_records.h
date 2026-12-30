// The records of the USB library that are longer with 64 bits, because they keep whole addresses: for longer_records.h of this library and of the voice engine,
// which uses it. longer_network_records.h of native/xnet says when a record belongs in such a list. Of three the USB chip reads the front, which has short
// addresses and stays as it is. What a device gets or sends must not grow.
#pragma once

#include "list_of_longer_records.h"

// requests, and what the drivers need
LONGER(s_request);
LONGER(s_request_queue);
LONGER(s_transfer_request);
LONGER(s_close_request);
LONGER(s_short_request);
LONGER(s_isochronous_buffer);
LONGER(s_preallocation);
LONGER(c_needs);
LONGER(s_driver);
// the tree of devices
LONGER(s_controller);
LONGER(c_node);
LONGER(c_nodes);
LONGER(s_hub);
// the host controller: the chip reads the front of the first three
LONGER(s_endpoint);
LONGER(s_transfer_descriptor);
LONGER(s_isochronous_descriptor);
LONGER(s_interval);
LONGER(s_host);
LONGER(s_host_globals);
// gamepads
LONGER(s_report);
LONGER(s_input_type);
LONGER(s_input_device);
LONGER(s_input);
LONGER(s_feedback);
// memory units
LONGER(s_unit_socket);
LONGER(s_transfer);
LONGER(s_unit);
LONGER(s_io_stack);
LONGER(s_unit_globals);
// headsets
LONGER(s_media_packet);
LONGER(c_media_object);
LONGER(s_packet_entry);
LONGER(s_packet_list);
LONGER(s_voice_transfer);
LONGER(s_voice_stream);
LONGER(c_communicator);
