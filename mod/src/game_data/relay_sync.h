#ifndef MP_RELAY_SYNC_H
#define MP_RELAY_SYNC_H

#include <stdint.h>

enum RelayLane {
    RelayName = 1,
    RelayHorse,
    RelayTime,
    RelayEnemies,
    RelaySongs
};
#define OOT_RELAY_PROTOCOL 2u
#define OOT_RELAY_LANES 0x3eu

typedef struct {
    uint32_t session, time, songs, enemies;
    uint32_t enemy_mask[2], song_mask;
    const char *nickname;
} RelaySyncSettings;

void modrelay_sync_settings(RelaySyncSettings *settings);
void relay_sync_init(void);
void relay_sync_receive(void);
void relay_sync_publish(void);
uint32_t relay_pose_peer(unsigned slot);
uint32_t relay_pose_epoch(unsigned slot);
void relay_name_update(unsigned slot, uint32_t peer, uint32_t epoch, const char *nickname);

#endif
