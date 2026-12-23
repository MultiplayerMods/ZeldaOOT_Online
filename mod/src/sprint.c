#include "sprint.h"
#include <modrelay/config.h>
#include "game_data/sprint.h"
#include "gameplay.h"
#define SPRINT_BUS ((volatile SprintSettingsBus *)MP_SPRINT_ADDRESS)
_Static_assert(MP_SPRINT_ADDRESS+sizeof(SprintSettingsBus)<0x5e73e8u,"Sprint control reserve overflow");
void sprint_init(void) {
    SPRINT_BUS->enabled=1;
}
static uint32_t held_buttons(void) {
    const volatile uint32_t *hid=(const volatile uint32_t *)0x10002000;
    for(unsigned attempt=0;attempt<3;attempt++) {
        uint32_t index=hid[4];if(index>=8)return 0;
        mr_config_fence();uint32_t held=hid[10+index*4];mr_config_fence();
        if(index==hid[4])return held;
    }
    return 0;
}
int sprint_eligible(uint32_t player,uint32_t context) {
    /* Check identity and current action anew at each hook, including the hook
     * reached after the native action dispatcher has processed A / rolling. */
    if(SPRINT_BUS->enabled!=1 || !player || !context || GP_U32(context+0x20ac)!=player ||
       GP_U32(player+0x1708)!=MP_SPRINT_WALK_ACTION)return 0;
    uint32_t held=held_buttons();if(!(held&1u))return 0;
    return mp_sprint_allowed(held,GP_U32(player+0x1708),GP_U32(0x58795c),1,
        mp_gameplay_now(context,player),*(volatile float *)(uintptr_t)(player+0x221c));
}
void sprint_velocity(uint32_t player,uint32_t context) {
    if(!sprint_eligible(player,context))return;
    /* The original 35fb14 has JUST recomputed these from the unmodified native
     * speed. Scale this update's X/Z once; preserve Y, gravity and both speed
     * fields (6c,221c). Never multiply last frame's velocity a second time. */
    *(volatile float *)(uintptr_t)(player+0x60)*=1.5f;
    *(volatile float *)(uintptr_t)(player+0x68)*=1.5f;
}
