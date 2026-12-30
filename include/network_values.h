// Numbers with which the network library (src/xnet) and the online library (src/xonline) talk to each other. Only macros, which declare
// nothing: the number of declarations in front of a class can change its code.
#pragma once

// What the home router does with our port: the result of network_test_router
#define k_router_none 0                // the server sees our own address
#define k_router_open 1                // it passes on what comes for our port, or this could not be tested: there is no second server, or the
                                       // channel to it was lost
#define k_router_silent 2              // the second server did not answer the echo
#define k_router_many_ports 3          // the router gives us another port for each target; also if there is no server to ask
#define k_router_unknown 4             // not known yet: ask again

// The services by number: a service is a server of the online service for one subject
#define k_service_presence   1         // who is there; also the target of probe_online_service in the network library
#define k_service_texts      2         // gives the names of titles, checks whether texts are allowed
#define k_service_content    4
#define k_service_matches    6
#define k_service_stats      7
#define k_service_feedback   8
#define k_service_signatures 12
#define k_service_file_names 14
#define k_service_storage    15
#define k_service_arbitration 16
#define k_service_not_for_router_test 17   // the test of the router does not ask its servers; which service it is does not show here
#define k_service_messages   18
#define k_service_teams      19
#define k_service_probe      20        // the second server that finds out the kind of router
#define k_service_count      21        // one more than the largest number

#define k_online_id_size 20            // bytes of the number by which the online service knows a console
#define k_never 0xffffffff             // as the time of a timer: stops it

// An option of sockets, for setsockopt: the socket may talk to anybody without protection. The value has to be the address of the online library's
// client object, as a proof that the caller may ask for it, and its size 4 bytes
#define k_option_plain 0x4001
#define k_option_plain_size 4
