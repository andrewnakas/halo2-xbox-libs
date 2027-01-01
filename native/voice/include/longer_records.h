// Stands for native/include/longer_records.h in the voice engine: its records that are longer with 64 bits, because they keep whole addresses, after those of
// the USB library, which it uses. The table of a game's effects is not among them: it comes from a file, and the sound library reads it, too.
#pragma once
#include "longer_usb_records.h"

// what the game gives and gets
LONGER(ITitleXHV);
LONGER(_XHV_RUNTIME_PARAMS);
namespace XHVNamespace { class CXHVEngine; }
template <> struct s_longer<XHVNamespace::CXHVEngine> { enum { yes = 1 }; };
// for the sound library and the headsets
LONGER(_DSMIXBINS);
LONGER(s_stream_description);
// the codecs
LONGER(s_chat_codec_io);
LONGER(c_chat_encoder);
LONGER(c_mail_encoder);
LONGER(c_chat_decoder);
LONGER(c_mail_decoder);
// the players and their packets
LONGER(c_microphone_input);
LONGER(c_local_talker);
LONGER(s_queued_packet);
LONGER(s_last_packet);
LONGER(c_packet_queue);
LONGER(c_remote_talker);
// the modes
LONGER(c_mode);
LONGER(c_inactive_mode);
LONGER(c_loopback_mode);
LONGER(c_chat_mode);
LONGER(c_mail_mode);
