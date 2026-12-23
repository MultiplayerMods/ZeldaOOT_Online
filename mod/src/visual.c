/* Citra EUR rendering-only clone. No actor registration, player initialization,
 * controls, animation updater, physics, collision, or gameplay callbacks. */
#include "visual.h"
#include "nameplates.h"
#include "horse.h"
#include <modrelay/words.h>
#include <modrelay/config.h>
#include "game_data/party.h"
#include "game_data/pose_snapshot.h"
#include "game_data/relay_config_address.h"
#include "game_data/relay_sync.h"
#include "game_data/horse.h"
#include "pose_smoothing.h"
#define MODRELAY_FREESTANDING_C
#include "connection.h"
#define MAIN_BUS ((volatile SharedMemoryBus *)MP_GUEST_ADDRESS)
#define PARTY ((volatile PartySyncBus *)MP_PARTY_ADDRESS)
#define BUS visual_bus(slot)
#define U32(a) (*(uint32_t *)(uintptr_t)(a))
#define U8(a) (*(uint8_t *)(uintptr_t)(a))
#define RELAY_MESSAGES_ADDRESS 0x00622000u
#define RELAY_MESSAGES OOT_POSE_LANE
#define RELAY_CODE __attribute__((section(".modrelay"),noinline))
_Static_assert(RELAY_CONFIG_ADDRESS + sizeof(mr_config_bus) <= RELAY_MESSAGES_ADDRESS,
               "Configuration and message buses overlap");
_Static_assert(RELAY_MESSAGES_ADDRESS + MR_BUS_BUFFERED_BYTES(sizeof(PoseChannel)) <= MP_HORSE_ADDRESS,
               "Message bus overlaps horse state");
typedef struct {
    uint32_t active, context, player, scene, room, age;
    uint32_t actor[0x1a4/4];
    uint32_t skel[0x84/4];
    uint32_t joints[0x800/4];
    uint32_t morph[0x800/4];
    PoseChannel incoming;
    uint32_t epoch, observed_scene, observed_age, min_remote_seq, last_remote_heartbeat;
    uint32_t applied_mesh_count, applied_mesh_visible[4];
    uint32_t tunic_animation[0x98/4]; /* private MaterialAnimationPlayer */
    uint32_t relay_seq, relay_peer, relay_mode;
} VisualState;
static VisualState *visual_state(unsigned slot) { return (VisualState *)(0x00604000u+slot*0x6000u); }
static PosePlayback *visual_smooth(unsigned slot) { return (PosePlayback *)(0x00606000u+slot*0x6000u); }
static volatile SharedMemoryBus *visual_bus(unsigned slot) { return slot?&PARTY->extra[slot-1u]:MAIN_BUS; }
#define STATE visual_state(slot)
_Static_assert(sizeof(VisualState)<=0x2000,"Visual state exceeds per-player reserve");
/* Each remote owns its model, materials and interpolation state. */
#define SMOOTH visual_smooth(slot)
_Static_assert(sizeof(PosePlayback)<=0x3000,"Smoothing state exceeds per-player reserve");
static int read_remote(unsigned slot) {
    if(mp_read_pose_snapshot(&BUS->remote_skeleton,&STATE->incoming,mr_config_fence)) {
        STATE->last_remote_heartbeat=STATE->incoming.heartbeat;
        return 1;
    }
    return 0;
}
static RELAY_CODE bool read_relay_pose(unsigned slot, mr_message *frame, PoseChannel *candidate) {
    const uint32_t previous=STATE->relay_seq;
    if (mr_transport_receive(oot_transport,RELAY_MESSAGES,slot,previous,frame,candidate,sizeof(*candidate)) != MR_TRANSFER_OK)
        return false;
    if (oot_transport->mode == MR_TRANSPORT_NETWORK) return true;
    // Departure, invalid poses and peer changes are applied immediately.
    if (!previous || frame->size!=sizeof(*candidate) || !candidate->valid ||
        frame->peer!=STATE->relay_peer)
        return true;
    if (frame->sequence<previous) return true;
    const uint32_t waiting=(frame->sequence-previous)/2u;
    if (waiting<=1u) return true;

    // Keep up to two frames of playout delay. Skip old poses after longer stalls.
    const uint32_t wanted=waiting>3u ? frame->sequence-4u : mr_bus_next(previous);
    const mr_mailbox *entry=(const mr_mailbox *)((const uint8_t *)RELAY_MESSAGES+
        mr_bus_history_offset(sizeof(*candidate),slot,wanted));
    if (mr_config_load(&entry->sequence)!=wanted) return true;
    const mr_message saved={wanted,entry->size,entry->peer,entry->kind};
    if (saved.peer!=frame->peer || saved.size!=sizeof(*candidate) || saved.kind!=frame->kind)
        return true;
    PoseChannel queued;
    mr_copy_words(&queued,entry+1,sizeof(queued));
    mr_config_fence();
    if (mr_config_load(&entry->sequence)!=wanted || !queued.valid ||
        queued.scene!=candidate->scene || queued.source_epoch!=candidate->source_epoch)
        return true;
    *frame=saved;
    mr_copy_words(candidate,&queued,sizeof(queued));
    return true;
}
static RELAY_CODE void receive_relay_pose(unsigned slot) {
    if (STATE->relay_mode != oot_transport->mode) {
        STATE->relay_mode = oot_transport->mode;
        STATE->relay_seq = 0;
        STATE->relay_peer = 0;
        BUS->remote_enabled = 0;
        SMOOTH->clock.initialized = 0;
    }
    mr_message frame;
    PoseChannel candidate;
    if (read_relay_pose(slot,&frame,&candidate)) {
        STATE->relay_seq=frame.sequence;
        const bool loopback=frame.kind==MR_BUS_KIND_LIMIT;
        // The slot's other lanes follow its pose owner.
        const bool accepted=frame.size!=0;
        if (!accepted || STATE->relay_peer!=frame.peer) {
            STATE->relay_peer=accepted?frame.peer:0;
            BUS->remote_enabled=0;
            SMOOTH->clock.initialized=0;
        }
        if (!accepted || frame.size!=sizeof(candidate) || (!loopback && frame.kind!=1) || !frame.peer)
            return;
        if (candidate.valid==1 &&
            mp_validate_skeleton(&candidate,candidate.age,candidate.limb_count)==MP_ARMATURE_APPLIED) {
            if (loopback) {
                // Offset world-space transforms only; joint matrices are local.
                candidate.position_bits[0]=mr_bits(mr_float(candidate.position_bits[0])+50.0f);
                candidate.render_matrix[3]=mr_bits(mr_float(candidate.render_matrix[3])+50.0f);
                candidate.root_matrix[3]=mr_bits(mr_float(candidate.root_matrix[3])+50.0f);
            }
            volatile PoseChannel *out=&BUS->remote_skeleton;
            const uint32_t seq=mr_bus_next(out->seq);
            out->seq=seq-1;
            mr_config_fence();
            mr_copy_words((void *)((uintptr_t)out+4),(const uint8_t *)&candidate+4,sizeof(candidate)-4);
            out->heartbeat=MAIN_BUS->mod_heartbeat;
            mr_config_fence();
            out->seq=seq;
            BUS->remote_enabled=1;
        } else if (!candidate.valid) {
            BUS->remote_enabled=0;
        }
    }
}
static RELAY_CODE void relay_initialize(void) {
    mr_bus_init_channel(RELAY_MESSAGES, MR_BUS_BUFFERED_BYTES(sizeof(PoseChannel)), "zelda-oot-3ds",
                        OOT_RELAY_PROTOCOL, sizeof(PoseChannel), 0, OOT_RELAY_LANES);
}
RELAY_CODE uint32_t relay_pose_peer(unsigned slot) { return STATE->relay_peer; }
RELAY_CODE uint32_t relay_pose_epoch(unsigned slot) { return BUS->remote_skeleton.source_epoch; }
static RELAY_CODE void relay_publish(const volatile PoseChannel *pose) {
    mr_transport_send(oot_transport,RELAY_MESSAGES,1,(const void *)pose,sizeof(*pose));
}
static int remote_present(unsigned slot) {
    return BUS->remote_enabled && STATE->context &&
        (int32_t)(STATE->incoming.seq-STATE->min_remote_seq)>0 &&
        mp_remote_present(&STATE->incoming,*(uint16_t *)(STATE->context+0x104),BUS->mod_heartbeat);
}
typedef void (*InitSkel)(void *,void *,void *,void *,void *,uint32_t,uint32_t,void *,void *);
typedef void (*DrawSkel)(void *,void *,void *,void *,void *,uint32_t);
static void remove_model(unsigned slot) {
    nameplates_remove(slot);
    VisualState *state=STATE;
    SMOOTH->clock.initialized=0;
    if(state->active) {
        state->active=0;
        /* MaterialAnimationPlayer owns its channel objects, not its resource.
         * Release them before destroying the clone's material storage. */
        uint32_t *animation=state->tunic_animation;
        for(uint32_t i=0;i<animation[0x94/4];i++) {
            uint32_t channel=animation[5+i];
            if(channel) ((void (*)(uint32_t))U32(U32(channel)+4))(channel);
        }
        for(uint32_t i=0;i<0x98/4;i++) animation[i]=0;
        ((void (*)(void *))0x00350be0)(state->skel);
    }
}
void visual_init(void) {
    relay_initialize();
    nameplates_init();
    mr_zero_words((void *)PARTY,sizeof(*PARTY));
    for(unsigned slot=0;slot<MR_BUS_PEERS;slot++) {
        SMOOTH->clock.initialized=0;
        mr_zero_words(STATE,sizeof(VisualState));
    }
}
void visual_player_destroy(uint32_t player) {
    horse_player_destroyed(player);
    for(unsigned slot=0;slot<MR_BUS_PEERS;slot++) {
        if(STATE->player==player)remove_model(slot);
        STATE->player=0;STATE->context=0;
    }
}
static void observe_slot(unsigned slot,uint32_t context,uint32_t player) {
    VisualState *state=STATE;
    uint32_t scene=context?*(uint16_t *)(context+0x104):0xffff;
    uint32_t age=U32(0x0058795c);
    if(state->context!=context || state->player!=player || state->observed_scene!=scene ||
       state->observed_age!=age) {
        ++state->epoch;
        /* Also exclude a packet whose write already began before this transition. */
        state->min_remote_seq=(BUS->remote_skeleton.seq+1u)&~1u;
        state->observed_scene=scene; state->observed_age=age;
    }
    if(state->active && (state->context!=context || state->scene!=scene || state->player!=player ||
       state->age!=U32(0x0058795c) || (player && state->room!=U8(player+3))))
        remove_model(slot);
    state->context=context; state->player=player;
    if(!slot && !player) {
        const bool was_valid=BUS->local_skeleton.valid!=0;
        uint32_t seq=BUS->local_skeleton.seq&~1u;
        BUS->local_skeleton.seq=seq+1; mr_config_fence();
        BUS->local_skeleton.valid=0;
        mr_config_fence(); BUS->local_skeleton.seq=seq+2;
        if (was_valid)
            relay_publish(&BUS->local_skeleton);
    }
    /* Despawn on game updates even when the real Link is not being drawn. */
    if(!BUS->remote_enabled || !player) remove_model(slot);
    else if(read_remote(slot)) {
        if(!remote_present(slot) || (state->active &&
           (state->incoming.age!=state->age || BUS->remote_epoch!=state->incoming.source_epoch)))
            remove_model(slot);
    } else if(BUS->mod_heartbeat-state->last_remote_heartbeat>30u) {
        remove_model(slot);
    }
}
void visual_observe(uint32_t context,uint32_t player) {
    for(unsigned slot=0;slot<MR_BUS_PEERS;slot++) {
        if(slot)BUS->mod_heartbeat=MAIN_BUS->mod_heartbeat;
        receive_relay_pose(slot);
        observe_slot(slot,context,player);
    }
}
static void create_model(unsigned slot,uint32_t player, const void *matrix) {
    VisualState *state=STATE;
    uint32_t source_skel=player+0x254;
    uint32_t source_model=U32(source_skel+0x28);
    uint32_t joint_count=U8(source_skel+0x74);
    if(!source_model || !U32(player+0x24dc) || !U32(player+0x24e0) ||
       !U32(source_skel+0x78) || joint_count==0 || joint_count>32)
        return;
    remove_model(slot);
    // A private actor-shaped draw argument only: never inserted into any list.
    mr_copy_words(state->actor,(void *)player,0x1a4);
    state->actor[0x124/4]=0; state->actor[0x128/4]=0;
    for(uint32_t offset=0x12c;offset<=0x144;offset+=4) state->actor[offset/4]=0;
    for(uint32_t i=0;i<0x84/4;i++) state->skel[i]=0;
    mr_copy_words(state->joints,(void *)U32(source_skel+0x78),joint_count*0x34);
    mr_copy_words(state->morph,state->joints,joint_count*0x34);
    ((InitSkel)0x003413ec)(state->skel,(void *)U32(player+0x24e0),(void *)state->context,
        (void *)U32(player+0x24dc),(void *)U32(player+0x178),0,9,state->joints,state->morph);
    uint32_t model=state->skel[0x28/4];
    if(!model || model==source_model) return;
    // InitLink may schedule an animation load. Restore the frozen pose after it.
    mr_copy_words(state->joints,(void *)U32(source_skel+0x78),joint_count*0x34);
    mr_copy_words(&state->actor[0x148/4],matrix,0x30);
    // Match visible body/equipment groups, without invoking Player_Draw callbacks.
    int count=((int (*)(uint32_t))0x002bb71c)(source_model);
    if(count<0 || count>128) count=0;
    for(int i=0;i<count;i++) {
        int visible=((int (*)(uint32_t,int))0x004c6880)(source_model,i);
        ((void (*)(uint32_t,int))(visible?0x0037266c:0x0036932c))(model,i);
    }
    /* Player+0x2704 is the adult tunic animation controller. Model+0x0c
     * is an SRT transform, not a material controller. Target only our private
     * model's material instance (+0x10); share the immutable animation asset. */
    if(U32(0x0058795c)==MP_AGE_ADULT && U32(model+0x10) && U32(player+0x2708)) {
        state->tunic_animation[0]=U32(model+0x10);
        ((void (*)(void *,uint32_t))0x00372d94)(state->tunic_animation,U32(player+0x2708));
    }
    state->scene=*(uint16_t *)(state->context+0x104);
    state->room=U8(player+3);
    state->age=U32(0x0058795c);
    state->active=1;
    state->applied_mesh_count=0;
    BUS->model_limb_count=joint_count;
    BUS->remote_epoch=state->incoming.source_epoch;
}
static void capture_skeleton(uint32_t player,const void *matrix) {
    const unsigned slot=0;
    volatile PoseChannel *out=&BUS->local_skeleton;
    uint32_t seq=out->seq&~1u;
    out->seq=seq+1; mr_config_fence(); out->valid=0;
    out->root_valid=0;
    out->limb_count=0;
    out->mesh_count=0;
    uint32_t count=U8(player+0x2c8),table=U32(player+0x2cc),age=U32(0x0058795c);
    uint32_t model=U32(player+0x27c),control=model?U32(model+0x14):0;
    uint32_t meshes=control?U32(control+0x68):0,visible=control?U32(control+0x6c):0;
    if(table && count && count<=MP_MAX_LIMBS && age<=MP_AGE_CHILD &&
       visible && meshes && meshes<=MP_MAX_MESHES) {
        out->age=age; out->limb_count=count;
        out->scene=*(uint16_t *)(STATE->context+0x104);
        out->heartbeat=BUS->mod_heartbeat; out->format=MP_POSE_FORMAT;
        out->source_seq=seq+2; out->source_epoch=STATE->epoch;
        out->reserved=mp_tunic_tag(age,U8(player+0x1a4));
        const uint32_t *source=(const uint32_t *)table;
        volatile uint32_t *dest=&out->limbs[0][0];
        for(uint32_t i=0;i<count*MP_LIMB_WORDS;i++) dest[i]=source[i];
        for(uint32_t i=0;i<12;i++) out->render_matrix[i]=((const uint32_t *)matrix)[i];
        for(uint32_t i=0;i<3;i++) out->position_bits[i]=U32(player+0x28+i*4);
        out->mesh_count=meshes;
        for(uint32_t i=0;i<4;i++)out->mesh_visible[i]=0;
        for(uint32_t i=0;i<meshes;i++)if(U8(visible+i))out->mesh_visible[i/32]|=1u<<(i%32);
    }
    /* Keep this frame unpublished until the real Link's native root override
     * has completed. A cancelled draw never exposes an uncorrected frame. */
    mr_config_fence();
}
void visual_after_native_override(uint32_t context,uint32_t limb,const void *matrix,uint32_t player) {
    const unsigned slot=0;
    volatile PoseChannel *out=&BUS->local_skeleton;
    if(context!=STATE->context || player!=STATE->player || limb!=1 || !(out->seq&1u) ||
       out->limb_count==0 || out->limb_count>MP_MAX_LIMBS || !out->mesh_count) return;
    for(uint32_t i=0;i<12;i++) out->root_matrix[i]=((const uint32_t *)matrix)[i];
    out->root_valid=1; out->valid=1;
    mr_config_fence(); out->seq=out->source_seq;
    relay_publish(out);
}
static uint32_t remote_root_override(uint32_t context,uint32_t limb,void *matrix,uint32_t actor) {
    (void)context;
    for(unsigned slot=0;slot<MR_BUS_PEERS;slot++) {
        const PoseChannel *pose=&SMOOTH->rendered;
        if(limb==1 && actor==(uint32_t)(uintptr_t)STATE->actor && pose->root_valid==1)
            mr_copy_words(matrix,pose->root_matrix,0x30);
    }
    return 0;
}
static void apply_skeleton(unsigned slot) {
    VisualState *state=STATE;
    const PoseChannel *pose=mp_play_pose(SMOOTH,&state->incoming,BUS->mod_heartbeat);
    uint32_t validation=mp_validate_skeleton(pose,state->age,BUS->model_limb_count);
    if(validation!=MP_ARMATURE_APPLIED) return;
    /* Values are already placed by the sender. No debug X offset exists in the mod. */
    mr_copy_words(&state->actor[0x28/4],pose->position_bits,12);
    mr_copy_words(&state->actor[0x108/4],pose->position_bits,12);
    mr_copy_words(&state->actor[0x148/4],pose->render_matrix,0x30);
    mr_copy_words(state->joints,pose->limbs,pose->limb_count*0x34);
    mr_copy_words(state->morph,pose->limbs,pose->limb_count*0x34);
    if(state->tunic_animation[1]) {
        /* Colour is discrete: never interpolate through intermediate colours.
         * Zero playback speed keeps the selected native material frame fixed. */
        state->tunic_animation[2]=mr_bits((float)mp_tunic_index(pose));
        state->tunic_animation[3]=0;
        ((void (*)(void *))0x00373bec)(state->tunic_animation);
    }
    int changed=state->applied_mesh_count!=pose->mesh_count;
    for(uint32_t i=0;i<4;i++)if(state->applied_mesh_visible[i]!=pose->mesh_visible[i])changed=1;
    if(changed) {
        uint32_t model=state->skel[0x28/4];
        for(uint32_t i=0;i<pose->mesh_count;i++)
            ((void (*)(uint32_t,uint32_t))(mp_mesh_visible(pose,i)?0x0037266c:0x0036932c))(model,i);
        state->applied_mesh_count=pose->mesh_count;
        mr_copy_words(state->applied_mesh_visible,pose->mesh_visible,sizeof(pose->mesh_visible));
    }
}
static void draw_slot(unsigned slot,uint32_t skel) {
    VisualState *state=STATE;
    uint32_t player=state->player;
    if(!player || skel!=player+0x254 || !state->context) return;
    if(!BUS->remote_enabled) { remove_model(slot); return; }
    /* A network write may overlap this draw. Keep drawing the last complete pose;
     * remote_present still enforces its original heartbeat and scene. */
    read_remote(slot);
    if(!remote_present(slot)) { remove_model(slot); return; }
    const PoseChannel *pose=&state->incoming;
    uint32_t validation=mp_validate_skeleton(pose,U32(0x0058795c),U8(player+0x2c8));
    uint32_t model=U32(player+0x27c),control=model?U32(model+0x14):0;
    if(validation==MP_ARMATURE_APPLIED && (!control || U32(control+0x68)!=pose->mesh_count))
        validation=MP_ARMATURE_MISMATCH;
    if(validation!=MP_ARMATURE_APPLIED) {
        remove_model(slot); return;
    }
    if(state->active && BUS->remote_epoch!=pose->source_epoch) remove_model(slot);
    if(!state->active) {
        create_model(slot,player,pose->render_matrix);
        if(!state->active) return;
    }
    apply_skeleton(slot);
    ((DrawSkel)0x0035e240)(state->skel,&state->actor[0x148/4],(void *)remote_root_override,0,state->actor,0);
    nameplates_draw(slot,player,state->context,&SMOOTH->rendered);
}

void visual_before_draw(uint32_t skel,const void *matrix) {
    horse_before_skeleton(skel,matrix);
    VisualState *source=visual_state(0);
    if(!source->player || skel!=source->player+0x254 || !source->context)return;
    capture_skeleton(source->player,matrix);
    for(unsigned slot=0;slot<MR_BUS_PEERS;slot++)draw_slot(slot,skel);
}
