#ifndef OOT_HUB_H
#define OOT_HUB_H
/* The Hub drawn on the bottom screen: the SDK's game Hub (modrelay/ui/game_hub.h),
 * started by imgui_overlay.c in the look of Common/hub/hub_style.cpp. */
#include <modrelay/chat.h>
#include <modrelay/link.h>
#include <modrelay/native.h>
#include <modrelay/remote.h>
#include <stdbool.h>

/* The profile block, which tools/build.py writes here. */
#define OOT_PROFILE_ADDRESS 0x006f0000u

/* The session's chat, shared with the Hub DLL: the end of ImGui's range
 * (tools/build.py keeps ImGui before it). */
#define OOT_CHAT_ADDRESS 0x0081a000u
#define OOT_CHAT_END 0x00820000u
#define OOT_CHAT ((mr_chat *)OOT_CHAT_ADDRESS)
/* The remote Hub's block (modrelay/remote.h), after the chat in its reserve. */
#define OOT_REMOTE_ADDRESS 0x0081f000u
#define OOT_REMOTE ((mr_remote *)OOT_REMOTE_ADDRESS)

#ifdef __cplusplus
extern "C" {
#endif

/* connection.c: the system keyboard, for the Hub. */
mr_transfer_status oot_text_keyboard(const mr_text_prompt *prompt, char *out, unsigned capacity);

#ifdef __cplusplus
}
#endif
#endif
