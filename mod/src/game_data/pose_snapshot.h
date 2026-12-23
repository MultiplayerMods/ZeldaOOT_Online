#ifndef MP_POSE_SNAPSHOT_H
#define MP_POSE_SNAPSHOT_H
#include "protocol.h"

/* The cached pose must survive a writer overlap. Only commit a complete read.
 * The caller supplies the platform's memory barrier (ARMv6K in the game). */
static inline int mp_read_pose_snapshot(const volatile PoseChannel *in,
    PoseChannel *cached,void (*barrier_fn)(void)) {
    PoseChannel candidate;
    for(uint32_t attempt=0;attempt<3;attempt++) {
        uint32_t seq=in->seq;
        if(!seq || (seq&1u)) continue;
        barrier_fn();
        uint32_t *dst=(uint32_t *)&candidate;
        const volatile uint32_t *src=(const volatile uint32_t *)in;
        for(uint32_t i=0;i<sizeof(candidate)/4;i++) dst[i]=src[i];
        barrier_fn();
        if(in->seq!=seq || candidate.seq!=seq) continue;
        uint32_t *out=(uint32_t *)cached;
        for(uint32_t i=0;i<sizeof(candidate)/4;i++) out[i]=dst[i];
        return 1;
    }
    return 0;
}
#endif
