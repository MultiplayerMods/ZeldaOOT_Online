#ifndef OOT_IMGUI_OVERLAY_H
#define OOT_IMGUI_OVERLAY_H

#include <stdint.h>

/* ImGui on the bottom screen (imgui_overlay.c). */
void oot_imgui_init(void);
void oot_frame_hook(uint32_t lists);
int oot_touch_hook(void *reader, uint8_t *status);
int oot_pad_hook(void *reader, uint32_t *status);

#endif
