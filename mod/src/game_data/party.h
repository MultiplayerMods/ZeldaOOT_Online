#ifndef MP_PARTY_H
#define MP_PARTY_H
#include "protocol.h"
#define MP_PARTY_ADDRESS 0x00600000u
/* Additional buses deliberately have no discovery magic: only the original
 * bus owns source capture. Each slot has one writer. */
typedef struct {
    SharedMemoryBus extra[MR_BUS_PEERS-1u];
} PartySyncBus;
#ifdef __cplusplus
static_assert(sizeof(PartySyncBus)<=0x2000);
#else
_Static_assert(sizeof(PartySyncBus)<=0x2000,"Party bus exceeds reserve");
#endif
#endif
