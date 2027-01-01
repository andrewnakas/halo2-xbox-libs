# Where is the answer?

These pages explain the source of the libraries inside the Xbox game Halo 2: Direct3D, sound, the network and the others. See the
[project overview](../README.md) or [build a library on a PC](NATIVE.md). To try one without the game, copy [four small programs](NATIVE.md#four-programs-without-the-game).
They pack a file, read a gamepad, mix two tones and send a datagram.

See the [project README](../README.md) for the retail build. To run a library on a PC or port a game, start with [NATIVE.md](NATIVE.md).

| Question | Who decides |
| --- | --- |
| **[dsound](../src/dsound/README.md), sound** | |
| Many sounds play. Does one more get a voice of the sound chip? | `c_processor::take_voices` ([processor.cpp](../src/dsound/processor.cpp)) |
| How much quieter is a sound that is far away? | `flat_3d_distance_volume` ([flat_3d.cpp](../src/dsound/flat_3d.cpp)) |
| How loud is a sound in the end, with all settings together? | `c_hardware_voice::compute_volumes` ([hardware_voice_sound.cpp](../src/dsound/hardware_voice_sound.cpp)) |
| A sound comes from the left. How does the ear notice it? | `flat_3d_head_filters` ([flat_3d.cpp](../src/dsound/flat_3d.cpp)) |
| When does a sound change after the player has moved, if the game collects such changes? | `c_device::commit_deferred_settings` ([device.cpp](../src/dsound/device.cpp)) |
| What is the sound chip told when a sound begins? | [NATIVE_SOUND.md](NATIVE_SOUND.md#what-the-chip-is-told-when-a-sound-begins) shows it write by write: `c_hardware_voice::take_voices` and `start` ([hardware_voice.cpp](../src/dsound/hardware_voice.cpp)) |
| How does the echo of a room come about, and what sets it? | An effect on the sound chip makes it ([Good to know](../src/dsound/README.md#good-to-know)): `XAudioSetEffectData` takes the room ([effect_parameters.cpp](../src/dsound/effect_parameters.cpp)), `c_reverb_converter::convert` turns it into the effect's numbers ([reverb.cpp](../src/dsound/reverb.cpp)) |
| What happens to a long sound when its next piece is not there yet? | `c_hardware_stream::poll` ([hardware_stream.cpp](../src/dsound/hardware_stream.cpp)) |
| **[bink](../src/bink/README.md), movies** | |
| How is the sound of a film kept in step with its pictures? | `movie_wait` says when a picture is due, `movie_copy_part` can skip a picture more than two frames late while sound plays. It copies the fourth late one and honors `k_movie_no_skip` ([movie.c](../src/bink/movie.c)) |
| The disc is too slow. What does the film do? | `movie_next_frame` stops sound if a track runs dry during playback, tries to refill the ring, resets the clock and restarts sound ([movie.c](../src/bink/movie.c)) |
| Two movies are open. For which one is the file read first? | `reader_get_urgency` says how much each needs it ([movie.c](../src/bink/movie.c)), `worker_run_jobs` chooses ([worker.c](../src/bink/worker.c)) |
| The file has several sound tracks. Which one plays? | `choose_tracks` ([movie.c](../src/bink/movie.c)) |
| Can a film be stopped for a while? | `movie_pause` ([movie.c](../src/bink/movie.c)) |
| Which part of a film's frame is decoded first? | `movie_decode_frame` ([movie.c](../src/bink/movie.c)) starts with sound. Before brightness, `picture_decode` decodes the optional transparency plane on request and skips it otherwise ([picture_decoder.c](../src/bink/picture_decoder.c)) |
| How is a square of the picture packed? | `plane_decode` ([plane_decoder.c](../src/bink/plane_decoder.c)) |
| **[d3d8](../src/d3d8/README.md), pictures** | |
| Which settings does the graphics chip get before something is drawn? | `d3d_send_changes_and_streams` ([state_changes.cpp](../src/d3d8/state_changes.cpp)) |
| Where is a triangle cut that goes over the edge of the picture? | In the chip. `D3DDevice_SetViewport` tells it where the edges are ([textures_and_viewport.cpp](../src/d3d8/textures_and_viewport.cpp)) |
| What happens between a call to draw and the chip? | `D3DDevice_DrawIndexedVertices` writes commands into the push buffer, `d3d_kick` lets the chip read them ([push_buffer.cpp](../src/d3d8/push_buffer.cpp)) |
| Who puts the pixels of a texture into the order that the chip wants? | Whoever has made the file, or the game. The number of the format, which `D3DDevice_SetTexture` sends, only says how they lie ([textures_and_viewport.cpp](../src/d3d8/textures_and_viewport.cpp)) |
| Where does the chip find the pixels of a texture? | `D3DResource_Register` makes an address of the place in the file ([inlined.cpp](../src/d3d8/inlined.cpp)), `D3DDevice_SetTexture` sends it ([textures_and_viewport.cpp](../src/d3d8/textures_and_viewport.cpp)) |
| The machine has another graphics chip. What has to be written anew? | A port can replace the [calls the game needs](../src/d3d8/README.md#good-to-know) or handle the commands in software as in `step` ([graphics_chip.c](../native/d3d8/chip/graphics_chip.c)) |
| How does a program for the vertices get into the chip? | `d3d_load_shader` ([shaders_and_targets.cpp](../src/d3d8/shaders_and_targets.cpp)) |
| Why does the processor wait for the chip while it draws? | `d3d_make_space` ([push_buffer.cpp](../src/d3d8/push_buffer.cpp)) |
| When may the game write into a texture that was drawn with? | `d3d_wait_for_resource` ([push_buffer.cpp](../src/d3d8/push_buffer.cpp)) |
| At which moment does a finished picture appear on the screen? | `s_miniport::run_command` chooses the moment, `s_miniport::show_due_pictures` keeps it ([interrupts.cpp](../src/d3d8/interrupts.cpp)) |
| **[xnet](../src/xnet/README.md), the network** | |
| Does a packet leave the console protected? | `c_stack::send_packet` ([ip.cpp](../src/xnet/ip.cpp)) |
| Where do the keys come from that protect the packets between two consoles? | `c_stack::channel_derive_keys` ([keys.cpp](../src/xnet/keys.cpp)) |
| Somebody sends a recorded packet a second time. Is it taken? | `c_stack::receive_protected_packet` ([channel_packets.cpp](../src/xnet/channel_packets.cpp)) |
| How do two consoles agree on a key that nobody else knows? | `c_stack::channel_ask_console` and `c_stack::receive_console_message` exchange what it is made of ([channel_messages.cpp](../src/xnet/channel_messages.cpp)) |
| How does a console find another one on the cable? | `c_stack::udp_send` sends the question to everybody ([udp.cpp](../src/xnet/udp.cpp)) |
| Both consoles are behind home routers. How do they reach each other? | `c_stack::channel_ask_console` ([channel_messages.cpp](../src/xnet/channel_messages.cpp)) |
| A packet is lost. When is it sent again? | A datagram never. For a stream `c_stack::tcp_repeat` says when ([tcp_data.cpp](../src/xnet/tcp_data.cpp)) |
| How does the console get its address? | `c_stack::configure` chooses the way, `c_stack::address_set_state` goes it ([address.cpp](../src/xnet/address.cpp)) |
| The cable is pulled out. Who learns of it? | `c_stack::chip_check_cable` ([chip.cpp](../src/xnet/chip.cpp)) |
| When does a silent connection between two consoles end? | `c_stack::channels_scan` ([channels.cpp](../src/xnet/channels.cpp)) |
| The machine has another network chip. Where does its driver go? | `c_stack::chip_start` ([chip.cpp](../src/xnet/chip.cpp)) uses a driver of other code if there is one; the comment above `s_driver` says what that has to do ([xnet.h](../include/xnet.h)) |
| **[xonline](../src/xonline/README.md), the online service** | |
| What is the next step of signing in, and what does the game see if one fails? | `c_client::logon_continue` ([logon.cpp](../src/xonline/logon.cpp)) |
| Which server is asked what to sign in, and in which order? | `c_client::logon_continue` ([logon.cpp](../src/xonline/logon.cpp)): each `case` is a step. The first three servers are found by name: `c_client::server_lookup_start` ([ticket_request.cpp](../src/xonline/ticket_request.cpp)) |
| Is a saved ticket for the services still good? | `c_client::services_ticket_continue` ([services_ticket.cpp](../src/xonline/services_ticket.cpp)) |
| The service runs on other machines. Where does the console get their addresses? | The names of the ticket servers are in `c_client::client_start` ([client.cpp](../src/xonline/client.cpp)), and a name server is asked for them; the address of all other servers comes with the ticket for the services, `c_client::services_ticket_decode_reply` ([kerberos_requests.cpp](../src/xonline/kerberos_requests.cpp)) |
| Why does a request wait although the network is free? | `c_client::web_request_begin_call` ([web_request_frame.cpp](../src/xonline/web_request_frame.cpp)) |
| A download broke off. Does the next one go on from there? | `c_client::storage_download` ([storage_download.cpp](../src/xonline/storage_download.cpp)) |
| **[xvoice](../src/xvoice/README.md), voices** | |
| Does somebody speak at this moment? | `c_microphone_input::detect_voice` ([microphone_input.cpp](../src/xvoice/microphone_input.cpp)) takes the caller's answer or asks `c_chat_encoder::detect_voice` ([voice_codecs.cpp](../src/xvoice/voice_codecs.cpp)) |
| Many players speak at once. Who is heard? | `c_chat_mode::schedule_remote_talkers` ([chat_mode.cpp](../src/xvoice/chat_mode.cpp)) |
| How long does a voice packet wait before it is played? | `c_packet_queue::is_delay_over`; `c_packet_queue::adapt_delay` changes the time ([packet_queue.cpp](../src/xvoice/packet_queue.cpp)) |
| What is heard if a packet is lost? | `c_packet_queue::take_packet` ([packet_queue.cpp](../src/xvoice/packet_queue.cpp)) |
| How is a player muted? | `c_remote_talker::set_playback_priority` ([remote_talker.cpp](../src/xvoice/remote_talker.cpp)) |
| How is a voice disguised, and at which console? | At the speaker's, before it is sent: `encoder_find_parameters` moves its resonances, `voice_effect_apply` changes pitch and voice ([chat_encoder.c](../src/xvoice/chat_encoder.c)) |
| What is left of 20 ms of speech on the wire? | Ten bytes. `frame_quantize` packs 15 numbers into eight bytes ([chat_codes.c](../src/xvoice/chat_codes.c)). `c_chat_encoder::encode` puts the spurt number and frame number in front ([voice_codecs.cpp](../src/xvoice/voice_codecs.cpp)) |
| What happens when a headset is pulled out? | `c_local_talker::apply_device_changes` ([local_talker.cpp](../src/xvoice/local_talker.cpp)) |
| **[wmadec](../src/wmadec/README.md), music** | |
| Which bytes of the file are sound? | `asf_next_payload` ([asf_stream.c](../src/wmadec/asf_stream.c)) |
| How does a block of packed numbers become samples? | `block_decode` has the steps ([decoder.c](../src/wmadec/decoder.c)), `inverse_transform` is the last ([transform.c](../src/wmadec/transform.c)) |
| What happens at the seam between two blocks? | `channel_save_overlap` keeps the end of the old one, `channel_write_samples` adds the beginning of the new one ([output.c](../src/wmadec/output.c)) |
| Which sample of the music is the first that is heard? | `codec_drop_first_samples` ([output.c](../src/wmadec/output.c)) |
| A part of the music is missing. How does it go on? | `superframe_begin` ([decoder.c](../src/wmadec/decoder.c)) |
| How long is a block, the piece that is decoded at once? | `block_read_header` ([block_header.c](../src/wmadec/block_header.c)) |
| How much memory does a decoder take? | `codec_allocate` ([codec_setup.c](../src/wmadec/codec_setup.c)) |
| **[xpp](../src/xpp/README.md), gamepads, memory units, headsets** | |
| A gamepad is plugged in. What happens until the game sees its first button? | `c_node::device_connected` begins the steps ([usb_nodes.cpp](../src/xpp/usb_nodes.cpp)), `input_open_at` asks for the first report ([input_polling.cpp](../src/xpp/input_polling.cpp)) |
| Is a button pressed if it is hardly touched? | `input_new_gamepad_data` ([input_polling.cpp](../src/xpp/input_polling.cpp)) |
| How often is a gamepad asked for its buttons? | `ohci_link_periodic_endpoint` ([ohci_endpoints.cpp](../src/xpp/ohci_endpoints.cpp)) |
| Which number does a gamepad get? | `c_node::find_slot` ([usb_nodes.cpp](../src/xpp/usb_nodes.cpp)) |
| Something was plugged in. Which driver gets it? | `usb_find_driver` ([usb_nodes.cpp](../src/xpp/usb_nodes.cpp)) |
| How does the game notice that a gamepad was pulled out? | `XGetDeviceChanges` ([input_devices.cpp](../src/xpp/input_devices.cpp)) |
| What happens if a gamepad answers with errors? | `input_report_done` ([input_polling.cpp](../src/xpp/input_polling.cpp)) |
| A memory unit is pulled out while a game is saved. What comes back? | `memory_unit_queue_request` ([memory_unit_disk.cpp](../src/xpp/memory_unit_disk.cpp)) |
| **[xapilib](../src/xapilib/README.md), the base library** | |
| Does the program on the disc run, or its update? | `XapipUpdateRebootIfNecessary` ([title_update.cpp](../src/xapilib/title_update.cpp)) |
| What is the folder of a saved game called? | `XapiSaveGameHashEncode` ([saved_games.cpp](../src/xapilib/saved_games.cpp)) |
| How is the list of saved games made? | `XFindFirstSaveGame` goes through the folders, `XapiFillInSaveGameData` reads the name in each ([saved_games.cpp](../src/xapilib/saved_games.cpp)) |
| What does the signature of a saved game protect? | Only the bytes that the game hands to `XCalculateSignatureUpdate` ([signatures.cpp](../src/xapilib/signatures.cpp)) |
| How does the game notice that a saved game was changed? | It compares what `XCalculateSignatureEnd` gives ([signatures.cpp](../src/xapilib/signatures.cpp)) |
| A file cannot be read. What does the game learn? | `ReadFile` ([file_io.cpp](../src/xapilib/file_io.cpp)) |
| Whose temporary files are thrown away when a new game needs room? | `XapiSelectCachePartition` ([utility_drive.cpp](../src/xapilib/utility_drive.cpp)) |
| Does memory come from the heap or straight from the system? | `XMemAllocDefault` ([memory.cpp](../src/xapilib/memory.cpp)) |
| When does the console switch itself off? | `XAutoPowerDownResetTimer` starts the time, `XapiAutoPowerDownTimeout` ends it ([power_down.cpp](../src/xapilib/power_down.cpp)) |
| **[libcmt](../src/libcmt/README.md), the C runtime** | |
| Which `catch` gets an exception? | `find_catch` ([frame_handler.cpp](../src/libcmt/frame_handler.cpp)) |
| What does `new` do when there is no memory left? | `new` ([heap.cpp](../src/libcmt/heap.cpp)) |
| How is a number cut that has a fraction? | `__ftol2` ([math_x87.cpp](../src/libcmt/math_x87.cpp)) |
| Do two threads draw the same random numbers? | `rand` ([random_numbers.cpp](../src/libcmt/random_numbers.cpp)) |
| What does `%08x` do? | `_output` ([print_format.cpp](../src/libcmt/print_format.cpp)) |
| **[zlib](../src/zlib/README.md), packing data** | |
| Is a repeated piece of data taken at once, or is a longer one looked for? | `deflate_slow` ([deflate.c](../src/zlib/orig/deflate.c)) |
| Which kind of codes does a block get? | `_tr_flush_block` ([trees.c](../src/zlib/orig/trees.c)) |
| Can another version of zlib take its place? | `compress2` and `uncompress` need the `deflate` and `inflate` stream interfaces. Keep the three extra arguments for memory management ([one_call.cpp](../src/zlib/one_call.cpp)) |
| How is damaged data noticed? | `inflate` ([inflate.c](../src/zlib/orig/inflate.c)) |
| **[other](../src/other/README.md), a heap for the network code** | |
| Which length does a piece of memory really get? | `c_heap::new_allocation` ([heap.cpp](../src/other/heap.cpp)) |
| What does the caller get when there is no memory left? | `c_front_end::new_allocation` ([heap_front_end.cpp](../src/other/heap_front_end.cpp)) |
| Can a piece grow where it lies? | `c_heap::resize` ([heap.cpp](../src/other/heap.cpp)) |
| Only the address is known. To which page does it belong? | `c_find::delete_allocation` ([heap_find.cpp](../src/other/heap_find.cpp)) |
| A piece is given back twice. Who notices? | `c_page::delete_allocation` ([heap_page.cpp](../src/other/heap_page.cpp)) |
| **[initializers](../src/initializers/README.md), what runs before the game** | |
| What runs before the main function, and in which order? | `mainCRTStartup` starts a thread at `mainXapiStartup`. It calls `_rtinit`, then `_cinit`, then `main` ([startup.cpp](../src/xapilib/startup.cpp)) |
| Why are there so many functions that run before the game? | Each source that includes the camera header gets copies of its field of view constants, and with them functions such as `set_camera_default_fov` ([field_of_view.cpp](../src/initializers/field_of_view.cpp)) |
| Which kinds of multiplayer games have the same engine? | `set_game_engine_table` ([game_tables.cpp](../src/initializers/game_tables.cpp)) |
| How far away are the small things of a level still drawn? | `set_near_detail_distance` and the two like it ([game_constants.cpp](../src/initializers/game_constants.cpp)) |

## More than one library

- [READING_THE_SOURCE.md](READING_THE_SOURCE.md) says where things are and what the names mean, [IN_C.md](IN_C.md) what `in_c/` is.
- [RENAMES.tsv](RENAMES.tsv) has the addresses, names and files of functions here. For those built from the game, look for `upstream:` in
  [status.csv](../config/status.csv).
- [AS_IN_THE_ORIGINAL.md](AS_IN_THE_ORIGINAL.md) lists what a reader would not expect, probably mistakes of the original.
- [Slips of the original](SLIPS_OF_THE_ORIGINAL.md) shows how each mistake can affect a program and when a port should keep it.
- `docs/words/` has a sentence for each function that stands in the source with its address. Of zlib it has only the two entries; the head
  of [one_call.cpp](../src/zlib/one_call.cpp) has the others. `docs/files/` has the subject of each file.
- What the game does with an answer is not here. The code of the game is in
  [halo2-decompiled](https://github.com/kirklandsig/halo2-decompiled).
- Many tables are only declared here, and what is in them is in the executable. [globals.csv](../config/globals.csv) says where. A native program
  [reads them there](NATIVE.md#what-comes-from-your-executable) when it starts.
- `python docs/check_pages.py` tells whether files, names, addresses and links of these pages still fit the source. Whether a sentence is
  right only a reader can tell.
