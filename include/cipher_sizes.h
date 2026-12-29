// Sizes in bytes of keys and digests, for the libraries that use the ciphers of kernel_functions.h. Only macros, which declare nothing: the
// number of declarations in front of a class can change its code.
#pragma once

#define k_digest_size 20               // of a digest with SHA-1, and of an HMAC that is made with it
#define k_key_size 16                  // of the keys of titles, accounts, consoles and tickets
#define k_rc4_state_size 0x104         // what the cipher RC4 keeps from one piece of data to the next
#define k_des_key_size 8
#define k_triple_des_key_size 24
#define k_exchange_size 96             // of the numbers for the exchange of keys: each side sends the other a public number made of a private one,
                                       // and from both they get the same key, which nobody else can (Diffie-Hellman)
