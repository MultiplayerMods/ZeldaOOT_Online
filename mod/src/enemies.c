/* OoT3D engine adapter of the shared enemy runtime (zelda3ds/enemy_runtime.h). */
#include "enemy_death.h"
#include "enemies.h"
#include "game_data/protocol.h"
#include "game_data/enemy_sync.h"
#include "redead_death.h"
#include "gameplay.h"
#define MP_ENEMY_STATE_ADDRESS 0x005e0000u
#define MP_ENEMY_LEDGER_MAX 128u
#define MP_ENEMY_LIST(context,category) ((context)+0x209c+(category)*8)
#define MP_ENEMY_NEXT 0x130
#define MP_ENEMY_DESTROYED 0x134
#define U32(a) (*(uint32_t *)(uintptr_t)(a))
#define U8(a) (*(uint8_t *)(uintptr_t)(a))
static uint32_t enemy_profile_type(uint32_t actor) {
    uint32_t profile=U32(actor+0x144);
    if(profile<0x50cd84 || profile>=0x50cd84+0x1db*0x20 || ((profile-0x50cd84)&31u))return 0xffff;
    return (profile-0x50cd84)/0x20;
}
static void enemy_zone(uint32_t context,uint32_t *scene,uint32_t *room,uint32_t *age) {
    if(context){*scene=*(uint16_t *)(context+0x104);*room=U8(context+0x4c30);}
    *age=U32(0x58795c);
}
static void enemy_zone_reset(void) {enemy_ganon_reset();}
static void enemy_spawned(uint32_t type) {if(type==0x17a)enemy_ganon_reset();}
static int enemy_health_read(uint32_t type,uint32_t actor,uint32_t *health) {
    int result=enemy_health_boss_read(type,actor,health);
    if(!result)result=enemy_health_extra_read(type,actor,health);
    if(!result)result=enemy_health_ordinary_read(type,actor,health);
    if(result<0)return 0;
    if(!result)*health=U8(actor+0xb7);
    return *health<=255;
}
static int enemy_health_write(uint32_t type,uint32_t actor,uint32_t health) {
    int result=enemy_health_boss_write(type,actor,health);
    if(!result)result=enemy_health_extra_write(type,actor,health);
    if(result<0)return 0;
    if(!result)U8(actor+0xb7)=(uint8_t)health;
    return 1;
}
static int enemy_die(uint32_t type,uint32_t actor,uint32_t context) {
    if(type!=0x90) {
        int result=enemy_death_ordinary(type,actor,context);
        if(!result)result=enemy_death_extra(type,actor,context);
        if(!result)result=enemy_death_boss(type,actor,context);
        return result?1:0;
    }
    if(!mp_redead_prepare((uint8_t *)(uintptr_t)actor,enemy_animation))return 2;
    uint32_t p=U32(context+0x20c4);
    for(unsigned n=0;p && n<201;n++,p=U32(p+0x130))
        if(p!=actor && *(uint16_t *)p==0x90 && *(int16_t *)(p+0x1c)>=0)U32(p+0x124)=actor;
    ((void (*)(uint32_t,uint32_t))0x375bcc)(actor,0x1000357);
    ((void (*)(uint32_t,uint32_t,uint32_t,uint32_t))0x374444)(context,0,actor+0x28,0x90);
    return 1;
}
static int enemy_wait(uint32_t type,uint32_t actor,uint32_t context,uint32_t player,uint32_t pending,uint32_t lower) {
    if(pending) {
        uint32_t held=type==0xdd && *(uint16_t *)(actor+0x3e8);
        uint32_t link=U32(context+0x20ac);
        if(type==0x4b && link && (U32(link+0x1714)&0x80) && U32(link+0x124)==actor)held=1;
        if(held)return 1;
    }
    /* Multi-phase bosses retain a pending minimum while native intros,
     * transitions and pause menus own the game. No remote camera takeover. */
    const EnemyType *kind=mp_enemy_type(type);
    if(kind && kind->boss && kind->choice>=48 && !mp_gameplay_now(context,player))return pending || lower;
    return 0;
}
#include <zelda3ds/enemy_runtime.h>
_Static_assert(sizeof(EnemyState)<=0x3ff0,"Enemy ledger overlaps Ganon phase latch");
_Static_assert(sizeof(EnemySyncBus)<=0x3000,"Enemy bus exceeds reserve");
