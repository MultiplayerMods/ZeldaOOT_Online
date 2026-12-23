#ifndef MP_SONG_SYNC_H
#define MP_SONG_SYNC_H
#include "song_events.h"
#include "song_catalog.h"
#define MP_SONG_ADDRESS 0x005e7400u
typedef struct {
 SongEventBus bus;
 uint32_t selection; /* Hub-owned mask; checked again before applying queued effects. */
} SongSyncBus;
#endif
