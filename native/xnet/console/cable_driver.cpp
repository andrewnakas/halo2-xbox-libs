// The driver for the end of the made-up cable, in the place of the network chip: what every port has to write for its own chip. The library
// finds it in the block of the processor (network_driver) and then touches no chip; xnet.h says at s_driver what each function has to do.
//
// The way out: the library calls `send` for each packet as long as `send_ready` allows it. The packet belongs to the driver until it has left on
// the cable; then the driver gives it back with packet_sent. If `send_ready` had to say no, the driver calls has_room afterward.
// The way in: the driver takes only packets for this console and for everybody, and hands each to packet_received, at DISPATCH_LEVEL.
#include "console.h"

enum
{
	k_driver_magic = 0x58424436,      // these two numbers are asked for in chip.cpp
	k_driver_more_magic = 0x58424456,
	k_driver_version = 2,             // it has all functions
	k_driver_broadcast = 1,           // for packet_received: the packet went to everybody
	k_most_under_way = 32,
	k_least_packet = 42,              // Ethernet header and ARP message; anything smaller is dropped
};

class c_cable_driver : public s_driver
{
public:
	virtual long start(dword receives, dword sends, s_mac *mac, dword *connected);
	virtual void run(void *adapter);
	virtual void stop();
	virtual void send(s_packet *packet, void *data, dword size);
	virtual long send_ready();
	virtual void set_mac(const s_mac *mac, const s_mac *old);
	virtual void flush();

	void receive(const void *data, dword size);
	void send_done(bool all);

	s_adapter *adapter;           // the library's side; 0 while it does not run
	s_mac mac;                    // which packets are for us
	bool room_wanted;             // send_ready has said no
	dword most_under_way;
	dword count;                  // packets that are on their way out, the oldest one first
	struct { s_packet *packet; void *data; dword size; int64 done; } under_way[k_most_under_way];
	KTIMER timer;                 // stands for the interrupt of a chip that has sent a packet
	KDPC send_call;

private:
	void start_timer();
};
static c_cable_driver g_driver;

static void NTAPI packet_has_left(KDPC *, void *driver, void *, void *)
{
	((c_cable_driver *)driver)->send_done(false);
}

s_driver *cable_driver()
{
	g_driver.magic = k_driver_magic;
	g_driver.more_magic = k_driver_more_magic;
	g_driver.version = k_driver_version;
	return &g_driver;
}

long c_cable_driver::start(dword, dword sends, s_mac *own, dword *is_connected)
{
	memcpy(&mac, g_setup.mac, sizeof(mac));
	*own = mac;
	*is_connected = cable_is_in();
	most_under_way = MIN(sends, k_most_under_way);
	count = 0;
	room_wanted = false;
	KeInitializeDpc(&send_call, packet_has_left, this);
	KeInitializeTimerEx(&timer, NotificationTimer);
	return 0;
}

void c_cable_driver::run(void *library)
{
	adapter = (s_adapter *)library;
}

// Ends the driver. What is still on its way out goes back to the library, or its memory would be lost.
void c_cable_driver::stop()
{
	send_done(true);
	KeCancelTimer(&timer);
	KeRemoveQueueDpc(&send_call);
	adapter = 0;
}

// Starts the timer for the oldest packet. An earlier start is replaced.
void c_cable_driver::start_timer()
{
	LARGE_INTEGER due;
	due.QuadPart = MIN(kernel_time() - under_way[0].done, -1);           // below 0: from now on. On a real clock that moment can be over already
	KeSetTimerEx(&timer, due, 0, &send_call);
}

// Takes a packet. It needs the time that its bits take on the cable, after those of the packets in front of it.
void c_cable_driver::send(s_packet *packet, void *data, dword size)
{
	if (count >= most_under_way)
		stop_with("the library sends although there is no room", count);
	int64 begin = count > 0 ? under_way[count - 1].done : kernel_time();
	under_way[count].packet = packet;
	under_way[count].data = data;
	under_way[count].size = size;
	under_way[count].done = begin + WIRE_BITS(size) / k_bits_per_100ns + 1;
	if (count++ == 0)
		start_timer();
}

long c_cable_driver::send_ready()
{
	if (count < most_under_way)
		return 1;
	room_wanted = true;
	return 0;
}

// Gives the packets back that have left the console by now, or all of them. Without a cable they are lost.
void c_cable_driver::send_done(bool all)
{
	while (count > 0 && (all || under_way[0].done <= kernel_time()))
	{
		s_packet *packet = under_way[0].packet;
		if (cable_is_in())
			frame_goes_out(under_way[0].data, under_way[0].size);
		count--;
		memmove(&under_way[0], &under_way[1], count * sizeof(under_way[0]));
		adapter->packet_sent(packet);
	}
	if (count > 0)
		start_timer();
	if (room_wanted && count < most_under_way && !all)
	{
		room_wanted = false;
		adapter->has_room();
	}
}

void c_cable_driver::flush()
{
	send_done(true);
}

// Sets which packets are for us: `wanted`, or 0 for the console's own address. The new address also has to go to `old`: the library writes it into its
// packets from there, and does not change it itself.
void c_cable_driver::set_mac(const s_mac *wanted, const s_mac *old)
{
	if (wanted != 0)
		mac = *wanted;
	else
		memcpy(&mac, g_setup.mac, sizeof(mac));
	*(s_mac *)old = mac;
}

void c_cable_driver::receive(const void *data, dword size)
{
	// two bytes in front bring the IP header to a multiple of 4
	static struct { word front; byte data[1518]; } room __attribute__((aligned(4)));
	s_ethernet_header *header = (s_ethernet_header *)room.data;
	if (adapter == 0 || !cable_is_in() || size < k_least_packet || size > sizeof(room.data))
		return;
	memcpy(room.data, data, size);
	bool everybody = MAC_IS_EVERYBODY(header->destination);
	if (!everybody && memcmp(&header->destination, &mac, sizeof(mac)) != 0)
		return;
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	adapter->packet_received(everybody ? k_driver_broadcast : 0, header + 1, (word)(size - sizeof(*header)), header->type);
	KfLowerIrql(irql);
}

void cable_driver_receives(const void *data, dword size)
{
	g_driver.receive(data, size);
}

// The functions of the interface itself. Nobody calls them, but a class needs them.
void s_driver::function_00() {}
long s_driver::start(dword, dword, s_mac *, dword *) { return 0; }
void s_driver::run(void *) {}
void s_driver::stop() {}
void s_driver::function_10() {}
void s_driver::send(s_packet *, void *, dword) {}
long s_driver::send_ready() { return 0; }
void s_driver::set_mac(const s_mac *, const s_mac *) {}
void s_driver::flush() {}

bool cable_driver_asks_address(dword *state, dword *address, s_mac *mac)
{
	struct { word nothing; s_mac mac; dword address; } own;             // as s_adapter_address in src/xnet/chip.cpp
	if (g_driver.adapter == 0)
		return false;
	*state = g_driver.adapter->get_address(&own);
	*address = own.address;
	*mac = own.mac;
	return true;
}

// ---- what the kernel knows of the end of the cable

// Tells whether the cable is connected, how fast it is, and that both ends can send at the same time. 0 = it is not connected.
extern "C" DWORD NTAPI PhyGetLinkState(BOOLEAN)
{
	return cable_is_in() ? XNET_ETHERNET_LINK_ACTIVE | XNET_ETHERNET_LINK_100MBPS | XNET_ETHERNET_LINK_FULL_DUPLEX : 0;
}

// Has the chip find out how fast the cable is. Here that is known.
extern "C" NTSTATUS NTAPI PhyInitialize(BOOLEAN, PVOID) { return STATUS_SUCCESS; }
