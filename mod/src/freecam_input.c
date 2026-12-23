/* The C-stick, from the SDK's ir:rst session: the service takes one session
 * only, which the SDK opens for ZL, ZR and the Hub. */
#include <modrelay/extra_pad.h>
#include <modrelay/words.h>
#include <modrelay/config.h>
#include "freecam_runtime.h"
void freecam_init(void) {
    mr_zero_words(FC,sizeof(*FC));
    mr_zero_words((void*)FC_BUS,sizeof(*FC_BUS));
    FC->speed=6;FC_BUS->camera_settings=MP_CAMERA_DEFAULT;
    FC_BUS->camera_result=1; /* initialization pending first game update */
}
void freecam_before_update(uint32_t context) {
    if(!FC->attempted) {
        FC->attempted=1;FC->ready=mr_3ds_extra_pad()!=0;
        FC_BUS->camera_result=FC->ready?0:(uint32_t)-1;
    }
    if(context!=FC->context){FC->context=context;FC->active=0;FC_BUS->camera_active=0;}
    const volatile uint32_t *hid=(const volatile uint32_t*)0x10002000;
    uint32_t index=hid[4],held=0;
    if(index<8)held=hid[10+index*4];
    uint32_t pressed=held&~FC->old_buttons;FC->old_buttons=held;
    FC_BUS->camera_settings=mp_camera_buttons(FC_BUS->camera_settings,held,pressed);
    FC->speed=mp_camera_speed(FC_BUS->camera_settings);
    FC->input.cStick.dx=0;FC->input.cStick.dy=0;
    if(FC->ready) {
        const volatile uint32_t *ir=mr_3ds_extra_pad();
        for(unsigned attempt=0;attempt<3;attempt++) {
            uint32_t i=ir[4];if(i>7)break;mr_config_fence();
            uint32_t xy=ir[9+i*4];mr_config_fence();
            if(ir[4]!=i)continue;
            if(!i && ir[0]==ir[2] && ir[1]==ir[3])break;
            FC->input.cStick.dx=(int16_t)xy;FC->input.cStick.dy=(int16_t)(xy>>16);break;
        }
    }
    if(!(FC_BUS->camera_settings&MP_CAMERA_ENABLED)){FC->active=0;FC_BUS->camera_active=0;}
}
