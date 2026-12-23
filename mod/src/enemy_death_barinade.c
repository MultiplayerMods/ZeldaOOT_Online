#include "enemy_death.h"
#include <stdint.h>
#define U32(a) (*(uint32_t *)(uintptr_t)(a))
#define U16(a) (*(uint16_t *)(uintptr_t)(a))
#define U8(a) (*(uint8_t *)(uintptr_t)(a))
#define PHASE 0x516b14u
#define ROUND_HP 0x516b17u
static int vulnerable(uint32_t a) {
    return U32(a+0xf90)==0x396c58 &&
           *(int32_t *)(uintptr_t)(a+0xf9c)>=0 && !U16(a+0xf96);
}
int enemy_health_barinade_read(uint32_t type,uint32_t a,uint32_t *health) {
    if(type!=0xba)return 0;
    if(U16(a+0x1c)!=0xffff)return -1;
    if(U32(a+0xf90)==0x397974){*health=0;return 1;}
    uint32_t phase=U8(PHASE);
    /* Tentacle and jellyfish objectives are not ordinary HP rounds. */
    if(phase<15 || phase>17)return -1;
    int hp=(int8_t)U8(ROUND_HP);
    if(hp<1)hp=1;
    if(hp>4)hp=4;
    *health=(17-phase)*4+(uint32_t)hp;
    return 1;
}
int enemy_health_barinade_write(uint32_t type,uint32_t a,uint32_t health) {
    if(type!=0xba)return 0;
    if(health>12)return -1;
    uint32_t phase=U8(PHASE);
    if(U16(a+0x1c)!=0xffff || phase<15 || phase>17 || !vulnerable(a))return -1;
    uint32_t target=health?17-(health-1)/4:17;
    if(target>17)target=17;
    if(target>phase) {
        /* At most one native damage round per vulnerable window. Preserve
         * the retreat/recovery before accepting another remote round. */
        U8(PHASE)=(uint8_t)(phase+1);
        U8(ROUND_HP)=3;
        *(float *)(uintptr_t)(a+0x6c)=-10.0f;
        /* Native random retreat duration spans -255..-479 frames. The
         * shortest native duration avoids an RNG call with the game's VFP ABI. */
        *(int32_t *)(uintptr_t)(a+0xf9c)=-255;
        return -1;
    }
    if(!health)return 1; /* Death adapter prepares the complete native exit. */
    int hp=(int)(health-(17-phase)*4);
    if(hp<1)hp=1;
    if(hp<(int8_t)U8(ROUND_HP))U8(ROUND_HP)=(uint8_t)hp;
    return 1;
}
__attribute__((naked,noinline)) static void death_sound(uint32_t position __attribute__((unused)),uint32_t sound __attribute__((unused))) {
    __asm__ volatile(
        ".fpu vfp\n"
        "ldr r2,=0x3f800000\n"
        "vmov s0,r2\n"
        "ldr pc,=0x0036ef10\n");
}
int enemy_death_barinade(uint32_t type,uint32_t a,uint32_t context) {
    if(type!=0xba)return 0;
    if(U32(a+0xf90)==0x397974)return 1;
    if(U16(a+0x1c)!=0xffff || U8(PHASE)!=17 || !vulnerable(a))return 0;
    uint32_t effects=U32(0x516b24);
    if(effects<0x100000 || effects>=0x40000000-0x7d08 || (effects&3))return 0;
    /* Native terminal round, 396E4C..396EE0. Earlier objectives remain
     * local; their setup and child actors are never skipped. */
    U32(a+0xf9c)=0;
    U16(a+0xf96)=12;
    U8(ROUND_HP)=3;
    U8(PHASE)=18;
    death_sound(a+0x28,0x10003ac);
    U32(a+4)&=~5u;
    ((void (*)(uint32_t,uint32_t))0x3655d0)(0,1);
    U16(a+0xffa)=0xc31;
    U8(0x516b15)=14;
    U32(a+0x6c)=0;
    U32(a+0xfac)=0;
    U8(effects+0x7d08)=1;
    ((void (*)(uint32_t,int32_t))0x36ec14)(context,(int8_t)U8(context+0x4c30));
    U32(a+0xf90)=0x397974;
    ((void (*)(uint32_t,uint32_t))0x375b70)(context,a);
    return 1;
}
