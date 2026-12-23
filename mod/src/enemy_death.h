#ifndef OOT_ENEMY_DEATH_H
#define OOT_ENEMY_DEATH_H
#include <stdint.h>
/* Health and death of each enemy kind, by catalog type: 0 when the type is
 * not theirs, negative when they refuse it now. */
int enemy_health_ordinary_read(uint32_t type,uint32_t actor,uint32_t *health);
int enemy_health_extra_read(uint32_t type,uint32_t actor,uint32_t *health);
int enemy_health_extra_write(uint32_t type,uint32_t actor,uint32_t health);
int enemy_health_boss_read(uint32_t type,uint32_t actor,uint32_t *health);
int enemy_health_boss_write(uint32_t type,uint32_t actor,uint32_t health);
int enemy_death_ordinary(uint32_t type,uint32_t actor,uint32_t context);
int enemy_death_extra(uint32_t type,uint32_t actor,uint32_t context);
int enemy_death_boss(uint32_t type,uint32_t actor,uint32_t context);
/* Bosses with their own file, tried in this order by enemy_death_boss.c. */
#define OOT_BOSS_ADAPTERS(X) X(dragon) X(phase) X(ganon) X(bongo) X(barinade)
#define OOT_BOSS_DECLARE(n) \
int enemy_health_##n##_read(uint32_t type,uint32_t actor,uint32_t *health); \
int enemy_health_##n##_write(uint32_t type,uint32_t actor,uint32_t health); \
int enemy_death_##n(uint32_t type,uint32_t actor,uint32_t context);
OOT_BOSS_ADAPTERS(OOT_BOSS_DECLARE)
void enemy_ganon_reset(void);

/* Native animation calls (bootstrap.S). */
void enemy_animation(uint32_t skeleton,uint32_t animation);
void enemy_animation_f(uint32_t skel,uint32_t animation,uint32_t morph_bits);
void enemy_animation_once_f(uint32_t skel,uint32_t animation,uint32_t morph_bits);
void enemy_animation_loop_f(uint32_t skel,uint32_t animation,uint32_t morph_bits);
void enemy_boss_animation(uint32_t,uint32_t,uint32_t,uint32_t);
#endif
