#ifndef OOT_TIME_SYNC_H
#define OOT_TIME_SYNC_H
#include <stdint.h>
void time_sync_init(void);
void time_sync_tick(uint32_t context,uint32_t player);
#endif
