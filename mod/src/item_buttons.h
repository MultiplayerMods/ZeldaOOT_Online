#ifndef OOT_ITEM_BUTTONS_H
#define OOT_ITEM_BUTTONS_H
#include <stdint.h>

/* Once per game frame, before the game's update. */
void oot_item_buttons_frame(void);
/* The game's getters for the touch buttons I and II, with ZL and ZR. */
uint32_t oot_item_i_pressed(void);
uint32_t oot_item_ii_pressed(void);
uint32_t oot_item_i_held(void);
uint32_t oot_item_ii_held(void);

#endif
