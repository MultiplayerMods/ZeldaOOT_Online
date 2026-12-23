#include "time_sync.h"
#include "song_sync.h"
#include "relay_config.h"
#include <modrelay/words.h>
#include <modrelay/config.h>
#include "game_data/protocol.h"
#include "game_data/time_sync.h"
#define U32(a) (*(volatile uint32_t *)(uintptr_t)(a))
#define U16(a) (*(volatile uint16_t *)(uintptr_t)(a))
#define U8(a) (*(volatile uint8_t *)(uintptr_t)(a))
#define BUS ((volatile TimeSyncBus *)MP_TIME_ADDRESS)
#define STATE ((TimeState *)0x005e6100u)
_Static_assert(sizeof(TimeSyncBus)<=0x100,"Time state overlap");
_Static_assert(0x5e6100u+sizeof(TimeState)<0x5e73e8u,"Time reserve overflow");
void time_sync_init(void) {
    for(unsigned i=0;i<sizeof(*BUS)/4;i++)((volatile uint32_t *)BUS)[i]=0;
    for(unsigned i=0;i<sizeof(*STATE)/4;i++)((uint32_t *)STATE)[i]=0;
}
void time_sync_tick(uint32_t context,uint32_t player) {
    uint32_t heartbeat=((volatile SharedMemoryBus *)MP_GUEST_ADDRESS)->mod_heartbeat;
    int gameplay=0;
    if(context && player && !song_sync_busy()) {
        /* Pinned EUR: native Player_InCsMode=36a7a0, pause getter=3695f8.
         * The former covers player scripted actions, ocarina and transitions.
         * Also reject global scripted cutscenes, pause, loading and pending CS. */
        gameplay=mp_time_gameplay(player,U32(0x588e3c),
            ((uint32_t (*)(void))0x3695f8)(),U8(context+0x22a0),
            ((uint32_t (*)(uint32_t))0x36a7a0)(context),U8(context+0x5c2d),
            U8(context+0x5401),U8(context+0x2a90),U8(0x588efa),U8(context+0x101));
    }
    TimeSnapshot local={0},remote={0};
    local.gameplay=mp_time_ready(STATE,context,gameplay);
    local.time=U16(0x587964);local.age=U32(0x58795c);local.epoch=STATE->epoch;
    local.heartbeat=heartbeat;
    uint32_t control=BUS->control_seq;mr_config_fence();
    uint32_t enabled=BUS->enabled,session=BUS->session;mr_config_fence();
    if(oot_time_sync_enabled() && !(control&1) && control==BUS->control_seq && enabled==1 && session) {
        local.enabled=1;local.session=session;
    }
    uint32_t seq=BUS->remote.seq;
    if(seq && !(seq&1)) {
        mr_config_fence();mr_copy_words(&remote,(const void *)&BUS->remote,sizeof(remote));mr_config_fence();
        if(seq!=BUS->remote.seq || remote.seq!=seq)remote.enabled=0;
    }
    if(mp_time_correction_allowed(STATE,heartbeat,&local,&remote)) {
        BUS->last_before=local.time;BUS->last_after=remote.time;
        /* Only change the actual day clock once. Let the native environment
         * update skybox time, night flags, lighting and events on its own. */
        U16(0x587964)=(uint16_t)remote.time;local.time=remote.time;
        STATE->last_correction=heartbeat;STATE->corrected=1;++BUS->corrections;
    }
    seq=(BUS->local.seq&~1u)+2;BUS->local.seq=seq-1;mr_config_fence();local.seq=seq;
    mr_copy_words((void *)((uintptr_t)&BUS->local+4),(const void *)((uintptr_t)&local+4),sizeof(local)-4);
    mr_config_fence();BUS->local.seq=seq;
}
