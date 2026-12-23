#ifndef OOT_ENEMIES_H
#define OOT_ENEMIES_H
#include <stdint.h>
void enemies_init(void);
void enemies_spawn(uint32_t actor,uint32_t context);
void enemies_kill(uint32_t actor);
void enemies_tick(uint32_t context,uint32_t player);
#endif
