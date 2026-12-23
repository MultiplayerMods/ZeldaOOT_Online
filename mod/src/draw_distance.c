#include "draw_distance.h"
#include <modrelay/config.h>
#include "game_data/draw_distance.h"
#include "game_data/protocol.h"
#include "game_data/sprint.h"
#include "game_data/time_sync.h"
#define BUS ((volatile mr_distance_bus *)MP_DISTANCE_ADDRESS)
_Static_assert(0x5e6100u+sizeof(TimeState)<=MP_SPRINT_ADDRESS,"Time/sprint state overlap");
_Static_assert(MP_SPRINT_ADDRESS+sizeof(SprintSettingsBus)<=MP_DISTANCE_ADDRESS,"Sprint/distance overlap");
_Static_assert(MP_DISTANCE_ADDRESS+sizeof(mr_distance_bus)<=0x5e7400u,"Distance/song overlap");
void draw_distance_init(void){mr_distance_init(BUS);}
uint32_t draw_distance_scale(uint32_t native_bits){return mr_distance_scale(BUS,native_bits);}
uint32_t draw_distance_projection(uint32_t native_bits,uint32_t view){
    uint32_t context=((volatile SharedMemoryBus *)MP_GUEST_ADDRESS)->context_guest;
    /* Only the world's view. Inventory, title-screen and other preview views stay native. */
    if(!context || view!=context+0x188)return native_bits;
    return draw_distance_scale(native_bits);
}
