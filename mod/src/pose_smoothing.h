#ifndef OOT_POSE_SMOOTHING_H
#define OOT_POSE_SMOOTHING_H
#include <modrelay/matrix_blend.h>
#include <modrelay/words.h>
#include <modrelay/playout.h>
#include "game_data/protocol.h"

/* Private game-side rendering state, never published back into the bus. */
typedef struct {
    PoseChannel rendered;
    uint32_t initialized,last_tick,last_target_position[3];
} PoseSmoother;
static inline void mp_copy_pose(PoseChannel *to,const PoseChannel *from) {
    mr_copy_words(to,from,sizeof(*to));
}
static inline float mp_pose_distance_squared(const PoseChannel *a,const PoseChannel *b) {
    float distance=0;
    for(unsigned i=0;i<3;i++) {
        float d=mr_float(a->position_bits[i])-mr_float(b->position_bits[i]);
        distance+=d*d;
    }
    return distance;
}
static inline int mp_pose_continuous(const PoseChannel *a,const PoseChannel *b) {
    return a->age==b->age && a->scene==b->scene && a->source_epoch==b->source_epoch &&
        a->limb_count==b->limb_count && mp_pose_distance_squared(a,b)<=200.0f*200.0f;
}
static inline void mp_blend_pose(PoseChannel *out,const PoseChannel *target,float t) {
    for(unsigned i=0;i<3;i++) {
        float v=mr_float(out->position_bits[i]);
        out->position_bits[i]=mr_bits(v+(mr_float(target->position_bits[i])-v)*t);
    }
    mr_blend_rows_keep_basis(out->render_matrix,target->render_matrix,t);
    mr_blend_rows_keep_basis(out->root_matrix,target->root_matrix,t);
    for(unsigned i=0;i<target->limb_count;i++)
        mr_blend_rows_keep_basis(out->limbs[i],target->limbs[i],t);
}

static inline const PoseChannel *mp_smooth_pose(PoseSmoother *s,
    const PoseChannel *target,uint32_t tick) {
    PoseChannel *out=&s->rendered;
    float distance=0;
    for(unsigned i=0;i<3;i++) {
        float d=mr_float(s->last_target_position[i])-mr_float(target->position_bits[i]);
        distance+=d*d;
        s->last_target_position[i]=target->position_bits[i];
    }
    if(!s->initialized || out->age!=target->age || out->scene!=target->scene ||
       out->source_epoch!=target->source_epoch || out->limb_count!=target->limb_count ||
       distance>200.0f*200.0f) {
        mp_copy_pose(out,target);s->initialized=1;s->last_tick=tick;return out;
    }
    uint32_t *d=(uint32_t *)out;const uint32_t *p=(const uint32_t *)target;
    for(unsigned i=0;i<offsetof(PoseChannel,limbs)/4;i++)d[i]=p[i];
    out->root_valid=target->root_valid;
    out->mesh_count=target->mesh_count;
    for(unsigned i=0;i<4;i++)out->mesh_visible[i]=target->mesh_visible[i];
    if(tick==s->last_tick)return out;
    s->last_tick=tick;
    mp_blend_pose(out,target,0.2f);
    for(unsigned i=0;i<target->limb_count;i++)out->limbs[i][12]=target->limbs[i][12];
    return out;
}

/* Each remote's received poses, played through the SDK's clock. */
typedef struct {
    PoseChannel rendered, samples[MR_PLAYOUT_QUEUE];
    mr_playout clock;
} PosePlayback;

static inline const PoseChannel *mp_play_pose(PosePlayback *s,const PoseChannel *target,uint32_t tick) {
    const unsigned latest=mr_playout_latest(&s->clock);
    if(!s->clock.initialized || !mp_pose_continuous(&s->samples[latest],target)) {
        mr_playout_reset(&s->clock,tick);
        mp_copy_pose(&s->samples[0],target);
        mp_copy_pose(&s->rendered,target);
        return &s->rendered;
    }
    const uint32_t advance=target->source_seq-s->samples[latest].source_seq;
    if(advance && advance<0x80000000u)
        mp_copy_pose(&s->samples[mr_playout_push(&s->clock,tick,advance)],target);
    unsigned from,to;
    const float t=mr_playout_render(&s->clock,tick,&from,&to);
    mp_copy_pose(&s->rendered,&s->samples[from]);
    if(to!=from)mp_blend_pose(&s->rendered,&s->samples[to],t);
    return &s->rendered;
}
#endif
