#ifndef OOT_GAMEPLAY_H
#define OOT_GAMEPLAY_H
#include <stdint.h>
#include "game_data/time_sync.h"
#define GP_U32(a) (*(volatile uint32_t *)(uintptr_t)(a))
#define GP_U16(a) (*(volatile uint16_t *)(uintptr_t)(a))
#define GP_U8(a) (*(volatile uint8_t *)(uintptr_t)(a))
/* Call with the live context/player from the native call site. Never a cached
 * pointer from a previous zone, player generation or frame. */
static inline int mp_gameplay_now(uint32_t context,uint32_t player) {
    if(!context || !player || GP_U32(context+0x20ac)!=player || !GP_U32(context+0x20a8) ||
       GP_U16(player)!=0 || GP_U8(player+2)!=2 || GP_U32(player+0x134) ||
       !GP_U32(player+0x13c) || GP_U16(context+0x104)>=0x80)return 0;
    return mp_time_gameplay(player,GP_U32(0x588e3c),
        ((uint32_t (*)(void))0x3695f8)(),GP_U8(context+0x22a0),
        ((uint32_t (*)(uint32_t))0x36a7a0)(context),GP_U8(context+0x5c2d),
        GP_U8(context+0x5401),GP_U8(context+0x2a90),GP_U8(0x588efa),GP_U8(context+0x101));
}
#endif
