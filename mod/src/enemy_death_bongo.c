#include "enemy_death.h"
#include <stdint.h>
#define W(a) (*(uint32_t *)(uintptr_t)(a))
#define H(a) (*(uint16_t *)(uintptr_t)(a))
#define B(a) (*(uint8_t *)(uintptr_t)(a))
/* EUR 1.0 z_boss_sst: only params -1 is the head. The two hands have
 * independent collision health and must never become encounter identities.
 * Native fatal preparation: 29fa58..29fd00, following health check 29fa48.
 * Accept only combat actions, and wait for a held Link to be released. No
 * interruption of the intro or an already-running death camera. */
static int combat(uint32_t a) {
    switch(W(a+0x22c)) {
    case 0x119704:case 0x196404:case 0x21b740:case 0x153a50:
    case 0x23872c:case 0x1c5460:case 0x204184:case 0x1c5b78:
    case 0x1c5754:case 0x153ccc:case 0x21b6c4:return 1;
    default:return 0;
    }
}
int enemy_health_bongo_read(uint32_t type,uint32_t a,uint32_t *health) {
    if(type!=0xe9)return 0;
    if(H(a+0x1c)!=0xffff || W(a+0x13c)!=0x28d1c4)return -1;
    *health=B(a+0xb7);return 1;
}
int enemy_health_bongo_write(uint32_t type,uint32_t a,uint32_t health) {
    if(type!=0xe9)return 0;
    if(H(a+0x1c)!=0xffff || W(a+0x13c)!=0x28d1c4)return -1;
    /* Zero is committed together with the death camera, never on its own. */
    if(health)B(a+0xb7)=(uint8_t)health;
    return 1;
}
int enemy_death_bongo(uint32_t type,uint32_t a,uint32_t c) {
    if(type!=0xe9 || !combat(a) || W(0x5161a4)!=a)return 0;
    uint32_t hands[2]={W(0x516200),W(0x516204)};
    int16_t index=(int16_t)H(c+0xa64);if(index<0 || index>=4)return 0;
    uint32_t link=W(c+0x20ac),camera=W(c+0xa54+index*4);
    if(!link || !camera || !hands[0] || !hands[1])return 0;
    for(unsigned i=0;i<2;i++)if(H(hands[i])!=0xe9 || H(hands[i]+0x1c)!=i ||
        W(hands[i]+0x13c)!=0x28da40 || W(link+0x124)==hands[i])return 0;
    if(W(link+0x124)==a)return 0;
    B(a+0xb7)=0;
    ((void (*)(uint32_t,uint32_t))0x375b70)(c,a);
    enemy_animation_once_f(a+0x1a4,0x19,0xc0a00000); /* native morph -5 */
    ((void (*)(uint32_t,uint32_t,uint32_t,uint32_t,uint32_t,uint32_t))0x37547c)
        (0x10003df,a+0xee0,4,0x54ac20,0x54ac20,0x54ac24);
    ((void (*)(uint32_t,uint32_t,uint32_t,uint32_t,uint32_t))0x375ed8)(a,0x400000,255,0,90);
    B(a+0x128d)&=~3u;B(a+0xefe)&=~1u;H(a+0x234)=90;
    for(unsigned i=0;i<2;i++) {
        uint32_t h=hands[i];
        ((void (*)(uint32_t,uint32_t,uint32_t,uint32_t,uint32_t))0x375ed8)(h,0x400000,255,0,90);
        B(h+0xefe)&=~1u;
    }
    ((void (*)(uint32_t,uint32_t))0x3655d0)(0,1);
    H(0x57cfc6)=0;B(0x57cfc4)=1;B(0x57cfc5)=0;W(0x57cfc0)=0x516390;
    W(0x57cfd4)=0;W(0x57cfd8)=0;
    int16_t sub=((int16_t (*)(uint32_t))0x367d74)(c);H(0x516178)=(uint16_t)sub;
    ((void (*)(uint32_t,uint32_t,uint32_t))0x320d7c)(c,0,1);
    ((void (*)(uint32_t,int32_t,uint32_t))0x320d7c)(c,sub,7);
    ((void (*)(uint32_t,int32_t,uint32_t))0x338654)(c,sub,0);
    ((void (*)(uint32_t,uint32_t,uint32_t))0x36e980)(c,link,8);
    ((void (*)(uint32_t,uint32_t))0x367494)(c,c+0x2298);
    for(unsigned i=0;i<3;i++)W(0x57cf8c+i*4)=W(camera+0x8c+i*4);
    W(a+0x22c)=0x21b890;
    for(unsigned i=0;i<2;i++) {
        uint32_t h=hands[i];H(h+0xbc)=0;
        enemy_animation_f(h+0x1a4,W(0x5161d0+i*4),0x40400000); /* native morph +3 */
        H(h+0x234)=9;W(h+0x22c)=0x1966b8;
    }
    return 1;
}
