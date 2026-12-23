#include "enemy_death.h"
#include <stdint.h>
#define U32(a) (*(uint32_t *)(uintptr_t)(a))
#define U16(a) (*(uint16_t *)(uintptr_t)(a))
#define U8(a) (*(uint8_t *)(uintptr_t)(a))
/* EUR 1.0 executable: Twinrova init 1a7e18, merge 126758,
 * damage/fatal setup 349270; Morpha core init 1a6df4, update 1358d0,
 * fatal branch 11fa14..11faec. No pointers received from peers. */
static int actor_is(uint32_t a,uint32_t profile) {
    return a>=0x100000 && a<0x10000000 && !(a&3u) &&
        U32(a+0x144)==0x50cd84+profile*0x20;
}
static int sisters(uint32_t *koume,uint32_t *kotake) {
    *koume=U32(0x5168cc);*kotake=U32(0x5168d0);
    return actor_is(*koume,0xdc) && actor_is(*kotake,0xdc) &&
        U16(*koume+0x1c)==0 && U16(*kotake+0x1c)==1;
}
int enemy_health_phase_read(uint32_t type,uint32_t a,uint32_t *health) {
    if(type==0xc4) {
        if(U16(a+0x1c)!=0 || U32(a+0x13c)!=0x1358d0)return -1;
        *health=U16(a+0xfb8)>=100?0:U8(a+0xb7);
        return 1;
    }
    if(type!=0xdc)return 0;
    if(U16(a+0x1c)!=2 || U32(a+0x13c)!=0x18741c)return -1;
    uint32_t action=U32(a+0x1a4),k,t;
    if(action==0x1c8db4) {*health=28;return 1;}
    if(action==0x126758) {
        if(!sisters(&k,&t))return -1;
        uint32_t hits=U8(k+0xb7)+U8(t+0xb7);
        *health=24+(hits<4?4-hits:0);return 1;
    }
    if(action==0x1558a4) {*health=24;return 1;}
    *health=action==0x175918?0:U8(a+0xb7);
    return 1;
}
int enemy_health_phase_write(uint32_t type,uint32_t a,uint32_t health) {
    if(type==0xc4) {
        if(U16(a+0x1c)!=0 || U32(a+0x13c)!=0x1358d0)return -1;
        /* Leave a fatal minimum pending until tentacles release their camera. */
        if(health && health<=24 && U16(a+0xfb8)==0)U8(a+0xb7)=(uint8_t)health;
        return 1;
    }
    if(type!=0xdc)return 0;
    if(U16(a+0x1c)!=2 || U32(a+0x13c)!=0x18741c)return -1;
    uint32_t action=U32(a+0x1a4),k,t;
    if(action==0x1c8db4 || action==0x1558a4)return 1;
    if(action==0x126758) {
        if(!sisters(&k,&t))return 1;
        uint32_t hits=U8(k+0xb7)+U8(t+0xb7);
        uint32_t target=health<=24?4:(health<=28?28-health:0);
        /* Only touch a finished attack. Native 126758 still owns fusion,
         * including waiting until both sisters have returned to 3c95bc. */
        if(target>hits && U32(k+0x1a4)==0x3c95bc && U32(t+0x1a4)==0x3c95bc)
            U8(k+0xb7)=(uint8_t)(U8(k+0xb7)+target-hits);
        return 1;
    }
    if(health && health<=24 && action!=0x175918)U8(a+0xb7)=(uint8_t)health;
    return 1;
}
int enemy_death_phase(uint32_t type,uint32_t a,uint32_t context) {
    if(type==0xdc) {
        if(U16(a+0x1c)!=2 || U32(a+0x13c)!=0x18741c)return 0;
        if(U32(a+0x1a4)==0x175918)return 1;
        uint32_t action=U32(a+0x1a4);
        if(action==0x1c8db4 || action==0x126758 || action==0x1558a4)return 0;
        uint32_t k,t;if(!sisters(&k,&t))return 0;
        /* The native helper first prepares its stunned action and all timers
         * when called from another combat action. Its second branch performs
         * the native fatal setup. Neither call needs a collision/attacker. */
        if(action!=0x1555f4)
            ((void(*)(uint32_t,uint32_t,uint32_t))0x349270)(a,context,0);
        if(U32(a+0x1a4)!=0x1555f4)return 0;
        U8(a+0xb7)=1;
        ((void(*)(uint32_t,uint32_t,uint32_t))0x349270)(a,context,1);
        return U32(a+0x1a4)==0x175918;
    }
    if(type!=0xc4 || U16(a+0x1c)!=0 || U32(a+0x13c)!=0x1358d0)return 0;
    if(U16(a+0xfb8)>=100)return 1;
    if(U16(a+0xfb8)!=0 || U32(context+0x7f64)!=a)return 0;
    uint32_t first=U32(context+0x7f68),second=U32(context+0x7f6c);
    if(!actor_is(first,0xc4) || U16(first+0xfba)!=0)return 0;
    if(second && (!actor_is(second,0xc4) || U16(second+0xfba)!=0))return 0;
    /* Reproduce the native fatal branch after its camera guards. This is
     * deliberately independent of collider hit flags and attack pointers. */
    U8(a+0xb7)=0;U16(a+0x1b0)=5;U16(a+0x1d6)=38;
    U32(a+0x6c)=0;U16(a+0x1b6)=15;
    ((void(*)(uint32_t,uint32_t))0x375b70)(context,a);
    ((void(*)(uint32_t,uint32_t))0x3655d0)(0,1);
    U16(a+0xfb8)=100;U8(first+0x229)=0;U16(first+0x1b0)=200;U32(first+0x1fc)=0;
    if(second)U8(second+0x1ac)=1;
    uint32_t player=U32(context+0x20ac);
    if(player && U32(player+0x124)) {
        U16(player+0x2238)=101;U32(player+0x124)=0;U8(player+0x12bc)=0;
    }
    U16(a+0x1b8)=15;
    return 1;
}
