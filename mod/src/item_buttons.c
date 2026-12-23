/* ZL and ZR use the items on I and II, as Y and X use theirs, on top of the
 * touch buttons. The game keeps the touch buttons' state at 0x50af34 and
 * reads I and II through four getters (pressed this frame, held), which every
 * item check calls; their first instruction branches here. ZL and ZR come
 * from ir:rst (a New 3DS or a Circle Pad Pro) and are ignored while the Hub
 * has them, or when the player turns the comfort option off. */
#include <modrelay/extra_pad.h>
#include <modrelay/imgui_3ds.h>
#include <stdint.h>
#include "hub.h"
#include <modrelay/ui/game_hub.h>
#include "item_buttons.h"
#include "relay_config.h"

#define U32(a) (*(volatile uint32_t *)(uintptr_t)(a))

enum { TouchButtons = 0x50af34, PressedI = 0x3c, PressedII = 0x40, HeldI = 0x44, HeldII = 0x48 };

void oot_item_buttons_frame(void) {
    mr_3ds_extra_pad_update();
}

static uint32_t either(unsigned field, uint32_t buttons, uint32_t button) {
    const uint32_t touch = U32(TouchButtons + field);
    if (touch || !(buttons & button)) return touch;
    return oot_item_buttons_enabled() && !mr_game_hub_is_open() && !mr_imgui_3ds_pad_captured();
}

uint32_t oot_item_i_pressed(void) { return either(PressedI, mr_3ds_extra_pad_pressed(), MR_3DS_ZL); }
uint32_t oot_item_ii_pressed(void) { return either(PressedII, mr_3ds_extra_pad_pressed(), MR_3DS_ZR); }
uint32_t oot_item_i_held(void) { return either(HeldI, mr_3ds_extra_pad_held(), MR_3DS_ZL); }
uint32_t oot_item_ii_held(void) { return either(HeldII, mr_3ds_extra_pad_held(), MR_3DS_ZR); }
