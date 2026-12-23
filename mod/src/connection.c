#include "relay_config.h"
#include "connection.h"
#include "hub.h"
#include <modrelay/ui/game_hub.h>
#include "game_data/protocol.h"
#include "game_data/relay_config_address.h"
#include <modrelay/native.h>
#include <modrelay/nickname.h>
#include <modrelay/settings.h>

enum { NativeCapacity = 8192, NativeStart = 0x710000, NativeEnd = 0x750000 };
enum { NetworkStack = 0x4000, NetworkPriority = 0x2f };
/* The graphics system counts its work here. The count stops while the HOME
 * Menu suspends the game thread. */
enum { GraphicsActivity = 0x5be644 };
enum { LastSave = 2, ConnectionFocus = 3, ConnectionTouch = 4 };
enum { ButtonX = 210, ButtonY = 202, ButtonWidth = 100, ButtonHeight = 36 };
/* Title atlas (RGBA4, 512 wide) and save menu atlas (ETC1A4, 256 wide). */
enum { TitleAtlasWidth = 512, SaveAtlasWidth = 256 };
enum { TitleTouch = 0x504fac, TitleSelection = 0x504fb4, GraphicsSystem = 0x5be5b8, GxStateAll = 0x3fff };
typedef struct {
    uint32_t keyboard_active;
    uint32_t native_heap;
    mr_link link;
    mr_transport transport;
    mr_3ds_native native;
    uint32_t initialized;
    uint32_t atlas_ready;
    uint32_t save_atlas_ready, save_focus, save_touch, save_shown;
    float save_quads[3][20];
    uint8_t rx[NativeCapacity + MR_RELAY_HEADER_SIZE], tx[NativeCapacity + MR_RELAY_HEADER_SIZE];
    uint32_t mailboxes[NativeCapacity * 6 + 1024];
    uint32_t network_stack[NetworkStack / 4];
    /* Last server address and settings, in the game's save data. */
    mr_settings saved;
} Connection;

#define STATE ((Connection *)NativeStart)
#define CONFIG ((const mr_config_bus *)RELAY_CONFIG_ADDRESS)
#define U32(address) (*(uint32_t *)(uintptr_t)(address))
mr_transport *const oot_transport = &STATE->transport;
_Static_assert(NativeStart + sizeof(Connection) <= NativeEnd,
               "Connection storage exceeds BSS");
_Static_assert(offsetof(Connection, keyboard_active) == 0, "Update assembly address");
_Static_assert(OOT_CHAT_ADDRESS + sizeof(mr_chat) <= OOT_REMOTE_ADDRESS &&
               OOT_REMOTE_ADDRESS + sizeof(mr_remote) <= OOT_CHAT_END, "Chat storage exceeds its reserve");
_Static_assert(offsetof(Connection, native_heap) == 4, "Update heap hook offset");

uint32_t oot_hub_session(void) {
    return mr_config_session(mr_config_find(CONFIG, MR_SESSION_KEY));
}

mr_link *oot_link(void) {
    return &STATE->link;
}

void oot_connection_exit(void) {
    mr_3ds_link_close(&STATE->link);
}

static void setup_native(void) {
    STATE->native.use_reserved_memory = STATE->native_heap != 0;
    STATE->native.keyboard_address = STATE->native_heap ? STATE->native_heap : 0x0f000000;
    STATE->native.socket_address = STATE->native.keyboard_address + 0x1000;
    STATE->native.apt_parameter_event = 0x0054a8cc;
    STATE->native.gsp_handle = 0x00558aac;
    STATE->native.keyboard_active = &STATE->keyboard_active;
}

static void init_connection(void) {
    static mr_memory_bus *const lanes[] = {
        OOT_POSE_LANE, OOT_NAME_LANE, OOT_HORSE_LANE, OOT_TIME_LANE, OOT_ENEMY_LANE, OOT_SONG_LANE
    };
    STATE->initialized = 1;
    setup_native();
    mr_link_init(&STATE->link, oot_transport, mr_config_find(CONFIG, MR_SESSION_KEY), OOT_POSE_LANE);
    STATE->link.activity = (const volatile uint32_t *)GraphicsActivity;
    mr_settings_bind_link(&STATE->saved, &STATE->link);

    const mr_transport_driver driver = mr_3ds_transport_driver(&STATE->native);
    if (!mr_transport_init(oot_transport, &driver, STATE->rx, STATE->tx, NativeCapacity)) return;
    if (!mr_transport_bind_lanes(oot_transport, lanes, sizeof(lanes) / sizeof(lanes[0]),
                                 STATE->mailboxes, sizeof(STATE->mailboxes))) return;
    if (!mr_transport_set_source_title(oot_transport, "Ocarina of Time 3D")) return;
    mr_transport_bind_nickname(oot_transport, mr_config_find(CONFIG, MR_SYSTEM_NICKNAME_KEY));
    if (OOT_CHAT->magic[0]) mr_transport_bind_chat(oot_transport, OOT_CHAT);
    mr_3ds_link_start(&STATE->link, (void *)((uintptr_t)(STATE->network_stack + NetworkStack / 4) & ~7u),
                      NetworkPriority);
}

/* The applet takes the GPU and leaves its own shader and register state in
 * it; a game draw issued afterwards hangs the GPU. Bracket the applet the way
 * the game's HOME Menu handler does: finish the command list in flight, then
 * mark the whole GX state dirty and resend it (nngxUpdateState/ValidateState). */
static void open_keyboard(void (*keyboard)(void)) {
    ((void (*)(uint32_t))0x31025c)(GraphicsSystem);
    keyboard();
    ((void (*)(uint32_t))0x2ffe40)(GxStateAll);
    ((void (*)(uint32_t, uint32_t))0x300084)(GxStateAll, 1);
}

static void link_keyboard(void) {
    mr_link_keyboard(&STATE->link);
}

mr_transfer_status oot_text_keyboard(const mr_text_prompt *prompt, char *out, unsigned capacity) {
    return mr_3ds_text_keyboard(&STATE->native, prompt, out, capacity);
}

static void hub_keyboard(void) {
    mr_game_hub_update();
}

static bool keyboard_pending(void) {
    return mr_link_keyboard_due(&STATE->link);
}


void oot_connection_poll(void) {
    if (!STATE->saved.name) {
        STATE->saved.storage = mr_3ds_storage_driver();
        STATE->saved.name = "modrelay.bin";
        STATE->saved.config = (mr_config_bus *)CONFIG;
    }
    mr_settings_update(&STATE->saved);
    // The Hub opened by its shortcut connects too.
    if (!STATE->initialized && mr_game_hub_is_open()) init_connection();
    // A message for the room, from the Hub.
    if (mr_game_hub_keyboard_due()) {
        if (!STATE->initialized) setup_native();
        open_keyboard(hub_keyboard);
        return;
    }
    if (!STATE->link.thread || !mr_link_keyboard_due(&STATE->link)) return;
    open_keyboard(link_keyboard);
    if (U32(TitleTouch) == ConnectionTouch) U32(TitleTouch) = UINT32_MAX;
}

static void toggle_connection(void) {
    // The Hub shows the connection, and connects or disconnects from there.
    if (mr_game_hub_ready()) {
        if (!STATE->initialized) init_connection();
        mr_game_hub_open();
        return;
    }
    // A Hub session owns the link: without the game's Hub, the button does nothing.
    if (oot_hub_session()) return;
    if (!mr_link_open(&STATE->link)) {
        if (!STATE->initialized) init_connection();
        const SharedMemoryBus *bus = (const SharedMemoryBus *)MP_GUEST_ADDRESS;
        if (!STATE->link.thread || bus->thread_result != 0 || bus->state != MP_READY) return;
    }
    mr_link_toggle(&STATE->link);
}

static void activate_button(void) {
    U32(TitleTouch) = UINT32_MAX;
    toggle_connection();
}

/* Shown during a Hub session too: it opens the game's Hub, where the Hub
 * session leaves nothing to connect. */
static bool button_visible(void) {
    return STATE->atlas_ready && U32(0x504fb0) == 3;
}

static void play_menu_sound(uint32_t sound) {
    ((void (*)(uint32_t, uint32_t, uint32_t, uintptr_t, uintptr_t))0x37547c)(
        sound, 0, 4, 0x54ac20, 0x54ac24);
}

void oot_title_clear(void) {
    if (U32(TitleSelection) == ConnectionFocus) U32(TitleSelection) = LastSave;
    if (U32(TitleTouch) == ConnectionTouch) U32(TitleTouch) = UINT32_MAX;
}

/* Extend the file-select indices. The save-opening branch accepts only 0–2,
 * so activation of the extra index must be handled before that branch. */
bool oot_title_input(void) {
    if (!button_visible()) {
        oot_title_clear();
        return false;
    }
    if (keyboard_pending()) return true;

    bool (*hit)(unsigned, unsigned, unsigned, unsigned, unsigned) = (void *)0x33f428;
    if (U32(TitleTouch) == ConnectionTouch) {
        if (hit(ButtonX, ButtonY, ButtonWidth, ButtonHeight, 2)) {
            U32(TitleTouch) = UINT32_MAX;
            play_menu_sound(0x10004c0);
            activate_button();
        } else if (!hit(0, 0, 320, 240, 0)) {
            U32(TitleTouch) = UINT32_MAX;
        }
        return true;
    }
    if (U32(TitleTouch) == UINT32_MAX && hit(ButtonX, ButtonY, ButtonWidth, ButtonHeight, 1)) {
        U32(TitleTouch) = ConnectionTouch;
        U32(TitleSelection) = ConnectionFocus;
        return true;
    }

    const uint32_t pressed = ((uint32_t (*)(void))0x33b5ec)();
    if (U32(TitleSelection) == ConnectionFocus) {
        if (pressed & 2u || hit(4, 204, 52, 32, 1)) {
            oot_title_clear();
            return false;
        }
        if ((pressed & 1u) && !hit(16, 48, 288, 44, 1) &&
            !hit(16, 100, 288, 44, 1) && !hit(16, 152, 288, 44, 1)) {
            if (U32(TitleTouch) == UINT32_MAX) {
                play_menu_sound(0x10004c0);
                activate_button();
            }
            return true;
        }
        // A save tap changes the native index itself. Up also follows the
        // original navigation branch and moves from index 3 to index 2.
        return false;
    }

    const uint32_t navigation = ((uint32_t (*)(void))0x33b5d0)();
    if (U32(TitleSelection) == LastSave && U32(TitleTouch) == UINT32_MAX &&
        !(pressed & 3u) && (navigation & 0x80u) && !hit(0, 0, 320, 240, 1)) {
        U32(TitleSelection) = ConnectionFocus;
        play_menu_sound(0x10004be);
        return true;
    }
    return false;
}

/* The Multiplayer button face, painted into a free area of the title atlas. */
static const uint16_t title_label_origin[2] = {352, 144};

static void set_button_uv(uint32_t geometry, bool visible) {
    float *uv = (float *)(uintptr_t)U32(geometry + 0x14);
    static const unsigned native_x[3][2] = {{128,136},{135,136},{136,144}};
    static const unsigned new_x[] = {0, 6, 90, 96};
    const uint16_t *origin = title_label_origin;
    const unsigned row = origin[1];
    for (unsigned i = 0; i < 3; ++i) for (unsigned j = 0; j < 4; ++j) {
        float *vertex = uv + (0x7e + i)*8 + j*2;
        const unsigned edge = j & 1;
        vertex[0] = (visible ? origin[0] + new_x[i+edge] : native_x[i][edge]) / 512.0f;
        vertex[1] = 1.0f - (visible ? row + (j >= 2 ? 32 : 0) :
                                         16 + (j >= 2 ? 36 : 0)) / 256.0f;
    }
}

void oot_title_layout(uint32_t geometry) {
    modrelay_config_tick();
    oot_connection_poll();
    const bool visible = button_visible();
    if (!visible || !geometry || U32(geometry) != 0xb8) {
        oot_title_clear();
        if (geometry && U32(geometry) == 0xb8 && STATE->atlas_ready)
            set_button_uv(geometry, false);
        ((void (*)(uint32_t))0x2f9a1c)(geometry);
        return;
    }

    float *offsets = (float *)(uintptr_t)U32(geometry + 0x1c);
    set_button_uv(geometry, true);
    float *vertices = (float *)(uintptr_t)U32(geometry + 0x0c);
    float saved[12], saved_x[3][2][4];
    for (unsigned i = 0; i < 3; ++i) {
        float *body = offsets + 2*(0x7e + i);
        float *glow = offsets + 2*(0xb2 + i);
        saved[4*i] = body[0]; saved[4*i+1] = body[1];
        saved[4*i+2] = glow[0]; saved[4*i+3] = glow[1];
        body[0] = 156.0f; body[1] = 40.0f;
        glow[0] = 400.0f;
        glow[1] = 40.0f;
        for (unsigned v = 0; v < 4; ++v) {
            float *body_x = vertices + 12*(0x7e + i) + 3*v;
            float *glow_x = vertices + 12*(0xb2 + i) + 3*v;
            saved_x[i][0][v] = *body_x;
            saved_x[i][1][v] = *glow_x;
            if (i == 0 || (i == 1 && !(v & 1))) {
                *body_x -= 16.0f;
                *glow_x -= 16.0f;
            }
        }
    }
    ((void (*)(uint32_t))0x2f9a1c)(geometry);
    for (unsigned i = 0; i < 3; ++i) {
        float *body = offsets + 2*(0x7e + i);
        float *glow = offsets + 2*(0xb2 + i);
        body[0] = saved[4*i]; body[1] = saved[4*i+1];
        glow[0] = saved[4*i+2]; glow[1] = saved[4*i+3];
        for (unsigned v = 0; v < 4; ++v) {
            vertices[12*(0x7e + i) + 3*v] = saved_x[i][0][v];
            vertices[12*(0xb2 + i) + 3*v] = saved_x[i][1][v];
        }
    }
}
#include <modrelay/multiplayer_label.h>
#include <modrelay/pica_texture.h>

static unsigned ink_coverage(unsigned label, int x, int y) {
    (void)label;  // one label: Multiplayer
    if (x < 0 || x >= 96 || y < 8 || y >= 23) return 0;
    return (mr_multiplayer_label[y - 8][x / 2] >> ((x & 1) ? 0 : 4)) & 15;
}

static uint16_t shade_pixel(uint16_t pixel, unsigned color, unsigned alpha) {
    unsigned result = pixel & 15;
    for (unsigned shift = 4; shift <= 12; shift += 4) {
        unsigned component = (pixel >> shift) & 15;
        result |= ((component * (15 - alpha) + color * alpha + 7) / 15) << shift;
    }
    return (uint16_t)result;
}

/* Preserve the constructor's complete ABI, including its optional allocator
 * and copy flag. Omitting r3 lets the indirect callee address become that
 * flag and makes the native constructor use an uninitialised allocator. */
uint32_t oot_title_load_atlas(uint32_t texture, uint32_t file, uint32_t allocator, uint32_t copy) {
    STATE->atlas_ready = 0;
    if (file && U32(file) == 0x62787463 && U32(file+4) == 0x40048 &&
        U32(file+0x14) == 0x48 && U32(file+0x24) == 0x40000 &&
        U32(file+0x2c) == 0x01000200 && U32(file+0x30) == 0x80336752) {
        uint16_t *pixels = (uint16_t *)(uintptr_t)(file + 0x48);
        for (int y = 0; y < 32; ++y) for (int x = 0; x < 96; ++x) {
            // Keep the original border. Sample the green interior beside
            // the baked Copy text to provide the new label's background.
            unsigned source_x = x < 6 ? x : (x >= 90 ? x - 16 : 6 + (x-6)*68/84);
            if (y >= 6 && y <= 24 && source_x >= 11 && source_x <= 68) source_x = 9 + x % 2;
            uint16_t pixel = pixels[mr_pica_texel(TitleAtlasWidth, 144 + source_x, 24 + y)];
            unsigned shadow = 0;
            for (int dy = -1; dy <= 1; ++dy) for (int dx = -1; dx <= 1; ++dx) {
                unsigned sample = ink_coverage(0, x+dx, y+dy);
                if (sample > shadow) shadow = sample;
            }
            pixel = shade_pixel(pixel, 1, shadow);
            pixel = shade_pixel(pixel, 15, ink_coverage(0, x, y));
            pixels[mr_pica_texel(TitleAtlasWidth, title_label_origin[0] + x,
                                 title_label_origin[1] + y)] = pixel;
        }
        STATE->atlas_ready = 1;
    }
    return ((uint32_t (*)(uint32_t,uint32_t,uint32_t,uint32_t))0x3012b4)(texture,file,allocator,copy);
}

/* START save prompt. Its layout already holds a hidden bottom-right button
 * for the options screen: frame quads 68-70, face quad 71 and glow quads
 * 72-77. Quads draw in index order and the frame is opaque, so the face uses
 * 71-73: the native Options face (top and bottom strips) around a text band
 * painted into a free 96x16 area of the atlas. */
enum { SaveTextures = 0x55b490, SaveAtlasSlot = 12, SaveAtlasBytes = 0x10000 };
enum { SaveStateIdle = 1, SaveStateOptions = 15, SaveModePrompt = 2 };
enum { SaveFaceX = 220, SaveFaceY = 204, SaveFaceWidth = 96, SaveFaceHeight = 32 };
enum { SaveBandTop = 8, SaveBandHeight = 16, OptionsFaceX = 0, OptionsFaceY = 176 };
enum { SaveRowQuad = 15, SaveFrameQuad = 68, SaveTopQuad = 71, SaveBandQuad, SaveBottomQuad,
       SaveGlowQuad = 75 };
enum { SaveSoundConfirm = 0x100048d, SaveSoundMove = 0x100048e };
enum { PadA = 1, PadRight = 0x10, PadLeft = 0x20, PadUp = 0x40 };

typedef struct {
    uint32_t count;
    float width, height;
    float *vertices, *placed, *uv, *colors, *offsets;
} MenuLayout;

typedef struct {
    uint32_t mesh, drawer;
    MenuLayout *layout;
    uint32_t cursor_mesh, cursor_drawer, cursor_layout, cursor, message[2];
    uint32_t state, mode, counter, option, x, y;
} SaveMenu;
#define SAVE_MENU ((SaveMenu *)0x50a508)
_Static_assert(offsetof(SaveMenu, state) == 0x24 && offsetof(SaveMenu, y) == 0x38, "Save menu layout");

static const uint8_t save_band_origin[2] = {160, 176};

static bool paint_save_labels(uint32_t file) {
    if (!file || U32(file) != 0x62787463 || U32(file+4) != SaveAtlasBytes + 0x48 ||
        U32(file+0x14) != 0x48 || U32(file+0x24) != SaveAtlasBytes ||
        U32(file+0x2c) != 0x01000100 || U32(file+0x30) != 0x675b) return false;
    uint8_t *blocks = (uint8_t *)(uintptr_t)(file + 0x48);
    // Take the stone colour from a native block beside the Options text.
    const uint8_t *sample = mr_etc1a4_block(blocks, SaveAtlasWidth, OptionsFaceX + 16, OptionsFaceY + SaveBandTop + 4);
    const uint32_t colour = sample[12] | (sample[13] << 8) | (sample[14] << 16) | ((uint32_t)sample[15] << 24);
    uint32_t base = 2u | (7u << 2) | (7u << 5);  // differential mode, both tables at +-47 and +-183
    for (unsigned i = 0; i < 3; ++i) {
        const unsigned shift = 27 - 8 * i;
        unsigned level = colour & 2u ? (colour >> shift) & 31u : ((colour >> (shift + 1)) & 15u) * 33u / 16u;
        level = level * 8u + 47u;  // The fill is the table's -47 step.
        base |= (level > 255u ? 31u : (level + 4u) / 8u) << shift;
    }
    for (unsigned row = 0; row < SaveBandHeight; row += 4)
        for (unsigned column = 0; column < SaveFaceWidth; column += 4) {
            const int x = (int)column, y = SaveBandTop + (int)row;
            bool inked = column >= 20 && column < 80;  // The native Options text sits here.
            for (int dy = 0; dy < 4 && !inked; ++dy) for (int dx = 0; dx < 4 && !inked; ++dx)
                inked = mr_text_shadow(ink_coverage, 0, x + dx, y + dy) != 0;
            uint8_t *block = mr_etc1a4_block(blocks, SaveAtlasWidth, save_band_origin[0] + column,
                                         save_band_origin[1] + row);
            if (inked) {
                mr_etc1a4_paint_text(block, base, ink_coverage, 0, x, y);
            } else {
                const uint8_t *native = mr_etc1a4_block(blocks, SaveAtlasWidth, OptionsFaceX + column, OptionsFaceY + y);
                for (unsigned i = 0; i < 16; ++i) block[i] = native[i];
            }
        }
    return true;
}

/* Called for each of the sixteen common menu textures before its upload. */
uint32_t oot_save_load_atlas(uint32_t texture, uint32_t file, uint32_t slot) {
    if (slot == SaveAtlasSlot) STATE->save_atlas_ready = paint_save_labels(file);
    return ((uint32_t (*)(uint32_t,uint32_t,uint32_t,uint32_t))0x3012b4)(texture, file, 0, 0);
}

static void set_quad(MenuLayout *layout, unsigned quad, unsigned x, unsigned y,
                     unsigned width, unsigned height, unsigned u, unsigned v) {
    float *vertices = layout->vertices + quad * 12, *uv = layout->uv + quad * 8;
    for (unsigned i = 0; i < 4; ++i) {
        const unsigned right = i & 1, bottom = i >> 1;
        vertices[i*3] = (float)(x + right * width);
        vertices[i*3 + 1] = (float)(y + bottom * height);
        vertices[i*3 + 2] = 0.0f;
        uv[i*2] = (float)(u + right * width) / layout->width;
        uv[i*2 + 1] = 1.0f - (float)(v + bottom * height) / layout->height;
    }
}

static void place_quad(MenuLayout *layout, unsigned quad, float x, float y, float alpha) {
    layout->offsets[quad*2] = x;
    layout->offsets[quad*2 + 1] = y;
    ((void (*)(MenuLayout *, const float *, uint32_t, uint32_t))0x2fcdec)(layout, &alpha, 1, quad);
}

static void hide_save_button(MenuLayout *layout) {
    if (!STATE->save_shown) return;
    STATE->save_shown = 0;
    // Give the options screen its quads back, hidden as it expects.
    for (unsigned quad = 0; quad < 3; ++quad) {
        float *vertices = layout->vertices + (SaveTopQuad + quad) * 12, *uv = layout->uv + (SaveTopQuad + quad) * 8;
        for (unsigned i = 0; i < 12; ++i) vertices[i] = STATE->save_quads[quad][i];
        for (unsigned i = 0; i < 8; ++i) uv[i] = STATE->save_quads[quad][12 + i];
    }
    for (unsigned quad = SaveFrameQuad; quad < SaveGlowQuad + 3; ++quad)
        place_quad(layout, quad, 400.0f, 0.0f, 1.0f);
}

static void show_save_button(MenuLayout *layout, bool held) {
    if (!STATE->save_shown) {
        STATE->save_shown = 1;
        for (unsigned quad = 0; quad < 3; ++quad) {
            const float *vertices = layout->vertices + (SaveTopQuad + quad) * 12;
            const float *uv = layout->uv + (SaveTopQuad + quad) * 8;
            for (unsigned i = 0; i < 12; ++i) STATE->save_quads[quad][i] = vertices[i];
            for (unsigned i = 0; i < 8; ++i) STATE->save_quads[quad][12 + i] = uv[i];
        }
    }
    const uint8_t *band = save_band_origin;
    const unsigned bottom = SaveBandTop + SaveBandHeight;
    set_quad(layout, SaveTopQuad, SaveFaceX, SaveFaceY, SaveFaceWidth, SaveBandTop, OptionsFaceX, OptionsFaceY);
    set_quad(layout, SaveBandQuad, SaveFaceX, SaveFaceY + SaveBandTop, SaveFaceWidth, SaveBandHeight, band[0], band[1]);
    set_quad(layout, SaveBottomQuad, SaveFaceX, SaveFaceY + bottom, SaveFaceWidth, SaveFaceHeight - bottom,
             OptionsFaceX, OptionsFaceY + bottom);
    // Follow the native bottom row through its slide animations. A held
    // button sinks and dims like the native ones.
    const float x = layout->offsets[SaveRowQuad*2], y = layout->offsets[SaveRowQuad*2 + 1];
    const float face_y = held ? y + 2.0f : y, alpha = held ? 0.7f : 1.0f;
    place_quad(layout, SaveTopQuad, x, face_y, alpha);
    place_quad(layout, SaveBandQuad, x, face_y, alpha);
    place_quad(layout, SaveBottomQuad, x, face_y, alpha);
    for (unsigned i = 0; i < 3; ++i) {
        place_quad(layout, SaveFrameQuad + i, x, y, 1.0f);
        place_quad(layout, SaveGlowQuad + i, held ? x : 400.0f, held ? y : 0.0f, 1.0f);
    }
}

/* Extends the native navigation: Right from Options reaches the button,
 * Left returns to Options and Up to the Yes/No row. Returns true when the
 * native handler must not see this frame's input. */
static bool save_menu_input(SaveMenu *menu) {
    bool (*hit)(unsigned, unsigned, unsigned, unsigned, unsigned) = (void *)0x33f428;
    if (STATE->save_touch) {
        if (hit(SaveFaceX, SaveFaceY, SaveFaceWidth, SaveFaceHeight, 2)) {
            STATE->save_touch = 0;
            play_menu_sound(SaveSoundConfirm);
            toggle_connection();
        } else if (!hit(0, 0, 320, 240, 0)) {
            STATE->save_touch = 0;
        }
        return true;
    }
    if (hit(SaveFaceX, SaveFaceY, SaveFaceWidth, SaveFaceHeight, 1)) {
        STATE->save_touch = STATE->save_focus = 1;
        menu->y = 1;
        return true;
    }
    const uint32_t navigation = ((uint32_t (*)(void))0x33b5d0)();
    if (!STATE->save_focus) {
        if (menu->y != 1 || !(navigation & PadRight)) return false;
        STATE->save_focus = 1;
        play_menu_sound(SaveSoundMove);
        return true;
    }
    if (((uint32_t (*)(void))0x33b5ec)() & PadA) {
        play_menu_sound(SaveSoundConfirm);
        toggle_connection();
        return true;
    }
    if (navigation & PadLeft) {
        STATE->save_focus = 0;
        play_menu_sound(SaveSoundMove);
        return true;
    }
    if (navigation & PadUp) {
        // The native handler moves to the top row and plays the sound.
        STATE->save_focus = 0;
        menu->x = 1;
    }
    return false;
}

extern void oot_call_float2(uint32_t function, uint32_t object, float first, float second);

void oot_save_menu_update(uint32_t context) {
    SaveMenu *menu = SAVE_MENU;
    const bool available = STATE->save_atlas_ready;
    bool handled = false;
    if (available && menu->state == SaveStateIdle && !keyboard_pending())
        handled = save_menu_input(menu);
    else
        STATE->save_focus = STATE->save_touch = 0;
    if (!handled) ((void (*)(uint32_t))0x4392c8)(context);
    if (menu->state != SaveStateIdle || menu->y != 1) STATE->save_focus = STATE->save_touch = 0;

    // The options screen takes the shared quads back once the row has slid
    // out. The native update switches to it on its last sliding frame.
    if (!available || menu->mode != SaveModePrompt ||
        (menu->state == SaveStateOptions && menu->counter >= 3)) {
        hide_save_button(menu->layout);
        return;
    }
    show_save_button(menu->layout, STATE->save_touch &&
        ((bool (*)(unsigned, unsigned, unsigned, unsigned, unsigned))0x33f428)(
            SaveFaceX, SaveFaceY, SaveFaceWidth, SaveFaceHeight, 0));
    if (STATE->save_focus) {
        oot_call_float2(0x2f7af4, menu->cursor, SaveFaceX - 4, SaveFaceY - 4);
        oot_call_float2(0x2f79b4, menu->cursor, SaveFaceWidth - 6, SaveFaceHeight - 6);
    }
}
