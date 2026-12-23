#ifndef OOT_FREECAM_RUNTIME_H
#define OOT_FREECAM_RUNTIME_H
#include "game_data/protocol.h"
#define Version_EUR 1
#include "../third_party/freecam/z3D/z3D.h"
typedef struct {
    struct { struct { int16_t dx,dy; } cStick; } input;
    int16_t pitch,yaw;
    float distance;
    uint16_t phase;
    uint16_t padding;
    uint32_t speed,active,context,attempted,ready,old_buttons;
} FreeCamState;
#define FC ((FreeCamState*)0x005ce000)
#define FC_BUS ((volatile CameraSettingsBus*)(MP_GUEST_ADDRESS+MP_CAMERA_OFFSET))
_Static_assert(sizeof(FreeCamState)<=0x1000,"Free camera state overlaps payload");
_Static_assert(sizeof(Camera)==0x1bc,"Camera ABI");
_Static_assert(offsetof(Camera,globalCtx)==0xd4,"Camera context ABI");
_Static_assert(offsetof(Camera,camDir)==0x182,"Camera rotation ABI");
_Static_assert(offsetof(GlobalContext,mainCamera)==0x364,"Main camera ABI");
_Static_assert(offsetof(GlobalContext,view.eye)==0x1b8,"View ABI");
_Static_assert(offsetof(Player,stateFlags1)==0x1710,"Player ABI");
void freecam_init(void);
void freecam_before_update(uint32_t context);
uint32_t freecam_enabled(Camera* camera);
void freecam_update(Vec3s* out,Camera* camera);
#endif
