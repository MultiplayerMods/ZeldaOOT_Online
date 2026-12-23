#ifndef MP_CAMERA_SETTINGS_H
#define MP_CAMERA_SETTINGS_H
#include <stdint.h>
#define MP_CAMERA_ENABLED 1u
#define MP_CAMERA_DEFAULT (MP_CAMERA_ENABLED | (3u<<8))
#define MP_CAMERA_OFFSET 0xf30u
/* Free camera state after the mod's shared block: settings come from the
 * Hub (relay_config.c) and the L+R shortcuts; never part of pose packets. */
typedef struct CameraSettingsBus {
    uint32_t camera_settings,camera_active,camera_result;
} CameraSettingsBus;
static inline uint32_t mp_camera_speed(uint32_t value) {
    const uint32_t speeds[7]={2,3,4,6,8,12,16};
    uint32_t index=(value>>8)&7u;return speeds[index<=6?index:3];
}
static inline uint32_t mp_camera_buttons(uint32_t value,uint32_t held,uint32_t pressed) {
    if((held&0x300u)!=0x300u)return value; /* both L and R */
    uint32_t index=(value>>8)&7u,axes=(value>>1)&3u;
    if((pressed&0x40u) && index<6)++index;
    if((pressed&0x80u) && index>0)--index;
    if(pressed&0x20u)axes=(axes-1u)&3u;
    if(pressed&0x10u)axes=(axes+1u)&3u;
    if(pressed&4u)value^=MP_CAMERA_ENABLED; /* L+R+Select */
    return (value&1u)|(axes<<1)|(index<<8);
}
#endif
