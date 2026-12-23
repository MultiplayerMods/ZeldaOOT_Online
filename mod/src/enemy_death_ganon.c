#include "enemy_death.h"
#include <stdint.h>
#define U32(a) (*(uint32_t *)(uintptr_t)(a))
#define U16(a) (*(uint16_t *)(uintptr_t)(a))
#define U8(a) (*(uint8_t *)(uintptr_t)(a))
/* Reserved tail of the private enemy ledger; no executable .bss required. */
#define ganon_actor U32(0x5e3ff0u)
#define ganon_phase_complete U32(0x5e3ff4u)
/* Called together with the room ledger reset, including scene reloads. */
void enemy_ganon_reset(void) {ganon_actor=0;ganon_phase_complete=0;}
static void ganon_track(uint32_t a) {
    if(ganon_actor!=a){ganon_actor=a;ganon_phase_complete=0;}
    if(U32(a+0x888)==0x19846c)ganon_phase_complete=1;
}

/* OOT3D EUR 1.0. See docs/research-boss-ganon.md for native evidence.
 * Only combat actions are writable; the organ, intro, resource-loading and
 * escape actors must retain ownership of their own state. */
static int ganondorf_combat(uint32_t a) {
    switch(U32(a+0xac0)) {
    case 0x124ac8:case 0x157ce4:case 0x11976c:case 0x11a548:
    case 0x10c160:case 0x11b6f8:case 0x126694:case 0x109e3c:
    case 0x1379d0:return 1;
    default:return 0;
    }
}
static int ganon_combat(uint32_t a) {
    switch(U32(a+0x888)) {
    case 0x3e5ff0:case 0x3eaa34:case 0x106bd8:case 0x3ddc28:
    case 0x10c808:case 0x12137c:return 1;
    case 0x19846c:
        /* The same action also owns the sword-recovery camera. */
        return U16(a+0xa9a)==0 && U16(a+0xa98)<10;
    default:return 0;
    }
}
static void animation(uint32_t a,uint32_t offset,uint32_t index,uint32_t end) {
    /* Native Ganondorf fatal branch uses morph 0; Ganon uses -5. */
    enemy_animation_f(a+offset,index,offset==0x228?0xc0a00000u:0u);
    int frames=((int (*)(uint32_t,uint32_t))0x36ae14)(a+offset,index);
    *(float *)(uintptr_t)(a+end)=(float)frames;
}
static void ganon_knockdown(uint32_t a) {
    ganon_track(a);
    if(ganon_phase_complete)return;
    ganon_phase_complete=1;
    U8(a+0xb7)=20;
    animation(a,0x228,7,0x88c);
    U32(a+0x888)=0x19846c;
    U16(a+0x8a4)=0;U16(a+0xa98)=0;U8(a+0xa32)=0;
    ((void (*)(uint32_t,uint32_t))0x375bcc)(a,0x100040e);
}
int enemy_health_ganon_read(uint32_t type,uint32_t a,uint32_t *health) {
    if(type==0xe8) {
        if(U32(a+0xac0)==0x138e04){*health=0;return 1;}
        if(!ganondorf_combat(a))return -1;
    } else if(type==0x17a) {
        ganon_track(a);
        if(U32(a+0x888)==0x13a9b4){*health=0;return 1;}
        if(!ganon_combat(a))return -1;
        int hp=(int8_t)U8(a+0xb7);
        if(!U8(a+0xa30)) {
            /* Phase one ends at 20 HP, then resets to 25 while the Master
             * Sword is unavailable. Encode progress above phase-two HP so
             * the room's minimum ledger survives this intentional reset. */
            *health=(ganon_phase_complete || hp<=20)?52u:(uint32_t)hp+32u;
        } else *health=hp>0?(uint32_t)hp:0;
        return 1;
    } else return 0;
    int hp=(int8_t)U8(a+0xb7);
    *health=hp>0?(uint32_t)hp:0;return 1;
}
int enemy_health_ganon_write(uint32_t type,uint32_t a,uint32_t health) {
    if(type==0xe8) {
        if(!ganondorf_combat(a) || !health || health>40)return -1;
        U8(a+0xb7)=(uint8_t)health;return 1;
    }
    if(type!=0x17a)return 0;
    ganon_track(a);
    if(!ganon_combat(a))return -1;
    if(!U8(a+0xa30)) {
        if(health<=52){ganon_knockdown(a);return 1;}
        if(ganon_phase_complete)return 1;
        if(health>62)return -1;
        U8(a+0xb7)=(uint8_t)(health-32);return 1;
    }
    if(!health || health>30)return -1;
    U8(a+0xb7)=(uint8_t)health;return 1;
}
int enemy_death_ganon(uint32_t type,uint32_t a,uint32_t context) {
    if(type==0xe8) {
        if(U32(a+0xac0)==0x138e04)return 1;
        if(!ganondorf_combat(a))return 0;
        int resource=((int (*)(uint32_t,uint32_t))0x363c10)(context+0x3a58,0x17d);
        if(resource<0 || !((int (*)(uint32_t,int))0x373074)(context+0x3a58,resource))return 0;
        U32(a+0x1a4)=(uint32_t)resource;
        animation(a,0x1a8,2,0xaf8);
        U32(a+0xac0)=0x138e04;U16(a+0x1000)=0;U32(a+0xffc)=0;
        U8(a+0xac4)=1;U32(a+0xe84)=0;U16(a+0xaf0)=4;U8(a+0xb7)=0;
        ((void (*)(uint32_t,uint32_t))0x375bcc)(a,0x1000440);
        ((void (*)(uint32_t,uint32_t))0x375bcc)(a,0x1000297);
        ((void (*)(uint32_t,uint32_t))0x3655d0)(0,1);
        return 1;
    }
    if(type!=0x17a)return 0;
    if(U32(a+0x888)==0x13a9b4)return 1;
    if(!ganon_combat(a))return 0;
    if(!U8(a+0xa30)){ganon_knockdown(a);return 0;}
    animation(a,0x228,7,0x88c);
    U32(0x588d28)|=4;
    U32(a+0x888)=0x13a9b4;U16(a+0x8a4)=0;U16(a+0xa98)=0;
    U8(a+0xa10)=4;U8(a+0xb7)=0;
    ((void (*)(uint32_t,uint32_t))0x375bcc)(a,0x100040e);
    /* Native death still waits for Link's final Master Sword interaction. */
    return 1;
}
