#ifndef OOT_RELAY_CONFIG_H
#define OOT_RELAY_CONFIG_H
/* Hub settings, camera and diagnostics on the configuration bus. */
#include <stdbool.h>
void modrelay_config_init(void);
void modrelay_config_tick(void);
void modrelay_camera_publish(void);
void modrelay_diagnostics_publish(void);
/* Comfort: ZL and ZR use I and II (on unless the player turns it off). */
bool oot_item_buttons_enabled(void);
bool oot_time_sync_enabled(void);
#endif
