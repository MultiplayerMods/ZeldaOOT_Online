#include <modrelay/words.h>
#include <modrelay/config.h>
#include "game_data/protocol.h"
#include "game_data/relay_sync.h"
#include "connection.h"
#include "visual.h"
#include "freecam_runtime.h"
#include "enemies.h"
#include "time_sync.h"
#include "sprint.h"
#include "draw_distance.h"
#include "horse.h"
#include "song_sync.h"
#include "relay_config.h"
#include <3ds/svc.h>
#include "imgui_overlay.h"
#include "item_buttons.h"
/* OoT3D Actor.world.pos: X +0x28, Y +0x2c, Z +0x30.
 * Called on the game thread before Play_Update, never from the worker. */
void mod_capture_game(uint32_t context) {
    volatile SharedMemoryBus *bus=(volatile SharedMemoryBus *)MP_GUEST_ADDRESS;
    bus->pose_valid=0;
    bus->scene_valid=0;
    uint32_t player=0;
    if (context) {
        bus->context_guest=context;
        bus->scene_id=*(volatile uint16_t *)(context+0x104);
        bus->scene_valid=bus->scene_id<0x80;
        /* ActorContext +0x208c, list +0x0c, PLAYER category 2,
           entries 8 bytes, first pointer +4 -> GlobalContext +0x20ac. */
        if (*(volatile uint32_t *)(context+0x20a8))
            player=*(volatile uint32_t *)(context+0x20ac);
    }
    if (player && context && *(volatile uint16_t *)player==0 &&
        *(volatile uint8_t *)(player+2)==2) {
        for(unsigned int i=0;i<3;i++) bus->position_bits[i]=*(volatile uint32_t *)(player+0x28+i*4);
        bus->pose_valid=1;
    }
    modrelay_config_tick();
    oot_connection_poll();
    oot_item_buttons_frame();
    visual_observe(context,bus->pose_valid?player:0);
    relay_sync_receive();
    horse_observe(context,bus->pose_valid?player:0);
    freecam_before_update(context);
    modrelay_camera_publish();
    enemies_tick(context,bus->pose_valid?player:0);
    time_sync_tick(context,bus->pose_valid?player:0);
    song_sync_tick(context,bus->pose_valid?player:0);
    relay_sync_publish();
    modrelay_diagnostics_publish();
}
/* The mod's 16 ms clock. */
static void heartbeat_worker(void *address) {
    volatile SharedMemoryBus *bus=(volatile SharedMemoryBus *)address;
    bus->state=MP_READY;
    for (;;) {
        ++bus->mod_heartbeat;
        svcSleepThread(16000000LL);
    }
}
void mod_init(void) {
    volatile SharedMemoryBus *bus=(volatile SharedMemoryBus *)MP_GUEST_ADDRESS;
    mr_zero_words((void *)bus,sizeof(*bus));
    visual_init();
    horse_init();
    freecam_init();
    enemies_init();
    time_sync_init();
    sprint_init();
    draw_distance_init();
    song_sync_init();
    modrelay_config_init();
    relay_sync_init();
    oot_imgui_init();
    uint32_t thread=0;
    /* The heartbeat is the mod's 16 ms clock. Run it just above the game's
     * priority (0x30): at equal priority it only runs when the game thread
     * blocks, and a busy frame stretches every tick-based delay. */
    int result=svcCreateThread(&thread,heartbeat_worker,MP_GUEST_ADDRESS,
                               (uint32_t *)0x005cc000,0x2f,-2);
    bus->thread_result=(uint32_t)result;
    static const char ok[]="[ZeldaOOT_Online] SharedMemoryBus initialise.\n";
    static const char fail[]="[ZeldaOOT_Online] Echec du thread d'horloge.\n";
    if(result==0) svcOutputDebugString(ok,sizeof(ok)-1);
    else svcOutputDebugString(fail,sizeof(fail)-1);
}
