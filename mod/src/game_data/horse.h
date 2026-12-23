#ifndef MP_HORSE_H
#define MP_HORSE_H
#include "protocol.h"
#define MP_HORSE_ADDRESS 0x00628000u
/* Pose matrices are values only. age identifies the source player;
 * reserved is a receiver-owned appearance tag (1 = normal horse), never a pointer. */
typedef struct HorseSyncBus {
    PoseChannel local;
    PoseChannel remote[MR_BUS_PEERS];
    uint32_t enabled[MR_BUS_PEERS];
} HorseSyncBus;
static inline int mp_horse_valid(const PoseChannel *p) {
    return p->valid==0 || (p->valid==1 && p->scene<0x80 && p->source_epoch &&
        mp_validate_skeleton(p,p->age,p->limb_count)==MP_ARMATURE_APPLIED);
}
#ifdef __cplusplus
static_assert(sizeof(HorseSyncBus)<=0x2000);
#else
_Static_assert(sizeof(HorseSyncBus)<=0x2000,"Horse bus exceeds reserve");
#endif
#endif
