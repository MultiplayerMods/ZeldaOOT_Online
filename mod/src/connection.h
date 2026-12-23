#ifndef OOT_CONNECTION_H
#define OOT_CONNECTION_H
#include <modrelay/link.h>
#include <modrelay/transport.h>

/* The relay lanes, then the relay's own state (relay_sync.c), up to
 * 0x6e8000 (tools/build.py RELAY_STATE_END). */
#define OOT_NAME_LANE_ADDRESS 0x006dc000u
#define OOT_HORSE_LANE_ADDRESS 0x006dd000u
#define OOT_TIME_LANE_ADDRESS 0x006df000u
#define OOT_ENEMY_LANE_ADDRESS 0x006e0000u
#define OOT_SONG_LANE_ADDRESS 0x006e3000u
#define OOT_RELAY_STATE_ADDRESS 0x006e5000u
#define OOT_RELAY_STATE_END 0x006e8000u
#define OOT_POSE_LANE ((mr_memory_bus *)0x00622000u)
#define OOT_NAME_LANE ((mr_memory_bus *)OOT_NAME_LANE_ADDRESS)
#define OOT_HORSE_LANE ((mr_memory_bus *)OOT_HORSE_LANE_ADDRESS)
#define OOT_TIME_LANE ((mr_memory_bus *)OOT_TIME_LANE_ADDRESS)
#define OOT_ENEMY_LANE ((mr_memory_bus *)OOT_ENEMY_LANE_ADDRESS)
#define OOT_SONG_LANE ((mr_memory_bus *)OOT_SONG_LANE_ADDRESS)

extern mr_transport *const oot_transport;
void oot_connection_poll(void);
/* The native link, which the Hub on the bottom screen shows. */
mr_link *oot_link(void);
uint32_t oot_hub_session(void);
/* Runs on the closing game: ends the network session before the process. */
void oot_connection_exit(void);
#endif
