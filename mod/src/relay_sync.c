#define MODRELAY_FREESTANDING_C
#include <modrelay/words.h>
#include "connection.h"
#include "game_data/enemy_sync.h"
#include "game_data/horse.h"
#include "game_data/nameplates.h"
#include "game_data/relay_sync.h"
#include "game_data/song_sync.h"
#include "game_data/time_sync.h"

#define MAIN ((volatile SharedMemoryBus *)MP_GUEST_ADDRESS)
#define HORSE ((HorseSyncBus *)MP_HORSE_ADDRESS)
#define TIME ((TimeSyncBus *)MP_TIME_ADDRESS)
#define ENEMIES ((EnemySyncBus *)MP_ENEMY_ADDRESS)
#define SONGS ((volatile SongSyncBus *)MP_SONG_ADDRESS)

typedef struct {
    char text[MR_CONFIG_TEXT_SIZE];
} NicknamePacket;

typedef struct {
    uint32_t sequence;
    uint32_t recipients[MR_BUS_PEERS];
    SongEvent event;
} SongPacket;

typedef struct {
    uint32_t session, through;
} SongAck;

typedef struct {
    uint32_t session, latest, count;
    SongAck acknowledgements[MR_BUS_PEERS];
    SongPacket packets[MP_SONG_CAPACITY];
} SongHistory;

#define NAME_CHANNEL OOT_NAME_LANE
#define HORSE_CHANNEL OOT_HORSE_LANE
#define TIME_CHANNEL OOT_TIME_LANE
#define ENEMY_CHANNEL OOT_ENEMY_LANE
#define SONG_CHANNEL OOT_SONG_LANE
#define STATE ((RelayState *)OOT_RELAY_STATE_ADDRESS)
#define FRESH_TICKS 30u
#define TIME_INTERVAL 6u
#define ENEMY_INTERVAL 5u
#define PROFILE_INTERVAL 15u

// Each lane ends before the next one: the relay state overlapped the song
// lane once and wiped its header, so no Hub found the game.
_Static_assert(OOT_NAME_LANE_ADDRESS + MR_BUS_BYTES(sizeof(NicknamePacket)) <= OOT_HORSE_LANE_ADDRESS, "Name lane reserve");
_Static_assert(OOT_HORSE_LANE_ADDRESS + MR_BUS_BYTES(sizeof(PoseChannel)) <= OOT_TIME_LANE_ADDRESS, "Horse lane reserve");
_Static_assert(OOT_TIME_LANE_ADDRESS + MR_BUS_BYTES(sizeof(TimeSnapshot)) <= OOT_ENEMY_LANE_ADDRESS, "Time lane reserve");
_Static_assert(OOT_ENEMY_LANE_ADDRESS + MR_BUS_BYTES(sizeof(EnemySnapshot)) <= OOT_SONG_LANE_ADDRESS, "Enemy lane reserve");
_Static_assert(OOT_SONG_LANE_ADDRESS + MR_BUS_BYTES(sizeof(SongHistory)) <= OOT_RELAY_STATE_ADDRESS, "Song lane reserve");

typedef struct {
    uint32_t peer, sequence[RelaySongs+1u];
    uint32_t horse_heartbeat, enemy_heartbeat;
    uint32_t song_session, song_latest, song_ack;
    TimeSnapshot time;
    NicknamePacket name;
} RelayPeer;

typedef struct {
    RelayPeer peers[MR_BUS_PEERS];
    RelaySyncSettings settings;
    uint32_t session, mode, horse_sequence;
    uint32_t published_profile, published_time, published_enemies, published_songs;
    uint32_t song_enabled, song_dirty;
    uint32_t song_selection, time_announced, enemy_announced;
    uint32_t enemies_enabled, enemy_mask[2];
    SongHistory history;
    union {
        NicknamePacket name;
        PoseChannel horse;
        TimeSnapshot time;
        EnemySnapshot enemies;
        SongHistory songs;
    } packet;
} RelayState;
_Static_assert(OOT_RELAY_STATE_ADDRESS + sizeof(RelayState) <= OOT_RELAY_STATE_END, "Relay scratch reserve");

static void publish_snapshot(void *dest, const void *source, unsigned bytes) {
    uint32_t *sequence = dest;
    const uint32_t next = mr_bus_next(*sequence);
    mr_config_store(sequence, next - 1u);
    mr_config_fence();
    mr_copy_words(sequence + 1, (const uint32_t *)source + 1, bytes - sizeof(*sequence));
    mr_config_store(sequence, next);
}

void relay_name_update(unsigned slot, uint32_t peer, uint32_t epoch, const char *nickname) {
    mr_nameplate_bus *names = (mr_nameplate_bus *)MP_NAMES_ADDRESS;
    mr_nameplate_frame *frame = &names->players[slot];
    if (!epoch || !*nickname) peer = 0;
    if (!peer && !frame->peer_lo) return;
    if (peer && frame->peer_lo == peer && frame->source_epoch == epoch) {
        unsigned i = 0;
        while (i < MR_CONFIG_TEXT_SIZE - 1u && frame->name[i] == nickname[i] && nickname[i]) ++i;
        if (frame->name[i] == nickname[i]) return;
    }
    const uint32_t next = mr_bus_next(frame->seq);
    mr_config_store(&frame->seq, next - 1u);
    mr_config_fence();
    frame->peer_lo = peer;
    frame->peer_hi = 0;
    frame->source_epoch = epoch;
    frame->width = frame->vertex_count = frame->index_count = 0;
    unsigned i = 0;
    while (peer && i < MR_CONFIG_TEXT_SIZE - 1u && nickname[i]) {
        frame->name[i] = nickname[i];
        ++i;
    }
    frame->name[i] = 0;
    if (peer) mr_nameplate_mesh(frame->name, frame);
    mr_config_store(&frame->seq, next);
}

void relay_sync_init(void) {
    static const char id[] = "zelda-oot-3ds";
    mr_zero_words(STATE, sizeof(*STATE));
    mr_bus_init_channel(NAME_CHANNEL, MR_BUS_BYTES(sizeof(NicknamePacket)), id,
                        OOT_RELAY_PROTOCOL, sizeof(NicknamePacket), RelayName, 0);
    mr_bus_init_channel(HORSE_CHANNEL, MR_BUS_BYTES(sizeof(PoseChannel)), id,
                        OOT_RELAY_PROTOCOL, sizeof(PoseChannel), RelayHorse, 0);
    mr_bus_init_channel(TIME_CHANNEL, MR_BUS_BYTES(sizeof(TimeSnapshot)), id,
                        OOT_RELAY_PROTOCOL, sizeof(TimeSnapshot), RelayTime, 0);
    mr_bus_init_channel(ENEMY_CHANNEL, MR_BUS_BYTES(sizeof(EnemySnapshot)), id,
                        OOT_RELAY_PROTOCOL, sizeof(EnemySnapshot), RelayEnemies, 0);
    mr_bus_init_channel(SONG_CHANNEL, MR_BUS_BYTES(sizeof(SongHistory)), id,
                        OOT_RELAY_PROTOCOL, sizeof(SongHistory), RelaySongs, 0);
}

static void clear_peer(unsigned slot, uint32_t peer) {
    RelayPeer *state = &STATE->peers[slot];
    /* Keep mailbox cursors across slot reuse. Old frames cannot belong to a
     * new owner and re-reading a cleared mailbox can delay its first frame. */
    state->peer = peer;
    state->time.enabled = 0;
    state->song_session = state->song_latest = state->song_ack = 0;
    STATE->history.acknowledgements[slot] = (SongAck){0, 0};
    state->name.text[0] = 0;
    HORSE->enabled[slot] = 0;
    ENEMIES->remote[slot].seq = 0;
    relay_name_update(slot, 0, 0, "");
}

static bool read_packet(mr_memory_bus *channel, unsigned lane, unsigned slot,
                        void *dest, uint32_t capacity) {
    RelayPeer *peer = &STATE->peers[slot];
    mr_message message;
    if (mr_transport_receive(oot_transport, channel, slot, peer->sequence[lane], &message, dest, capacity) != MR_TRANSFER_OK)
        return false;
    if (message.peer && message.peer != peer->peer) return false;
    peer->sequence[lane] = message.sequence;
    return peer->peer && message.peer && message.size == capacity && message.kind == 1;
}

static bool song_history_valid(const SongHistory *history) {
    if (!history->session || history->session > INT32_MAX ||
        history->count > MP_SONG_CAPACITY || history->latest < history->count) return false;
    for (unsigned i = 0; i < history->count; ++i) {
        const uint32_t sequence = history->latest - i;
        const SongPacket *packet = &history->packets[(sequence - 1u) % MP_SONG_CAPACITY];
        if (packet->sequence != sequence || !mp_song_valid(&packet->event)) return false;
    }
    return true;
}

/* History entries carry the recipients' Link sessions as observed when the
 * event was emitted. A late joiner never replays the room's previous songs. */
static bool accept_songs(unsigned slot, const SongHistory *history) {
    if (!song_history_valid(history)) return true;
    RelayPeer *peer = &STATE->peers[slot];
    if (peer->song_session != history->session) {
        peer->song_session = history->session;
        peer->song_latest = peer->song_ack = 0;
    }
    for (unsigned i = 0; i < MR_BUS_PEERS; ++i) {
        const SongAck *ack = &history->acknowledgements[i];
        if (ack->session == STATE->session && ack->through > peer->song_ack &&
            ack->through <= STATE->history.latest)
            peer->song_ack = ack->through;
    }
    const uint32_t first = history->latest - history->count + 1u;
    if (peer->song_latest < first - 1u) peer->song_latest = first - 1u;
    while (peer->song_latest < history->latest) {
        const uint32_t sequence = peer->song_latest + 1u;
        const SongPacket *packet = &history->packets[(sequence - 1u) % MP_SONG_CAPACITY];
        bool target = false;
        for (unsigned i = 0; i < MR_BUS_PEERS; ++i)
            target |= packet->recipients[i] == STATE->session;
        if (target && SONGS->bus.enabled && mp_song_selected(SONGS->selection, packet->event.song)) {
            const uint32_t write = SONGS->bus.incoming_write;
            if (write - SONGS->bus.incoming_read >= MP_SONG_CAPACITY) break;
            volatile ReceivedSongEvent *out = &SONGS->bus.incoming[write % MP_SONG_CAPACITY];
            out->peer_lo = peer->peer;
            out->peer_hi = peer->song_session;
            out->sequence = sequence;
            mr_copy_words((void *)&out->event, &packet->event, sizeof(packet->event));
            mr_config_fence();
            SONGS->bus.incoming_write = write + 1u;
        }
        peer->song_latest = sequence;
    }
    SongAck *ack = &STATE->history.acknowledgements[slot];
    if (ack->session != peer->song_session || ack->through != peer->song_latest) {
        *ack = (SongAck){peer->song_session, peer->song_latest};
        STATE->song_dirty = 1;
    }
    return peer->song_latest >= history->latest;
}

static void update_controls(void) {
    const RelaySyncSettings *settings = &STATE->settings;
    const uint32_t session = settings->session;
    if (session != STATE->session || STATE->mode != oot_transport->mode) {
        STATE->session = session;
        STATE->mode = oot_transport->mode;
        STATE->horse_sequence = 0;
        STATE->published_profile = STATE->published_time = STATE->published_enemies = 0;
        STATE->song_dirty = 1;
        mr_zero_words(&STATE->history, sizeof(STATE->history));
        STATE->history.session = session;
        SONGS->bus.incoming_read = SONGS->bus.incoming_write;
        SONGS->bus.outgoing_read = SONGS->bus.outgoing_write;
        SONGS->bus.origin_lo = session;
        SONGS->bus.origin_hi = 0;
        for (unsigned i = 0; i < MR_BUS_PEERS; ++i) {
            clear_peer(i, 0);
            mr_zero_words(STATE->peers[i].sequence, sizeof(STATE->peers[i].sequence));
        }
    }
    TIME->enabled = session && settings->time;
    TIME->session = session;
    ENEMIES->enabled = session && settings->enemies;
    ENEMIES->session = session;
    ENEMIES->selection[0] = settings->enemy_mask[0];
    ENEMIES->selection[1] = settings->enemy_mask[1];
    if (STATE->enemies_enabled != ENEMIES->enabled ||
        STATE->enemy_mask[0] != ENEMIES->selection[0] ||
        STATE->enemy_mask[1] != ENEMIES->selection[1]) {
        STATE->enemies_enabled = ENEMIES->enabled;
        STATE->enemy_mask[0] = ENEMIES->selection[0];
        STATE->enemy_mask[1] = ENEMIES->selection[1];
        STATE->published_enemies = 0;
    }
    SONGS->selection = settings->song_mask;
    SONGS->bus.enabled = session && settings->songs;
    if (STATE->song_enabled != SONGS->bus.enabled) {
        STATE->song_enabled = SONGS->bus.enabled;
        STATE->song_dirty = 1;
        /* Keep the sequence monotonic when the option is toggled. */
        STATE->history.count = 0;
        mr_zero_words(STATE->history.packets, sizeof(STATE->history.packets));
        SONGS->bus.outgoing_read = SONGS->bus.outgoing_write;
    }
    if (STATE->song_selection != settings->song_mask) {
        STATE->song_selection = settings->song_mask;
        for (unsigned i = 0; i < STATE->history.count; ++i) {
            const unsigned sequence = STATE->history.latest - i;
            if (!mp_song_selected(settings->song_mask,
                STATE->history.packets[(sequence - 1u) % MP_SONG_CAPACITY].event.song)) {
                for (unsigned j = i; j < STATE->history.count; ++j)
                    mr_zero_words(&STATE->history.packets[(STATE->history.latest - j - 1u) % MP_SONG_CAPACITY],
                                  sizeof(STATE->history.packets[0]));
                STATE->history.count = i;
                STATE->song_dirty = 1;
                break;
            }
        }
    }
}

void relay_sync_receive(void) {
    modrelay_sync_settings(&STATE->settings);
    update_controls();
    if (!STATE->session) return;
    const uint32_t heartbeat = MAIN->mod_heartbeat;
    const uint32_t local_time = *(volatile uint16_t *)0x00587964u;
    const TimeSnapshot *best = 0;
    uint32_t distance = 0;
    for (unsigned slot = 0; slot < MR_BUS_PEERS; ++slot) {
        RelayPeer *peer = &STATE->peers[slot];
        uint32_t owner = relay_pose_peer(slot);
        if (owner != peer->peer) clear_peer(slot, owner);
        if (!owner) continue;
        if (read_packet(NAME_CHANNEL, RelayName, slot, &STATE->packet.name, sizeof(NicknamePacket))) {
            STATE->packet.name.text[MR_CONFIG_TEXT_SIZE-1u] = 0;
            mr_copy_words(&peer->name, &STATE->packet.name, sizeof(NicknamePacket));
        }
        relay_name_update(slot, owner, relay_pose_epoch(slot), peer->name.text);

        PoseChannel *horse = &STATE->packet.horse;
        if (read_packet(HORSE_CHANNEL, RelayHorse, slot, horse, sizeof(*horse))) {
            HORSE->enabled[slot] = horse->valid == 1 && horse->limb_count == 25 && mp_horse_valid(horse);
            if (HORSE->enabled[slot]) {
                peer->horse_heartbeat = heartbeat;
                horse->heartbeat = heartbeat;
                horse->reserved = 1;
                publish_snapshot(&HORSE->remote[slot], horse, sizeof(*horse));
            }
        }
        if (heartbeat - peer->horse_heartbeat > FRESH_TICKS) HORSE->enabled[slot] = 0;

        TimeSnapshot *time = &STATE->packet.time;
        if (!TIME->enabled) peer->time.enabled = 0;
        if (read_packet(TIME_CHANNEL, RelayTime, slot, time, sizeof(*time)) && TIME->enabled && mp_time_valid(time)) {
            mr_copy_words(&peer->time, time, sizeof(*time));
            peer->time.heartbeat = heartbeat;
        }
        if (TIME->enabled && peer->time.enabled && peer->time.gameplay &&
            heartbeat - peer->time.heartbeat <= FRESH_TICKS) {
            const uint32_t forward = mp_time_forward(local_time, peer->time.time);
            if (forward > distance) {
                best = &peer->time;
                distance = forward;
            }
        }

        EnemySnapshot *enemy = &STATE->packet.enemies;
        if (read_packet(ENEMY_CHANNEL, RelayEnemies, slot, enemy, sizeof(*enemy))) {
            if (ENEMIES->enabled && enemy->enabled && mp_enemies_valid(enemy)) {
                peer->enemy_heartbeat = heartbeat;
                enemy->heartbeat = heartbeat;
                publish_snapshot(&ENEMIES->remote[slot], enemy, sizeof(*enemy));
            } else {
                ENEMIES->remote[slot].seq = 0;
            }
        }
        if (heartbeat - peer->enemy_heartbeat > FRESH_TICKS) ENEMIES->remote[slot].seq = 0;

        const uint32_t previous = peer->sequence[RelaySongs];
        if (read_packet(SONG_CHANNEL, RelaySongs, slot, &STATE->packet.songs, sizeof(SongHistory)) &&
            !accept_songs(slot, &STATE->packet.songs))
            peer->sequence[RelaySongs] = previous;
    }
    if (best) publish_snapshot(&TIME->remote, best, sizeof(*best));
    else TIME->remote.seq = 0;
}

static bool song_pending(const SongPacket *packet) {
    for (unsigned i = 0; i < MR_BUS_PEERS; ++i) {
        const RelayPeer *peer = &STATE->peers[i];
        if (!peer->peer || !peer->song_session || peer->song_ack >= packet->sequence) continue;
        for (unsigned target = 0; target < MR_BUS_PEERS; ++target)
            if (packet->recipients[target] == peer->song_session) return true;
    }
    return false;
}

static void collect_songs(void) {
    SongHistory *history = &STATE->history;
    uint32_t read = SONGS->bus.outgoing_read;
    const uint32_t write = SONGS->bus.outgoing_write;
    if (write - read > MP_SONG_CAPACITY) read = write;
    while (read != write) {
        SongEvent event;
        mr_copy_words(&event, (const void *)&SONGS->bus.outgoing[read % MP_SONG_CAPACITY],
                   sizeof(event));
        if (!SONGS->bus.enabled || !mp_song_valid(&event) ||
            !mp_song_selected(SONGS->selection, event.song) || history->latest == UINT32_MAX) {
            ++read;
            continue;
        }
        SongPacket *packet = &history->packets[history->latest % MP_SONG_CAPACITY];
        if (history->count == MP_SONG_CAPACITY && song_pending(packet)) break;
        ++read;
        packet->sequence = ++history->latest;
        for (unsigned i = 0; i < MR_BUS_PEERS; ++i)
            packet->recipients[i] = STATE->peers[i].song_session;
        mr_copy_words(&packet->event, &event, sizeof(event));
        if (history->count < MP_SONG_CAPACITY) ++history->count;
        STATE->song_dirty = 1;
    }
    SONGS->bus.outgoing_read = read;
}

static bool send_due(uint32_t *last, uint32_t now, uint32_t interval) {
    if (*last && now - *last < interval) return false;
    *last = now;
    return true;
}

void relay_sync_publish(void) {
    if (!STATE->session) return;
    /* Store heartbeat+1 so zero remains the unpublished sentinel. */
    const uint32_t now = MAIN->mod_heartbeat + 1u;
    if (send_due(&STATE->published_profile, now, PROFILE_INTERVAL)) {
        NicknamePacket name;
        const char *source = STATE->settings.nickname;
        unsigned i = 0;
        while (i + 1u < sizeof(name.text) && source[i]) {
            name.text[i] = source[i];
            ++i;
        }
        while (i < sizeof(name.text)) name.text[i++] = 0;
        mr_transport_send(oot_transport, NAME_CHANNEL, 1, &name, sizeof(name));
    }
    const PoseChannel *horse = &HORSE->local;
    if (horse->seq != STATE->horse_sequence) {
        STATE->horse_sequence = horse->seq;
        if (horse->valid == 1 && mp_horse_valid(horse)) {
            mr_transport_send(oot_transport, HORSE_CHANNEL, 1, horse, sizeof(*horse));
        } else {
            mr_zero_words(&STATE->packet.horse, sizeof(*horse));
            mr_transport_send(oot_transport, HORSE_CHANNEL, 1, &STATE->packet.horse, sizeof(*horse));
        }
    }
    if ((STATE->settings.time || STATE->time_announced) && send_due(&STATE->published_time, now, TIME_INTERVAL)) {
        const TimeSnapshot *out = (const TimeSnapshot *)&TIME->local;
        if (!STATE->settings.time) {
            mr_zero_words(&STATE->packet.time, sizeof(STATE->packet.time));
            out = &STATE->packet.time;
        }
        if (mr_transport_send(oot_transport, TIME_CHANNEL, 1, out, sizeof(*out)) == MR_TRANSFER_OK)
            STATE->time_announced = STATE->settings.time != 0;
    }
    if ((STATE->settings.enemies || STATE->enemy_announced) && send_due(&STATE->published_enemies, now, ENEMY_INTERVAL)) {
        const EnemySnapshot *out = (const EnemySnapshot *)&ENEMIES->local;
        if (!STATE->settings.enemies) {
            mr_zero_words(&STATE->packet.enemies, sizeof(STATE->packet.enemies));
            out = &STATE->packet.enemies;
        }
        if (mr_transport_send(oot_transport, ENEMY_CHANNEL, 1, out, sizeof(*out)) == MR_TRANSFER_OK)
            STATE->enemy_announced = STATE->settings.enemies != 0;
    }
    collect_songs();
    if (STATE->song_dirty || send_due(&STATE->published_songs, now, PROFILE_INTERVAL)) {
        STATE->song_dirty = 0;
        STATE->published_songs = now;
        mr_transport_send(oot_transport, SONG_CHANNEL, 1, &STATE->history, sizeof(STATE->history));
    }
}
