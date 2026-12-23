#include "enemy_death.h"
#include <stdint.h>
#define U32(a) (*(uint32_t *)(uintptr_t)(a))
#define U16(a) (*(uint16_t *)(uintptr_t)(a))
#define U8(a) (*(uint8_t *)(uintptr_t)(a))

/* EUR 1.0: the flying actor owns HP; its child (profile A2) owns the
 * first death cutscene. Never register that child as a second enemy. */
static uint32_t head(uint32_t a) {
    uint32_t h=U32(a+0x128);
    if(h<0x100000 || h>=0x40000000 || (h&3))return 0;
    if(U32(h+0x144)!=0x50cd84+0xa2*0x20 || U32(h+0x124)!=a ||
       U32(h+0x134) || !U32(h+0x138))return 0;
    return h;
}
static int death_ready(uint32_t a,uint32_t h) {
    return h && (U32(h+0x2b0)==0x1386d4 ||
                 (U8(a+0x93f) && U32(h+0x140) && !U16(h+0x818)));
}
int enemy_health_dragon_read(uint32_t type,uint32_t a,uint32_t *health) {
    if(type!=0x96)return 0;
    int32_t hp=(int8_t)U8(a+0xb7);
    *health=hp>0?(uint32_t)hp:0;
    return 1;
}
int enemy_health_dragon_write(uint32_t type,uint32_t a,uint32_t health) {
    if(type!=0x96)return 0;
    /* During flight native collision handling clamps HP to at least 2.
     * Keep a pending network death until the native vulnerable head appears. */
    if(!health && !death_ready(a,head(a)))return -1;
    U8(a+0xb7)=(uint8_t)health;
    return 1;
}
__attribute__((naked,noinline)) static void death_animation(uint32_t model __attribute__((unused)),uint32_t end __attribute__((unused))) {
    __asm__ volatile(
        ".fpu vfp\n"
        "vmov s2,r1\n"
        "mov r1,#6\n"
        "mov r2,#3\n"
        "mov r3,#0\n"
        "vmov s1,r3\n"
        "ldr r3,=0x3f800000\n"
        "vmov s0,r3\n"
        "ldr r3,=0xc0400000\n"
        "vmov s3,r3\n"
        "ldr pc,=0x00375c08\n");
}
int enemy_death_dragon(uint32_t type,uint32_t a,uint32_t context) {
    if(type!=0x96)return 0;
    uint32_t h=head(a);
    if(!h)return 0;
    if(U32(h+0x2b0)==0x1386d4)return 1;
    if(!death_ready(a,h))return 0;
    /* Exact native fatal branch 20AAA4..20AB24. The head cutscene later
     * signals the flying actor through +940, which then finishes the boss. */
    int frames=((int (*)(uint32_t,uint32_t))0x36ae14)(h+0x1a4,6);
    union {float f;uint32_t u;} end;end.f=(float)frames;
    *(float *)(uintptr_t)(h+0x310)=end.f;
    death_animation(h+0x1a4,end.u);
    U32(h+0x2b0)=0x1386d4;
    U32(h+4)&=~1u;
    U16(h+0x818)=0;
    U16(h+0x2c6)=10;
    U16(h+0x2ca)=30000;
    ((void (*)(uint32_t,uint32_t))0x3655d0)(0,1);
    ((void (*)(uint32_t,uint32_t))0x375bcc)(h,0x1000349);
    ((void (*)(uint32_t,uint32_t))0x375b70)(context,h);
    return 1;
}
