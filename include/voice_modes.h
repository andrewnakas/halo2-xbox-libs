// The modes of the voice engine. The title passes one of these to EnableProcessingMode, and to SetProcessingMode for each local talker,
// that is a player at this console.
#pragma once

extern void *const g_inactive_mode;      // nobody is heard
extern void *const g_loopback_mode;      // players hear themselves
extern void *const g_chat_mode;          // the talk of the players
extern void *const g_mail_mode;          // voice messages
