/* ImGui on the bottom screen: the game's Hub (hub.cpp). */
#include "imgui_overlay.h"
#include "connection.h"
#include "hub.h"
#include "game_data/relay_config_address.h"
#include <modrelay/imgui_3ds.h>
#include <modrelay/ui/game_hub.h>
#include <zelda3ds/hub_style.h>

/* ImGui's memory is a reserved range of the extended BSS; the game maps HID
 * shared memory at 0x10002000 and keeps its gsp::Gpu session at 0x558aac.
 * The game's nngx: its state at 0x5a6f30, nngxAdd3DCommand at 0x44789c,
 * nngxSplitDrawCmdlist at 0x302a1c and nngxUpdateState at 0x2ffe40. */
enum { ImguiZone = 0x820000, ImguiZoneSize = 0xe0000, HidMemory = 0x10002000, GspHandle = 0x558aac };
enum { GpuMemory = 0x60000, GxState = 0x5a6f30, AddCommand = 0x44789c, SplitCommandList = 0x302a1c };
enum { GxStateAll = 0x3fff };

/* connection_hooks.S leaves keyboard + SOC first, then GpuMemory bytes.
 * Only these last pages may be reassigned to linear GPU memory by ModRelay. */
static void *gpu_reservation(size_t size) {
    const uintptr_t reserve = *(volatile uint32_t *)0x710004;
    if (!reserve || size > GpuMemory) return 0;
    return (void *)(reserve + 0x101000);
}

/* The whole GX state, sent again before the game's next drawing. */
static void invalidate_state(void) {
    ((void (*)(uint32_t))0x2ffe40)(GxStateAll);
}

void oot_imgui_init(void) {
    const mr_imgui_3ds_setup setup = {HidMemory, GspHandle, (void *)ImguiZone, ImguiZoneSize, GpuMemory,
                                      GxState, AddCommand, SplitCommandList, invalidate_state, gpu_reservation};
    mr_imgui_3ds_install(&setup);
    /* The link asks for the server's address itself; the Hub's keyboard
     * types the chat's messages. */
    const mr_game_hub_setup hub = {(const void *)OOT_PROFILE_ADDRESS, (mr_config_bus *)RELAY_CONFIG_ADDRESS,
                                   oot_link(), zelda3ds_hub_style(), "fr", OOT_CHAT->magic[0] ? OOT_CHAT : 0,
                                   oot_text_keyboard, OOT_REMOTE->magic[0] ? OOT_REMOTE : 0};
    mr_game_hub_start(&hub);
}

/* Replaces the frame's call that runs its command list (0x310264): ImGui's
 * drawing joins the list first. */
__attribute__((section(".text.visual_hooks"))) void oot_frame_hook(uint32_t lists) {
    mr_imgui_3ds_present();
    ((void (*)(uint32_t))0x310264)(lists);
}

/* Replaces the game's touch read (nn::hid TouchPanelReader::ReadLatest at
 * 0x436cb8, called by its touch update at 0x4289fc): its status is x, y (u16)
 * and whether the screen is touched (u8). A touch ImGui owns reads as none. */
__attribute__((section(".text.visual_hooks"))) int oot_touch_hook(void *reader, uint8_t *status) {
    const int count = ((int (*)(void *, uint8_t *))0x436cb8)(reader, status);
    const uint16_t x = (uint16_t)(status[0] | status[1] << 8), y = (uint16_t)(status[2] | status[3] << 8);
    if (count > 0 && mr_imgui_3ds_block_touch(status[4] != 0, x, y)) status[4] = 0;
    return count;
}

/* Replaces the game's only pad read (nn::hid PadReader::ReadLatest at
 * 0x4232ec, called at 0x41a8c8): its status is held, pressed and released
 * buttons (u32 each), then the circle pad (s16 x, y). While ImGui holds the
 * pad, the game reads no button and a centred stick. The reader keeps the real
 * buttons, so a button still held when ImGui lets go is not a new press. */
__attribute__((section(".text.visual_hooks"))) int oot_pad_hook(void *reader, uint32_t *status) {
    const int read = ((int (*)(void *, uint32_t *))0x4232ec)(reader, status);
    if (read && mr_imgui_3ds_pad_captured()) status[0] = status[1] = status[2] = status[3] = 0;
    return read;
}
