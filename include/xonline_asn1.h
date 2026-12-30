// Common to the files that write and read the ASN.1 messages of the logon: the coder (asn1_*.cpp), the Kerberos messages
// (kerberos_read.cpp, kerberos_write.cpp) and the requests for tickets (kerberos.cpp, kerberos_requests.cpp).
// ASN.1 is a standard way to describe messages by the types of their values. As they are coded here, each value is a tag, which says what
// it is, a length and the contents; the contents of a structure are its members, coded in the same way.
// Kerberos (RFC 4120) names the structures; the first bytes of one, present, say which of its optional members are there.
// Begin with kerberos_requests.cpp: its functions ticket_... and services_ticket_... build a request or read an answer. They fill in or
// get one of the structures below, and kerberos_encode and kerberos_decode turn that into the bytes of a message and back.
#pragma once
#include "xonline_lib.h"
#include "md5.h"
#include "layout_checks.h"

#pragma pack(push, 4)

// ---- the coder

// Make tags as the coder keeps them: the class in the top bits, the number in the low ones.
#define APPLICATION(number) (0x40000000 | (number))
#define CONTEXT(number)     (0x80000000 | (number))
#define k_tag_boolean              1
#define k_tag_integer              2
#define k_tag_bit_string           3
#define k_tag_octet_string         4
#define k_tag_sequence             0x10
#define k_tag_generalized_time     0x18
#define k_tag_general_string       0x1b

// Results, with the names of the public msasn1.h: 0 is good, above 0 a warning, below 0 an error. asn1_encoder_create, asn1_decoder_create,
// asn1_encode and asn1_decode return them, and the two functions .._set_error give back the one that they get. The functions for single values
// return 1 if all is well and 0 after an error, which the coder then holds. A string that comes in parts is the exception: a bad part is passed
// over, so that the reader can return 1 with an error in the decoder, and asn1_read_bytes_at_depth returns k_too_deep if the parts are nested
// too deeply.
#define ASN1_WRN_NOEOD           0x3ea        // 1002: the message ends before the data does
#define ASN1_ERR_EOD             0xfffffc16   // -1002: the data end too early
#define ASN1_ERR_CORRUPT         0xfffffc15   // -1003
#define ASN1_ERR_LARGE           0xfffffc14   // -1004: a value, the message or its depth is too large
#define ASN1_ERR_MEMORY          0xfffffc12   // -1006
#define ASN1_ERR_OVERFLOW        0xfffffc11   // -1007: the buffer of the caller is full
#define ASN1_ERR_BADPDU          0xfffffc10   // -1008: no such type, or it cannot be coded this way
#define ASN1_ERR_BADARGS         0xfffffc0f   // -1009
#define ASN1_ERR_BADTAG          0xfffffc0d   // -1011
#define ASN1_ERR_RULE            0xfffffc0b   // -1013: rules that are not supported

// rules of coding, a bit for each. All messages here are coded by the DER rules, but the reader also takes open lengths and strings in parts,
// which DER does not allow; the packed rules are never used
#define k_rules_packed             3            // the bits of the packed rules (PER), which leave out tags: 1 aligned, 2 unaligned
#define k_rules_ber                0x100        // the basic rules: some values can be written in more than one way
#define k_rules_cer                0x200        // these two are the basic rules with only one way for each value: here with open lengths,
#define k_rules_der                0x400        // here with known ones
#define k_rules_tagged             (k_rules_ber | k_rules_cer | k_rules_der)      // each value has a tag and a length

// what to do with the buffer
#define k_coder_append             1            // go on where the coder is
#define k_coder_from_start         4            // use the present buffer again from its start
#define k_coder_set_buffer         8            // the buffer is the caller's
#define k_coder_own_buffer         0x10         // the coder makes it

struct s_bytes { dword length; byte *data; };
CHECK_SIZE(s_bytes, 0x8);
struct s_bits { dword length; byte *data; }; // length in bits
CHECK_SIZE(s_bits, 0x8);
struct s_asn1_time                // 14 bytes; in a message a time is a text, see asn1_time.cpp
{
	word year;
	byte month, day, hour, minute, second;
	word milliseconds;            // 0x8
	byte utc;                     // 0xa: 1 = the text says that the time is in UTC
	short offset;                 // 0xc: of a local time from UTC, in minutes
};
CHECK_SIZE(s_asn1_time, 0xe);

struct s_arena                    // memory for one message
{
	byte *start;
	byte *end;                    // 0x4
	byte *next;                   // 0x8
};
CHECK_SIZE(s_arena, 0xc);

struct s_encoder;
struct s_decoder;

struct s_encoder                  // 0x3c bytes
{
	s_arena *arena;
	dword magic;                  // 0x4: "ENCD"
	dword version;                // 0x8: as in the public msasn1.h; nothing here uses it
	s_asn_module *module;         // 0xc
	byte *buffer;                 // 0x10
	dword size;                   // 0x14
	dword length;                 // 0x18: used of the buffer, set at the end
	long error;                   // 0x1c: ASN1_..
	dword bit;                    // 0x20: used of the current byte, for the packed rules
	byte *at;                     // 0x24
	dword reserved;               // 0x28: bytes left free at the start of the buffer
	dword rules;                  // 0x2c
	dword flags;                  // 0x30: k_coder_..
	s_encoder *parent;            // 0x34: itself if there is none
	s_encoder *child;             // 0x38
};
CHECK_SIZE(s_encoder, 0x3c);

struct s_decoder                  // 0x54 bytes
{
	s_arena *arena;
	dword magic;                  // 0x4: "DECD"
	dword version;                // 0x8: the same
	s_asn_module *module;         // 0xc
	byte *buffer;                 // 0x10
	dword size;                   // 0x14
	dword length;                 // 0x18: used of the buffer, set at the end
	long error;                   // 0x1c: ASN1_..
	dword bit;                    // 0x20: used of the current byte, for the packed rules
	byte *at;                     // 0x24
	dword rules;                  // 0x28
	dword flags;                  // 0x2c: k_coder_..
	s_decoder *parent;            // 0x30: itself if there is none
	s_decoder *child;             // 0x34
	dword depth;                  // 0x38
	long fixed;                   // 0x3c: values go to memory of the caller
	void *fixed_memory;           // 0x40
	dword fixed_size;             // 0x44
	byte *fixed_next;             // 0x48
	dword fixed_left;             // 0x4c
	dword total;                  // 0x50: bytes that were asked for with this message, in whole dwords; a first piece of fixed memory from
	                              //       asn1_decoder_reallocate counts twice. Nothing here reads it
};
CHECK_SIZE(s_decoder, 0x54);

void __stdcall asn1_decoder_align(s_decoder *decoder);
void __stdcall asn1_encoder_align(s_encoder *encoder);
void __stdcall asn1_encoder_detach(s_encoder *encoder);
void __stdcall asn1_encoder_close(s_encoder *encoder);
void __stdcall asn1_decoder_detach(s_decoder *decoder);
void __stdcall asn1_release_value(s_decoder *decoder, void *value, dword type);
void __stdcall asn1_init_module(s_asn_module *module, dword unused_version, dword rules, dword flags, dword count, const void *const *write,
	const void *const *read, const release_type *release, const dword *sizes, dword name);
dword __stdcall asn1_count_bytes(dword value, const dword *limits, dword count);
void __stdcall asn1_put_length(s_encoder *encoder, dword length, dword bytes);
void __stdcall asn1_copy_bits(byte *to, dword to_bit, const byte *from, dword from_bit, dword count);
long __stdcall asn1_string_length(const char *text);
long __stdcall asn1_encoder_set_error(s_encoder *encoder, long error);
long __stdcall asn1_decoder_set_error(s_decoder *decoder, long error);
long __stdcall asn1_is_digit(char c);
long __stdcall asn1_parse_digits(const char *text, dword count);
long __stdcall asn1_time_to_text(char *text, const s_asn1_time *time);
long __stdcall asn1_text_to_time(s_asn1_time *time, const char *text);
long __stdcall asn1_has_bits(s_decoder *decoder, dword bits);
long __stdcall asn1_finish_packed_decoding(s_decoder *decoder);
long __stdcall asn1_encoder_reserve(s_encoder *encoder, dword bytes);
long __stdcall asn1_decoder_create(s_arena *arena, s_asn_module *module, s_decoder **out, byte *data, dword size, s_decoder *parent);
long __stdcall asn1_finish_decoding(s_decoder *decoder);
long __stdcall asn1_has_bytes(s_decoder *decoder, dword bytes);
long __stdcall asn1_open_contents(s_decoder *decoder, dword length, long open, s_decoder **inner, byte **end);
long __stdcall asn1_read_tag(s_decoder *decoder, dword tag, long *constructed);
long __stdcall asn1_read_length(s_decoder *decoder, dword *length, long *open);
long __stdcall asn1_open_structure(s_decoder *decoder, dword tag, s_decoder **inner, byte **end);
long __stdcall asn1_peek_tag(s_decoder *decoder, dword *tag);
long __stdcall asn1_read_unsigned(s_decoder *decoder, dword tag, dword *value);
long __stdcall asn1_close_structure(s_decoder *decoder, s_decoder *inner, byte *end);
long __stdcall asn1_has_more(s_decoder *decoder, byte *end);
void *__stdcall asn1_decoder_allocate(s_decoder *decoder, dword size);
void *__stdcall asn1_decoder_reallocate(s_decoder *decoder, void *old, dword size);
long __stdcall asn1_finish_packed_encoding(s_encoder *encoder);
long __stdcall asn1_encoder_create(s_arena *arena, s_asn_module *module, s_encoder **out, byte *data, dword size, s_encoder *parent);
long __stdcall asn1_decode(s_decoder *decoder, void **value, dword type, dword flags, byte *data, dword size);
long __stdcall asn1_read_bit_string(s_decoder *decoder, dword tag, s_bits *value, long in_place);
long __stdcall asn1_read_bits(s_decoder *decoder, dword tag, s_bits *value);
long __stdcall asn1_read_text(s_decoder *decoder, dword tag, s_bytes *value);
long __stdcall asn1_read_int(s_decoder *decoder, dword tag, long *value);
long __stdcall asn1_read_string(s_decoder *decoder, dword tag, char **value);
long __stdcall asn1_finish_encoding(s_encoder *encoder);
long __stdcall asn1_write_tag(s_encoder *encoder, dword tag);
long __stdcall asn1_write_length(s_encoder *encoder, dword length);
long __stdcall asn1_write_bool(s_encoder *encoder, dword tag, byte value);
long __stdcall asn1_write_unsigned(s_encoder *encoder, dword tag, dword value);
long __stdcall asn1_read_bytes_at_depth(s_decoder *decoder, dword tag, s_bytes *value, long in_place, dword depth);
long __stdcall asn1_read_byte_string(s_decoder *decoder, dword tag, s_bytes *value, long in_place);
long __stdcall asn1_read_bytes(s_decoder *decoder, dword tag, s_bytes *value);
long __stdcall asn1_begin_structure(s_encoder *encoder, dword tag, dword *mark);
long __stdcall asn1_end_structure(s_encoder *encoder, dword mark);
void *__stdcall asn1_allocate(s_decoder *decoder, dword size);
long __stdcall asn1_encode(s_encoder *encoder, const void *value, dword type, dword flags, byte *data, dword size);
long __stdcall asn1_read_time(s_decoder *decoder, dword tag, s_asn1_time *value);
long __stdcall asn1_write_bytes(s_encoder *encoder, dword tag, dword length, const void *data);
long __stdcall asn1_write_long_bytes(s_encoder *encoder, dword tag, dword length, const byte *data);
long __stdcall asn1_write_bits(s_encoder *encoder, dword tag, dword length, const void *data);
long __stdcall asn1_write_time(s_encoder *encoder, dword tag, const s_asn1_time *value);
long __stdcall asn1_write_int(s_encoder *encoder, dword tag, long value);

// ---- the messages

struct s_int_list { s_int_list *next; long value; };
CHECK_SIZE(s_int_list, 0x8);
struct s_string_list { s_string_list *next; char *value; };
CHECK_SIZE(s_string_list, 0x8);
struct s_typed_bytes { long type; s_bytes data; }; // an address, a key, or data for the preauthentication
CHECK_SIZE(s_typed_bytes, 0xc);
struct s_typed_bytes_list { s_typed_bytes_list *next; s_typed_bytes value; };
CHECK_SIZE(s_typed_bytes_list, 0x10);
struct s_typed_time { long type; s_asn1_time time; };
CHECK_SIZE(s_typed_time, 0x14);
struct s_typed_time_list { s_typed_time_list *next; s_typed_time value; };
CHECK_SIZE(s_typed_time_list, 0x18);
struct s_principal { long type; s_string_list *names; }; // the name of a user or a service
CHECK_SIZE(s_principal, 0x8);

// Bits of present; the first optional member of a structure has 0x80
#define k_encrypted_has_version         0x80
#define k_ticket_has_extensions         0x80
#define k_body_has_client               0x80   // s_kerberos_request_body
#define k_body_has_server               0x40
#define k_body_has_start                0x20
#define k_body_has_renewal              0x10
#define k_body_has_addresses            8
#define k_body_has_authorization        4
#define k_body_has_tickets              2
#define k_request_has_items             0x80   // items: preauthentication
#define k_reply_has_items               0x80
#define k_part_has_key_expiration       0x80   // s_kerberos_reply_part
#define k_part_has_start                0x40
#define k_part_has_renewal              0x20
#define k_part_has_addresses            0x10
#define k_part_has_items                8
#define k_error_has_client_time         0x80
#define k_error_has_client_microseconds 0x40
#define k_error_has_client_realm        0x20
#define k_error_has_client              0x10
#define k_error_has_text                8
#define k_error_has_data                4
#define k_authenticator_has_checksum    0x80
#define k_authenticator_has_key         0x40
#define k_authenticator_has_sequence    0x20
#define k_authenticator_has_authorization 0x10
#define k_receipt_has_key               0x80   // s_application_reply_part
#define k_receipt_has_sequence          0x40
#define k_stamp_has_microseconds        0x80
#define k_wish_has_list                 0x80
#define k_info_has_realm                0x80   // s_ticket_info, first byte
#define k_info_has_client               0x40
#define k_info_has_flags                0x20
#define k_info_has_authenticated        0x10
#define k_info_has_start                8
#define k_info_has_end                  4
#define k_info_has_renewal              2
#define k_info_has_server_realm         1
#define k_info_has_server               0x80   // second byte
#define k_info_has_addresses            0x40
#define k_credentials_has_nonce         0x80   // s_credentials_part
#define k_credentials_has_time          0x40
#define k_credentials_has_microseconds  0x20
#define k_credentials_has_sender        0x10
#define k_credentials_has_receiver      8

struct s_encrypted                // EncryptedData, 0x14 bytes
{
	byte present[1];              // k_encrypted_has_..
	long type;                    // 0x4: of the encryption
	long version;                 // 0x8: of the key
	s_bytes data;                 // 0xc
};
CHECK_SIZE(s_encrypted, 0x14);

struct s_kerberos_ticket          // Ticket, 0x2c bytes
{
	byte present[1];              // k_ticket_has_..
	long version;                 // 0x4
	char *realm;                  // 0x8
	s_principal server;           // 0xc
	s_encrypted data;             // 0x14
	s_typed_bytes_list *extensions; // 0x28
};
CHECK_SIZE(s_kerberos_ticket, 0x2c);

struct s_kerberos_ticket_list { s_kerberos_ticket_list *next; s_kerberos_ticket value; };
CHECK_SIZE(s_kerberos_ticket_list, 0x30);
struct s_kerberos_request_body    // KDC-REQ-BODY, 0x70 bytes
{
	byte present[1];              // k_body_has_..
	s_bits options;               // 0x4
	s_principal client;           // 0xc
	char *realm;                  // 0x14
	s_principal server;           // 0x18
	s_asn1_time start;            // 0x20
	s_asn1_time end;              // 0x2e
	s_asn1_time renewal;          // 0x3c
	long nonce;                   // 0x4c
	s_int_list *encryptions;      // 0x50: the types the client knows
	s_typed_bytes_list *addresses; // 0x54
	s_encrypted authorization;    // 0x58
	s_kerberos_ticket_list *tickets; // 0x6c
};
CHECK_SIZE(s_kerberos_request_body, 0x70);

struct s_kerberos_request         // AS-REQ and TGS-REQ, 0x80 bytes: asks for a ticket
{
	byte present[1];              // k_request_has_..
	long version;                 // 0x4
	long type;                    // 0x8
	s_typed_bytes_list *preauthentication; // 0xc: items that prove who asks, or say more about the request: k_item_..
	s_kerberos_request_body body; // 0x10
};
CHECK_SIZE(s_kerberos_request, 0x80);

struct s_kerberos_reply           // AS-REP and TGS-REP, the answer with a ticket, 0x5c bytes
{
	byte present[1];              // k_reply_has_..
	long version;                 // 0x4
	long type;                    // 0x8
	s_typed_bytes_list *preauthentication; // 0xc: items that come with the answer
	char *realm;                  // 0x10
	s_principal client;           // 0x14
	s_kerberos_ticket ticket;     // 0x1c
	s_encrypted data;             // 0x48
};
CHECK_SIZE(s_kerberos_reply, 0x5c);

struct s_kerberos_reply_part      // EncKDCRepPart, its encrypted part, 0x7c bytes
{
	byte present[1];              // k_part_has_..
	s_typed_bytes key;            // 0x4
	s_typed_time_list *last_request; // 0x10
	long nonce;                   // 0x14
	s_asn1_time key_expiration;   // 0x18
	s_bits flags;                 // 0x28
	s_asn1_time authenticated;    // 0x30
	s_asn1_time start;            // 0x3e
	s_asn1_time end;              // 0x4c
	s_asn1_time renewal;          // 0x5a
	char *realm;                  // 0x68
	s_principal server;           // 0x6c
	s_typed_bytes_list *addresses; // 0x74
	s_typed_bytes_list *preauthentication; // 0x78
};
CHECK_SIZE(s_kerberos_reply_part, 0x7c);

struct s_kerberos_error           // KRB-ERROR, 0x60 bytes
{
	byte present[1];              // k_error_has_..
	long version;                 // 0x4
	long type;                    // 0x8
	s_asn1_time client_time;      // 0xc
	long client_microseconds;     // 0x1c
	s_asn1_time server_time;      // 0x20
	long server_microseconds;     // 0x30
	long error;                   // 0x34
	char *client_realm;           // 0x38
	s_principal client;           // 0x3c
	char *realm;                  // 0x44
	s_principal server;           // 0x48
	s_bytes text;                 // 0x50: from these servers not a text, but the nonce of the request
	s_bytes data;                 // 0x58
};
CHECK_SIZE(s_kerberos_error, 0x60);

struct s_authenticator            // Authenticator, 0x48 bytes: proves that the sender of a ticket knows its key
{
	byte present[1];              // k_authenticator_has_..
	long version;                 // 0x4
	char *realm;                  // 0x8
	s_principal client;           // 0xc
	s_typed_bytes checksum;       // 0x14
	long client_microseconds;     // 0x20
	s_asn1_time client_time;      // 0x24
	s_typed_bytes key;            // 0x34
	dword sequence;               // 0x40
	s_typed_bytes_list *authorization; // 0x44
};
CHECK_SIZE(s_authenticator, 0x48);

struct s_application_request      // AP-REQ, 0x50 bytes: shows a ticket to a service
{
	long version;                 // 0x0
	long type;                    // 0x4
	s_bits options;               // 0x8
	s_kerberos_ticket ticket;     // 0x10
	s_encrypted authenticator;    // 0x3c
};
CHECK_SIZE(s_application_request, 0x50);

struct s_application_reply        // AP-REP, the answer of a service to a ticket, 0x1c bytes
{
	long version;                 // 0x0
	long type;                    // 0x4
	s_encrypted data;             // 0x8
};
CHECK_SIZE(s_application_reply, 0x1c);

struct s_application_reply_part   // EncAPRepPart, its encrypted part, 0x24 bytes
{
	byte present[1];              // k_receipt_has_..
	s_asn1_time client_time;      // 0x2
	long client_microseconds;     // 0x10
	s_typed_bytes key;            // 0x14
	dword sequence;               // 0x20
};
CHECK_SIZE(s_application_reply_part, 0x24);

struct s_time_stamp               // PA-ENC-TS-ENC, 0x14 bytes: the preauthentication with an encrypted time
{
	union { word all_present; byte present[1]; };   // k_stamp_has_..: set as a whole, read as a byte
	s_asn1_time time;             // 0x2
	long microseconds;            // 0x10
};
CHECK_SIZE(s_time_stamp, 0x14);

struct s_wish                     // data of the item k_item_wish of a request: yes or no, with a yes a list of numbers. What is wished is not visible here
{
	union { word all_present; byte present[1]; };   // k_wish_has_..: set as a whole, read as a byte
	byte yes;                     // 0x2
	s_int_list *list;             // 0x4
};
CHECK_SIZE(s_wish, 0x8);

struct s_ticket_info              // KrbCredInfo, 0x6c bytes: what goes with a forwarded ticket
{
	byte present[2];              // k_info_has_..
	s_typed_bytes key;            // 0x4
	char *realm;                  // 0x10
	s_principal client;           // 0x14
	s_bits flags;                 // 0x1c
	s_asn1_time authenticated;    // 0x24
	s_asn1_time start;            // 0x32
	s_asn1_time end;              // 0x40
	s_asn1_time renewal;          // 0x4e
	char *server_realm;           // 0x5c
	s_principal server;           // 0x60
	s_typed_bytes_list *addresses; // 0x68
};
CHECK_SIZE(s_ticket_info, 0x6c);

struct s_ticket_info_list { s_ticket_info_list *next; s_ticket_info value; };
CHECK_SIZE(s_ticket_info_list, 0x70);
struct s_credentials_part         // EncKrbCredPart, 0x38 bytes: the encrypted part of s_credentials
{
	byte present[1];              // k_credentials_has_..
	s_ticket_info_list *tickets;  // 0x4
	long nonce;                   // 0x8
	s_asn1_time time;             // 0xc
	long microseconds;            // 0x1c
	s_typed_bytes sender;         // 0x20
	s_typed_bytes receiver;       // 0x2c
};
CHECK_SIZE(s_credentials_part, 0x38);

struct s_credentials              // KRB-CRED, 0x20 bytes: forwarded tickets
{
	long version;                 // 0x0
	long type;                    // 0x4
	s_kerberos_ticket_list *tickets; // 0x8
	s_encrypted data;             // 0xc
};
CHECK_SIZE(s_credentials, 0x20);

#pragma pack(pop)

// ---- the requests for tickets

// @symbol __alloca_probe 0x320560
extern "C"
{
	void *__cdecl _alloca(size_t);
}

// Results of the functions kerberos_... that return a long: 0 = good. Some errors are above 0: test for "not 0", not for "below 0". Only the
// functions that read or write single structures (kerberos_read_.., kerberos_write_..) return 1 for good and 0 for an error
#define KRB_ERR_GENERIC 60                 // no memory, or a message that cannot be coded or decoded
#define k_server_error 0xafff0000            // with the error code of an answer in the lower half
#define k_out_of_space ((long)0xafff003c)    // KRB_ERR_GENERIC in the form of an error from a server

// Kerberos (RFC 4120), encryption (RFC 4757)
#define k_kerberos_version 5
#define KRB_AS_REQ 10                      // types of messages, which are also the numbers of their tags: the request for a first ticket,
#define KRB_AS_REP 11                      // its answer,
#define KRB_TGS_REQ 12                     // the request for another ticket with the help of the first one,
#define KRB_TGS_REP 13                     // its answer,
#define KRB_AP_REQ 14                      // a ticket is shown to a service,
#define KRB_AP_REP 15                      // the answer of the service,
#define KRB_CRED 22                        // forwarded tickets,
#define KRB_ERROR 30                       // and an error in place of an answer
#define k_application_ticket 1               // tags of what is no message by itself, for APPLICATION(..): a ticket,
#define k_application_authenticator 2        // the proof that goes with it,
#define k_application_as_rep_part 25         // and what is encrypted in each of these answers
#define k_application_tgs_rep_part 26
#define k_application_ap_rep_part 27
#define k_application_credentials_part 29    // or in forwarded tickets
#define k_name_service 2                     // kinds of names
#define k_name_enterprise 10
#define k_rc4_hmac 23                        // the only kind of encryption that is used here
#define k_checksum_md5 7                     // the kind of a checksum
#define k_data_for_service -131              // stands in for the kind of a checksum or key: the data is for service or console
#define k_option_canonicalize 0x10000
#define k_option_mutual 0x20000000           // the service has to prove itself, too

// What a piece of encrypted data or a checksum is for; goes into its key, so that nothing can be used for another purpose
#define k_use_time 1
#define k_use_first_reply 3                  // never used, see kerberos_decrypt_and_decode
#define k_use_ticket_request 7               // an authenticator for the ticket service
#define k_use_reply 8                        // RFC 4757 has this number also for the first reply
#define k_use_service_request 11             // an authenticator for any other service
#define k_use_service_reply 12
#define k_use_request_key 0x400              // these and the rest are not part of Kerberos
#define k_use_nonce_key 0x402
#define k_use_wanted_services 0x4b1
#define k_use_granted_services 0x4b2
#define k_use_account 0x4b3

// Items that go with a request or an answer (PA-DATA); from 0x82 on not part of RFC 4120
#define k_item_ticket_request 1              // the ticket that the request is built on, with an authenticator
#define k_item_time 2
#define k_item_previous_ticket 0x82
#define k_item_wish 0x83                     // see s_wish
#define k_item_wanted_services 0xc9
#define k_item_granted_services 0xca
#define k_item_account 0xcb
#define k_item_key_proof 0xcc
#define k_item_error_data 0xcd
#define k_item_versions 0xce

// Types of the message coder: their numbers in its tables
#define k_type_error 5
#define k_type_encrypted 6
#define k_type_time_stamp 9
#define k_type_wish 28
#define k_type_ticket 29
#define k_type_authenticator 31
#define k_type_ap_req 32
#define k_type_ap_rep 33
#define k_type_ap_rep_part 34
#define k_type_ticket_list 41
#define k_type_request_body 42
#define k_type_as_rep 43
#define k_type_tgs_rep 44
#define k_type_as_rep_part 45
#define k_type_tgs_rep_part 46
#define k_type_as_req 48
#define k_type_tgs_req 49

#define ALIGNED(size) (((size) + 3) & ~3)

// Keep a result that has to outlive the section it was made in: KEEP makes a copy on the stack (or in the spare block), RESTORE puts it where
// the section began. RESTORE does not check whether there is room: the closed section had at least as much.
#define KEEP(arena, copy, from, size) \
	{ \
		size_t block_ = (arena)->spare_size >= (size) ? 0 : (size_t)_alloca(size); \
		copy = (byte *)block_; \
	} \
	if (copy == 0) \
		copy = (arena)->spare; \
	memcpy(copy, from, size)
#define RESTORE(arena, to, copy, size) \
	if (copy != 0) \
	{ \
		byte *memory_ = take(arena, ALIGNED(size)); \
		*(to) = memory_; \
		memcpy(memory_, copy, size); \
	}
// Ends an item of a request, whose data was made in a section: closes the section but keeps the data, and puts the item in front of the list.
#define FINISH_ITEM(arena, entry, item_type, list) \
	dword size = (entry)->value.data.length; \
	byte *copy; \
	KEEP(arena, copy, (entry)->value.data.data, size); \
	close_section(arena); \
	RESTORE(arena, &(entry)->value.data.data, copy, size); \
	(entry)->value.type = item_type; \
	(entry)->next = *(list); \
	*(list) = entry;

// more of tags, and of lengths
#define k_tag_number           0x1fffffff       // the bits for the number of a tag
#define k_tag_constructed      0x20000000       // the contents are values with tags of their own
#define k_tag_byte_long        0x1f             // the number follows in more bytes:
#define k_tag_byte_part        0x7f             // each has 7 bits of it, the highest ones first,
#define k_tag_byte_more        0x80             // and all but the last have this bit
#define k_tag_byte_number      0x1f             // in the first byte of a tag: the number, unless it is k_tag_byte_long
#define k_tag_byte_constructed 0x20             // the same as k_tag_constructed
#define k_tag_byte_class       0xc0
#define k_length_open          0x80             // first byte of a length: it is not told ("open"), and two zeros end the contents. Below this value
                                                // the byte is the length itself, above it says how many bytes of the length follow

struct s_ticket_memory : s_arena  // memory for one message: taken from the front, given back in sections
{
	byte *spare;                  // 0xc: for a copy that has to outlive a section, when it is small
	dword spare_size;             // 0x10
	dword depth;                  // 0x14
	byte *marks[8];               // 0x18: where each open section begins; there can be no more of them, which is not checked
	c_client *client;             // 0x38: for the tables of the coder, and title and version
};
CHECK_SIZE(s_ticket_memory, 0x3c);

#define k_md5_size 16             // bytes of a digest, and of the keys made of it

struct s_sealed { byte checksum[k_md5_size]; byte random[8]; }; // in front of encrypted data
CHECK_SIZE(s_sealed, 0x18);

extern const byte g_asn1_first_bits[], g_asn1_first_bits_2[], g_asn1_last_bits[];   // the first n bits of a byte (twice), the last n bits

// Takes memory from an arena. Returns 0 if there is not enough.
__forceinline byte *take(s_ticket_memory *arena, dword size)
{
	byte *memory = arena->next;
	arena->next = memory + size;
	if (arena->next > arena->end)
	{
		arena->next = memory;
		memory = 0;
	}
	return memory;
}

// Returns a member of an arena, by its offset. Written so only for the compiler, for the code of open_section (docs/STEERED.md).
template <class t_member> __forceinline t_member member(const s_ticket_memory *arena, dword offset)
{
	return *(const t_member *)((const byte *)arena + offset);
}

// Opens a section: everything that is taken from here on can be given back at once by close_section.
__forceinline void open_section(s_ticket_memory *arena)
{
	s_ticket_memory *a = arena;
	a->marks[member<dword>(a, offsetof(s_ticket_memory, depth))] = member<byte *>(a, offsetof(s_ticket_memory, next));     // marks[depth] = next
	a->depth++;
}

// Gives back and clears everything taken since the section was opened.
__forceinline void close_section(s_ticket_memory *arena)
{
	arena->depth--;
	byte *start = arena->marks[arena->depth];
	dword size = arena->next - start;
	arena->next = start;
	memset(start, 0, size);
}

// Does the same as close_section, for the way out after a failure. Written in another way only for the compiler (docs/STEERED.md).
__forceinline void drop_section(s_ticket_memory *arena)
{
	byte **next = &arena->next;
	byte *end = *next;
	arena->depth--;
	byte *start = arena->marks[arena->depth];
	*next = start;
	memset(start, 0, end - start);
}

s_typed_bytes *__stdcall kerberos_find_item(dword type, s_typed_bytes_list *list);
void __stdcall kerberos_time_to_system(int64 *out, const s_asn1_time *time, long microseconds);
void __stdcall kerberos_time_from_system(s_asn1_time *out, long *microseconds, const int64 *time);
void __stdcall kerberos_end_coding(s_encoder *encoder, s_decoder *decoder);
dword __stdcall kerberos_swap_bytes(dword value);
void __stdcall kerberos_get_new_time(int64 *out);
void __stdcall kerberos_set_clock(int64 time);
long __stdcall kerberos_name_to_text(const s_principal *name, dword size, char *out);
byte __stdcall kerberos_hmac_md5(const void *key, dword key_size, const void *first, dword first_size, const void *second, dword second_size, void *digest);
long __stdcall kerberos_decrypt_bytes(const void *key, dword key_size, dword usage, const byte *data, dword size, byte *out, dword *out_size);
long __stdcall kerberos_add_key_proof(s_ticket_memory *arena, const char *name, const s_typed_bytes *key, s_typed_bytes_list **list);
long __stdcall kerberos_add_error_data(s_ticket_memory *arena, dword size, const void *from, s_typed_bytes_list **list);
void __stdcall kerberos_make_request_key(const s_typed_bytes *key, const s_ticket *previous, void *digest);
long __stdcall kerberos_begin_coding(s_ticket_memory *arena, s_encoder **encoder, s_decoder **decoder);
long __stdcall kerberos_decode(s_ticket_memory *arena, const void *data, dword size, dword type, void **value);
long __stdcall kerberos_make_name(s_ticket_memory *arena, s_principal *name, long kind, const char *first, const char *second);
long __stdcall kerberos_name_from_text(s_ticket_memory *arena, const char *from, s_principal *name);
long __stdcall kerberos_encrypt_bytes(s_ticket_memory *unused_arena, const void *key, dword key_size, dword usage, const void *data, dword size,
	byte *out, dword *out_size);
long __stdcall kerberos_sum_request_body(s_ticket_memory *arena, const void *value, s_typed_bytes *out);
long __stdcall kerberos_add_wish(s_ticket_memory *arena, long yes, s_typed_bytes_list **list);
long __stdcall kerberos_add_previous_ticket(s_ticket_memory *arena, const s_ticket *previous, s_typed_bytes_list **list);
long __stdcall kerberos_add_time(s_ticket_memory *arena, const s_typed_bytes *key, const int64 *time, s_typed_bytes_list **list);
long __stdcall kerberos_encode(s_ticket_memory *arena, const void *value, dword type, dword *size, byte **data);
long __stdcall kerberos_encrypt(s_ticket_memory *arena, s_encrypted *out, dword size, const void *data, dword kind, dword usage, const s_typed_bytes *key);
