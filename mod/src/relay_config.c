#include "relay_config.h"
#include <modrelay/config.h>
#include <modrelay/nickname.h>
#include <modrelay/language.h>
#include <modrelay/options.h>
#include "connection.h"
#include "hub.h"
#include "game_data/relay_config_address.h"
#include "game_data/relay_choices.h"
#include "game_data/camera_settings.h"
#include "game_data/draw_distance.h"
#include "game_data/enemy_sync.h"
#include "game_data/horse.h"
#include "game_data/nameplates.h"
#include "game_data/relay_sync.h"
#include "game_data/song_sync.h"
#include "game_data/sprint.h"
#include "game_data/time_sync.h"

#define CONFIG ((mr_config_bus *)RELAY_CONFIG_ADDRESS)
#define CAMERA ((volatile CameraSettingsBus *)(MP_GUEST_ADDRESS + MP_CAMERA_OFFSET))
#define DISTANCE ((volatile mr_distance_bus *)MP_DISTANCE_ADDRESS)
#define NAMES ((volatile mr_nameplate_bus *)MP_NAMES_ADDRESS)
#define SPRINT ((volatile SprintSettingsBus *)MP_SPRINT_ADDRESS)
#define PLAYER ((volatile SharedMemoryBus *)MP_GUEST_ADDRESS)
#define CLOCK ((volatile TimeSyncBus *)MP_TIME_ADDRESS)
#define SONGS ((volatile SongSyncBus *)MP_SONG_ADDRESS)
#define COUNT(array) (sizeof(array) / sizeof(*(array)))

_Static_assert(MP_ENEMY_ADDRESS + sizeof(EnemySyncBus) <= RELAY_CONFIG_ADDRESS,
               "Enemy/configuration overlap");
_Static_assert(RELAY_CONFIG_ADDRESS + sizeof(mr_config_bus) <= MP_HORSE_ADDRESS,
               "Configuration/horse overlap");

enum Setting {
    NamesEnabled, NamesScale, TimeSync, SongSync, EnemySync, DrawDistance, Sprint, ItemButtons,
    CameraEnabled, CameraInvertX, CameraInvertY, CameraSensitivity, ChoiceStart,
    SongChoiceStart = ChoiceStart + COUNT(relay_enemy_choices),
    Nickname = SongChoiceStart + COUNT(relay_song_choices),
    Session,
    // mr_chat_init's slot (MR_CHAT_KEY): the slots are numbered in the order
    // they are defined, so the diagnostics come after it.
    ChatKey,
    GameCompatible, PoseValid, Scene, Child, Bones, PositionX, PositionY, PositionZ,
    ClockGameplay, ClockCorrections, SongsApplied, SongsIgnored, CameraActive,
    CameraResult, Heartbeat, LastDiagnostic = Heartbeat
};
_Static_assert(LastDiagnostic < MR_CONFIG_CAPACITY,
               "Too many configuration settings");

static bool define_diagnostics(void) {
    return mr_config_define(CONFIG, MR_GAME_COMPATIBLE_KEY, MR_CONFIG_BOOL, mr_config_bool(true)) &&
        mr_config_define(CONFIG, MR_POSE_VALID_KEY, MR_CONFIG_BOOL, mr_config_bool(false)) &&
        mr_config_define(CONFIG, "diagnostic.scene_id", MR_CONFIG_INT, mr_config_int(-1)) &&
        mr_config_define(CONFIG, "diagnostic.child", MR_CONFIG_BOOL, mr_config_bool(false)) &&
        mr_config_define(CONFIG, "diagnostic.bones", MR_CONFIG_INT, mr_config_int(0)) &&
        mr_config_define(CONFIG, "diagnostic.position_x", MR_CONFIG_FLOAT, mr_config_float(0)) &&
        mr_config_define(CONFIG, "diagnostic.position_y", MR_CONFIG_FLOAT, mr_config_float(0)) &&
        mr_config_define(CONFIG, "diagnostic.position_z", MR_CONFIG_FLOAT, mr_config_float(0)) &&
        mr_config_define(CONFIG, "diagnostic.clock_gameplay", MR_CONFIG_BOOL, mr_config_bool(false)) &&
        mr_config_define(CONFIG, "diagnostic.clock_corrections", MR_CONFIG_INT, mr_config_int(0)) &&
        mr_config_define(CONFIG, "diagnostic.songs_applied", MR_CONFIG_INT, mr_config_int(0)) &&
        mr_config_define(CONFIG, "diagnostic.songs_ignored", MR_CONFIG_INT, mr_config_int(0)) &&
        mr_config_define(CONFIG, "diagnostic.camera_active", MR_CONFIG_BOOL, mr_config_bool(false)) &&
        mr_config_define(CONFIG, "diagnostic.camera_result", MR_CONFIG_INT, mr_config_int(0)) &&
        mr_config_define(CONFIG, "diagnostic.heartbeat", MR_CONFIG_INT, mr_config_int(0));
}


void modrelay_config_init(void) {
    mr_config_init(CONFIG, "zelda-oot-3ds");
    if (mr_config_define(CONFIG, "names.enabled", MR_CONFIG_BOOL, mr_config_bool(true)) &&
        mr_config_define(CONFIG, "names.scale", MR_CONFIG_FLOAT, mr_config_float(1)) &&
        mr_config_define(CONFIG, "sync.time", MR_CONFIG_BOOL, mr_config_bool(true)) &&
        mr_config_define(CONFIG, "sync.songs", MR_CONFIG_BOOL, mr_config_bool(true)) &&
        mr_config_define(CONFIG, "sync.enemies", MR_CONFIG_BOOL, mr_config_bool(true)) &&
        mr_config_define(CONFIG, "comfort.draw_distance", MR_CONFIG_FLOAT, mr_config_float(1)) &&
        mr_config_define(CONFIG, "comfort.sprint", MR_CONFIG_BOOL, mr_config_bool(true)) &&
        mr_config_define(CONFIG, "comfort.item_buttons", MR_CONFIG_BOOL, mr_config_bool(true)) &&
        mr_config_define(CONFIG, "camera.enabled", MR_CONFIG_BOOL, mr_config_bool(true)) &&
        mr_config_define(CONFIG, "camera.invert_x", MR_CONFIG_BOOL, mr_config_bool(false)) &&
        mr_config_define(CONFIG, "camera.invert_y", MR_CONFIG_BOOL, mr_config_bool(false)) &&
        mr_config_define(CONFIG, "camera.sensitivity", MR_CONFIG_ENUM, mr_config_int(4)) &&
        mr_config_define_choices(CONFIG, relay_enemy_choices, COUNT(relay_enemy_choices)) &&
        mr_config_define_choices(CONFIG, relay_song_choices, COUNT(relay_song_choices)) &&
        mr_config_define(CONFIG, MR_NICKNAME_KEY, MR_CONFIG_STRING, (mr_config_value){0}) &&
        mr_config_define(CONFIG, MR_SESSION_KEY, MR_CONFIG_INT, mr_config_int(0)) &&
        mr_chat_init(OOT_CHAT, CONFIG) &&
        define_diagnostics()) {
        // The system's name, until the player chooses one in the Hub.
        mr_config_slot *custom;
        mr_config_publish(mr_profile_define_custom(CONFIG, &custom), mr_3ds_system_nickname());
        // The language of the game's Hub, the player's choice.
        mr_language_define(CONFIG, MR_LANGUAGE_ENGLISH);
        // What a remote Hub (on an emulator) is driven through, from the game's Hub.
        mr_remote_init(OOT_REMOTE, CONFIG);
        mr_config_seal(CONFIG);
    }
}

void modrelay_sync_settings(RelaySyncSettings *settings) {
    settings->session = CONFIG->slots[Session].applied.integer > 0 ?
        (uint32_t)CONFIG->slots[Session].applied.integer : 0;
    if (oot_transport->mode == MR_TRANSPORT_NETWORK)
        settings->session = oot_transport->self & 0x7fffffffu;
    settings->time = CONFIG->slots[TimeSync].applied.boolean;
    settings->songs = CONFIG->slots[SongSync].applied.boolean;
    settings->enemies = CONFIG->slots[EnemySync].applied.boolean;
    settings->enemy_mask[0] = settings->enemy_mask[1] = settings->song_mask = 0;
    for (unsigned i = 0; i < COUNT(relay_enemy_choices); ++i) {
        const unsigned bit = relay_enemy_choices[i].bit;
        if (CONFIG->slots[ChoiceStart + i].applied.boolean)
            settings->enemy_mask[bit / 32u] |= 1u << (bit % 32u);
    }
    for (unsigned i = 0; i < COUNT(relay_song_choices); ++i)
        if (CONFIG->slots[SongChoiceStart + i].applied.boolean)
            settings->song_mask |= 1u << relay_song_choices[i].bit;
    settings->nickname = CONFIG->slots[Nickname].applied.text;
    if (oot_transport->mode == MR_TRANSPORT_NETWORK && oot_transport->nickname_slot)
        settings->nickname = oot_transport->nickname_slot->applied.text;
}

bool oot_item_buttons_enabled(void) {
    return mr_config_load(&CONFIG->magic[0]) != MR_CONFIG_MAGIC_0 || CONFIG->slots[ItemButtons].applied.boolean;
}
bool oot_time_sync_enabled(void) {
    return mr_config_load(&CONFIG->magic[0]) == MR_CONFIG_MAGIC_0 &&
           CONFIG->slots[TimeSync].applied.boolean == 1;
}

void modrelay_config_tick(void) {
    if (mr_config_load(&CONFIG->magic[0]) != MR_CONFIG_MAGIC_0) return;
    uint32_t camera = CAMERA->camera_settings;
    for (unsigned i = 0; i < GameCompatible; ++i) {
        mr_config_slot *slot = &CONFIG->slots[i];
        mr_config_value value;
        if (!mr_option_take(slot, &value)) continue;
        switch (i) {
        case NamesEnabled: mr_nameplate_set(NAMES, value.boolean, NAMES->scale_percent); break;
        case NamesScale:
            if (value.number < 0.5f || value.number > 3.0f) continue;
            mr_nameplate_set(NAMES, NAMES->enabled, (unsigned)(value.number * 100.0f + 0.5f));
            break;
        case DrawDistance:
            if (value.number < 1.0f || value.number > 5.0f) continue;
            mr_distance_set(DISTANCE, (unsigned)(value.number * 100.0f + 0.5f));
            break;
        case Sprint: SPRINT->enabled = value.boolean; break;
        case CameraEnabled: case CameraInvertX: case CameraInvertY: {
            uint32_t bit = 1u << (i - CameraEnabled);
            camera = value.boolean ? camera | bit : camera & ~bit;
            continue;
        }
        case CameraSensitivity:
            if (value.integer < 1 || value.integer > 7) continue;
            camera = (camera & ~0x700u) | ((uint32_t)(value.integer - 1) << 8);
            continue;
        }
        mr_config_publish(slot, value);
    }
    CAMERA->camera_settings = camera;
    // The name chosen in the Hub, or the system's.
    mr_3ds_publish_nickname((mr_config_slot *)mr_config_find(CONFIG, MR_SYSTEM_NICKNAME_KEY),
                            (mr_config_slot *)mr_config_find(CONFIG, MR_CUSTOM_NICKNAME_KEY));
    mr_language_update((mr_config_slot *)mr_config_find(CONFIG, MR_HUB_LANGUAGE_KEY));
}

static void diagnostic(unsigned setting, mr_config_value value) {
    mr_config_slot *slot = &CONFIG->slots[setting];
    if (slot->applied.boolean != value.boolean) mr_config_publish(slot, value);
}

void modrelay_diagnostics_publish(void) {
    if (mr_config_load(&CONFIG->magic[0]) != MR_CONFIG_MAGIC_0) return;
    const bool valid = PLAYER->pose_valid != 0;
    diagnostic(PoseValid, mr_config_bool(valid));
    diagnostic(Scene, mr_config_int(PLAYER->scene_valid ? (int32_t)PLAYER->scene_id : -1));
    diagnostic(Child, mr_config_bool(PLAYER->local_skeleton.age == MP_AGE_CHILD));
    diagnostic(Bones, mr_config_int(valid ? PLAYER->local_skeleton.limb_count : 0));
    for (unsigned i = 0; i < 3; ++i) {
        mr_config_value position = {0};
        if (valid) position.boolean = PLAYER->position_bits[i];
        diagnostic(PositionX + i, position);
    }
    diagnostic(ClockGameplay, mr_config_bool(CLOCK->local.gameplay != 0));
    diagnostic(ClockCorrections, mr_config_int(CLOCK->corrections));
    diagnostic(SongsApplied, mr_config_int(SONGS->bus.applied));
    diagnostic(SongsIgnored, mr_config_int(SONGS->bus.ignored));
    diagnostic(CameraActive, mr_config_bool(CAMERA->camera_active != 0));
    diagnostic(CameraResult, mr_config_int(CAMERA->camera_result));
    diagnostic(Heartbeat, mr_config_int(PLAYER->mod_heartbeat));
}

/* Runs after Free Cam applies its native shortcut keys on the game thread. */
void modrelay_camera_publish(void) {
    if (mr_config_load(&CONFIG->magic[0]) != MR_CONFIG_MAGIC_0) return;
    uint32_t camera = CAMERA->camera_settings;
    for (unsigned i = CameraEnabled; i <= CameraSensitivity; ++i) {
        mr_config_slot *slot = &CONFIG->slots[i];
        int32_t value = i == CameraSensitivity ? (int32_t)((camera >> 8) & 7u) + 1 :
                                                 (int32_t)((camera >> (i - CameraEnabled)) & 1u);
        if (slot->applied.integer != value)
            mr_config_publish(slot, mr_config_int(value));
    }
}
