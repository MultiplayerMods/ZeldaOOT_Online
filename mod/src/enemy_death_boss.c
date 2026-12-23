#include "enemy_death.h"
#include <stdint.h>
#define U32(a) (*(uint32_t *)(uintptr_t)(a))
#define U16(a) (*(uint16_t *)(uintptr_t)(a))
#define U8(a) (*(uint8_t *)(uintptr_t)(a))
/* EUR 1.0: King Dodongo checks its signed 16-bit health in 29e828 every
 * update, independently of collisions. Gohma's zero-HP branch in 262258
 * needs its native animation/action/timers prepared explicitly. */
int enemy_health_boss_read(uint32_t type,uint32_t actor,uint32_t *health) {
    int result;
#define READ(n) result=enemy_health_##n##_read(type,actor,health);if(result)return result;
    OOT_BOSS_ADAPTERS(READ)
    int32_t value;
    if(type==0x27)value=*(int16_t *)(uintptr_t)(actor+0x764);
    else if(type==0x28 || type==0x52)value=(int8_t)U8(actor+0xb7);
    else return 0;
    *health=value>0?(uint32_t)value:0;return 1;
}
int enemy_health_boss_write(uint32_t type,uint32_t actor,uint32_t health) {
    int result;
#define WRITE(n) result=enemy_health_##n##_write(type,actor,health);if(result)return result;
    OOT_BOSS_ADAPTERS(WRITE)
    if(type==0x27){U16(actor+0x764)=(uint16_t)health;return 1;}
    return 0;
}
int enemy_death_boss(uint32_t type,uint32_t a,uint32_t context) {
    int result;
#define DEATH(n) result=enemy_death_##n(type,a,context);if(result)return result;
    OOT_BOSS_ADAPTERS(DEATH)
    if(type==0x27)return 1; /* native per-frame HP check owns the full death */
    if(type==0x52) {
        if(U32(a+0x238)==0x13bb74)return 1;
        ((void (*)(uint32_t,uint32_t))0x373d40)(a+0x1a4,2);
        int frames=((int (*)(uint32_t,uint32_t))0x36ae14)(a+0x1a4,2);
        *(float *)(uintptr_t)(a+0x278)=(float)frames*1.5f;
        U32(a+0x238)=0x13bb74;U16(a+0x3a2)=1;U32(a+4)&=~1u;
        U16(a+0x23c)=0;U8(a+0x270)=0x4b;
        ((void (*)(uint32_t,uint32_t))0x3655d0)(0,1);
        ((void (*)(uint32_t,uint32_t))0x375bcc)(a,0x100031f);
        ((void (*)(uint32_t,uint32_t))0x375b70)(context,a);
        return 1;
    }
    if(type!=0x28)return 0;
    if(U32(a+0x22c)==0x3d7210)return 1;
    uint32_t frames=((uint32_t (*)(uint32_t,uint32_t))0x36ae14)(a+0x1a4,9);
    union {float f;uint32_t u;} end;end.f=(float)frames;
    enemy_boss_animation(a+0x1a4,9,2,end.u);
    U32(a+0x1050)=0;U32(a+0x1054)=0;U32(a+0x22c)=0x3d7210;
    U16(a+0x256)=15;U16(a+0x25a)=1;U16(a+0x25c)=0;U16(a+0x25e)=0;
    U16(a+0x26e)=0x4b0;U16(a+0x26c)=0;U32(a+0x6c)=0;
    U32(a+4)&=~5u;U32(a+0xcc)=0;
    ((void (*)(uint32_t,uint32_t))0x3655d0)(0,1);
    ((void (*)(uint32_t,uint32_t))0x375b70)(context,a);
    return 1;
}
