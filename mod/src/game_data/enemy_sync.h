#ifndef MP_ENEMY_SYNC_H
#define MP_ENEMY_SYNC_H
#include "enemy_catalog.h"
#define MP_ENEMY_ADDRESS 0x00618000u
#define MP_ENEMY_MAX 64u
#define MP_ENEMY_HEALTH_MAX 255u
#define MP_ENEMY_SCENES 0x80u
#define MP_ENEMY_ROOMS 0x80u
#define MP_ENEMY_AGES 2u
#include <zelda3ds/enemy_sync.h>
#ifdef __cplusplus
static_assert(sizeof(EnemyStateSnapshot)==36 && sizeof(EnemySnapshot)==2380 && sizeof(EnemySyncBus)==9548);
#else
_Static_assert(sizeof(EnemyStateSnapshot)==36 && sizeof(EnemySnapshot)==2380 && sizeof(EnemySyncBus)==9548,"Enemy protocol layout mismatch");
#endif
#endif
