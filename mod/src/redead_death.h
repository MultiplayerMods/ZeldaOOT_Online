#ifndef OOT_REDEAD_DEATH_H
#define OOT_REDEAD_DEATH_H
#include <stdint.h>
/* Adapter for EUR ID 0x90 only. The animation wrapper sets native s0=-1.0.
 * This preparation is shared with host tests; no collider or hit is forged. */
static inline int mp_redead_prepare(uint8_t *actor,void (*animation)(uint32_t,uint32_t)) {
    if(*(uint32_t *)(actor+0x950)==0x24d5dc || !*(uint32_t *)(actor+0x13c))return 0;
    animation((uint32_t)(uintptr_t)(actor+0x1e0),7);
    actor[0xb7]=0;*(uint32_t *)(actor+0x6c)=0;actor[0x964]=10;
    *(uint16_t *)(actor+0x954)=450;*(uint32_t *)(actor+4)&=~1u;
    *(uint32_t *)(actor+0x950)=0x24d5dc;
    return 1;
}
#endif
