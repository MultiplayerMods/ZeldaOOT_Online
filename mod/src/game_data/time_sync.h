#ifndef MP_TIME_SYNC_H
#define MP_TIME_SYNC_H
#include <stdint.h>
#define MP_TIME_ADDRESS 0x005e6000u
#define MP_TIME_THRESHOLD ((0x10000u*10u)/1440u) /* 10 in-game minutes */
#define MP_TIME_COOLDOWN 625u /* 10 seconds of the 16 ms mod heartbeat */
#define MP_TIME_SETTLE 30u /* consecutive gameplay updates before eligibility */
typedef struct {
    uint32_t seq,enabled,gameplay,time,age,heartbeat,epoch,session;
} TimeSnapshot;
typedef struct {
    uint32_t enabled,session,control_seq;
    TimeSnapshot local,remote;
    uint32_t corrections,last_before,last_after;
} TimeSyncBus;
typedef struct {
    uint32_t eligible_frames,context,epoch,was_gameplay,last_correction,corrected;
} TimeState;
static inline int mp_time_valid(const TimeSnapshot *f) {
    return f->enabled<=1 && f->gameplay<=1 && f->time<=0xffff && f->age<=1 &&
        (!f->enabled || (f->session && f->epoch));
}
/* Forward distance on the native day circle, anchored to the local clock.
 * An opposite/behind clock is not a forward reference. Exactly half a day
 * is ambiguous, so neither side jumps. Use this also when selecting a peer:
 * numeric max would otherwise hide a valid post-midnight reference. */
static inline uint32_t mp_time_forward(uint32_t local,uint32_t remote) {
    if(local>0xffff || remote>0xffff)return 0;
    uint32_t distance=(remote-local)&0xffffu;
    return distance<0x8000u?distance:0;
}
static inline int mp_time_should_correct(uint32_t local,uint32_t remote) {
    return mp_time_forward(local,remote)>MP_TIME_THRESHOLD;
}
static inline int mp_time_gameplay(uint32_t player,uint32_t mode,uint32_t paused,
    uint32_t cutscene,uint32_t scripted,uint32_t scene_load,uint32_t room_load,
    uint32_t message,uint32_t triggered,uint32_t running) {
    return player && mode==0 && !paused && !cutscene && !scripted && !scene_load &&
        !room_load && !message && !triggered && running;
}
static inline int mp_time_ready(TimeState *s,uint32_t context,int gameplay) {
    if(s->context!=context || s->was_gameplay!=(uint32_t)gameplay) {
        s->context=context;s->was_gameplay=(uint32_t)gameplay;s->eligible_frames=0;
        if(!++s->epoch)s->epoch=1;
    }
    if(!gameplay){s->eligible_frames=0;return 0;}
    if(s->eligible_frames<MP_TIME_SETTLE)++s->eligible_frames;
    return s->eligible_frames>=MP_TIME_SETTLE;
}
static inline int mp_time_correction_allowed(const TimeState *s,uint32_t heartbeat,
    const TimeSnapshot *local,const TimeSnapshot *remote) {
    return mp_time_valid(local) && mp_time_valid(remote) && local->enabled && remote->enabled &&
        local->gameplay && remote->gameplay && heartbeat-remote->heartbeat<=30u &&
        (!s->corrected || heartbeat-s->last_correction>=MP_TIME_COOLDOWN) &&
        mp_time_should_correct(local->time,remote->time);
}
#ifdef __cplusplus
static_assert(sizeof(TimeSnapshot)==32 && sizeof(TimeSyncBus)==88);
#else
_Static_assert(sizeof(TimeSnapshot)==32 && sizeof(TimeSyncBus)==88,"Time protocol layout");
#endif
#endif
