#ifndef MP_SPRINT_H
#define MP_SPRINT_H
#include <stdint.h>
#define MP_SPRINT_ADDRESS 0x005e6200u
/* Local option only; enabled has a single writer (relay_config.c) after native startup. */
typedef struct {uint32_t enabled;} SprintSettingsBus;
#define MP_SPRINT_WALK_ACTION 0x004ba378u
/* No cached active flag or stored multiplier: this decision belongs to a single
 * native consumption of velocity / animation, and defaults to the native path. */
static inline int mp_sprint_allowed(uint32_t held,uint32_t action,uint32_t age,
    int current_player,int gameplay,float speed) {
    return (held&1u) && action==MP_SPRINT_WALK_ACTION && age<=1 &&
        current_player && gameplay && speed>0.0f && speed<100.0f;
}
#endif
