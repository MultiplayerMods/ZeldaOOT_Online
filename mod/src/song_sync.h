#ifndef OOT_SONG_SYNC_H
#define OOT_SONG_SYNC_H
#include <stdint.h>
void song_sync_init(void);
void song_sync_tick(uint32_t context,uint32_t player);
/* A song effect or warp is playing. */
int song_sync_busy(void);
#endif
