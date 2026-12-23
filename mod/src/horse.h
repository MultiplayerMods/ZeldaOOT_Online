#ifndef OOT_HORSE_H
#define OOT_HORSE_H
#include <stdint.h>
void horse_init(void);
void horse_observe(uint32_t context,uint32_t player);
void horse_player_destroyed(uint32_t player);
void horse_before_skeleton(uint32_t skeleton,const void *matrix);
#endif
