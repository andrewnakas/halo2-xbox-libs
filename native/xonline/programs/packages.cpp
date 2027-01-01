// The program of the run `packages`: gets a packed file piece by piece and unpacks it with lzx.cpp, as the installation of a download does with
// the blocks of a cabinet. native/xonline/tests/packed_file.py has packed it.
#include "made_up_service.h"

enum { k_window = 0x10000, k_block = 0x8000, k_piece = 1200, k_most_packed = k_block + 0x1800, k_most_blocks = 16 };

struct s_question { dword block, offset; };     // block k_no_block: the sizes of all blocks
const dword k_no_block = 0xffffffff;

void packages()
{
	static byte window[k_window], packed[k_most_packed + 4], plain[k_block];
	static s_unpacker unpacker;
	static struct { dword unpacked, packed; } blocks[k_most_blocks];
	s_sha sha;
	byte digest[20];
	dword total = 0;
	start_at(ADDRESS(192, 0, 2, 1), 0, 0, 0);
	start_client();
	s_question question = { k_no_block, 0 };
	dword count = ask_server(k_package_port, &question, sizeof(question), blocks, sizeof(blocks)) / sizeof(blocks[0]);
	// A new folder starts with zero code lengths and no error, even when the caller reuses the unpacker.
	memset(unpacker.main_lengths, 8, sizeof(unpacker.main_lengths));
	memset(unpacker.length_lengths, 7, sizeof(unpacker.length_lengths));
	unpacker.failed = true;
	unpacker.translated_size = 123;
	note("%u blocks, the unpacker is ready: %u", count, g_online.lzx_init(window, sizeof(window), &unpacker));
	note("initial lengths %u %u, error %u, translation size %u", unpacker.main_lengths[0], unpacker.length_lengths[0],
		unpacker.failed, unpacker.translated_size);
	XcSHAInit_2d6f90(&sha);
	for (question.block = 0; question.block < count; question.block++)
	{
		dword size = blocks[question.block].packed, written = k_block;
		for (question.offset = 0; question.offset < size;)
		{
			dword received = ask_server(k_package_port, &question, sizeof(question), packed + question.offset, k_piece);
			if (received == 0)
				stop_with("a piece of the file does not come", question.offset);
			question.offset += received;
		}
		bool good = g_online.lzx_unpack(&unpacker, blocks[question.block].unpacked, packed, size, plain, &written);
		XcSHAUpdate_2d6f8a(&sha, plain, written);
		total += written;
		note("block %u: %u, %u bytes from %u", question.block, good, written, size);
		note("frame %u, position %u, distances %u %u %u", unpacker.frame, unpacker.position,
			unpacker.last_offsets[0], unpacker.last_offsets[1], unpacker.last_offsets[2]);
	}
	XcSHAFinal_2d6f84(&sha, digest);
	note_bytes("SHA-1 of the whole file", digest, sizeof(digest));
	note("%u bytes", total);
	stop_client();
	stop_network();
}
