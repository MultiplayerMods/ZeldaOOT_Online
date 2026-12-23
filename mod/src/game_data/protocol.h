#ifndef MP_PROTOCOL_H
#define MP_PROTOCOL_H
#include <stdint.h>
#include <stddef.h>
#include "camera_settings.h"
#include <modrelay/players.h>
#define MP_MAX_LIMBS 32u
#define MP_LIMB_WORDS 13u
#define MP_POSE_FORMAT 3u
#define MP_AGE_ADULT 0u
#define MP_AGE_CHILD 1u
#define MP_MAX_MESHES 128u
#define MP_ARMATURE_APPLIED 1u
#define MP_ARMATURE_MISMATCH 3u
#define MP_ARMATURE_INVALID 4u
/* Each channel has exactly one writer. Odd seq means writing; even means complete.
 * Matrices/limb data are values, never process pointers. Age is part of the format. */
typedef struct PoseChannel {
    uint32_t seq, valid, age, limb_count, scene, heartbeat, format;
    uint32_t source_seq, source_epoch, reserved; /* tunic tag: 1..3 green/red/blue, 0 unknown */
    uint32_t limbs[MP_MAX_LIMBS][MP_LIMB_WORDS];
    uint32_t render_matrix[12]; /* MTX34: rotation, scale and world translation */
    uint32_t position_bits[3]; /* Actor.world.pos, same capture as the matrix */
    uint32_t root_valid, root_matrix[12]; /* after the source's native limb override */
    uint32_t mesh_count, mesh_visible[4]; /* discrete render groups, never pointers */
} PoseChannel;
static inline uint32_t mp_tunic_tag(uint32_t age,uint32_t index) {
    return age<=MP_AGE_CHILD && index<3u ? (age==MP_AGE_CHILD?1u:index+1u) : 0u;
}
static inline uint32_t mp_tunic_index(const PoseChannel *pose) {
    /* An unknown tag draws the default green tunic. */
    return pose->age==MP_AGE_ADULT && pose->reserved>=1u && pose->reserved<=3u
        ? pose->reserved-1u : 0u;
}
/* Shared validation of the actual game format, including untrusted network input. */
static inline uint32_t mp_validate_skeleton(const PoseChannel *pose,
    uint32_t model_age,uint32_t model_limbs) {
    if(pose->format!=MP_POSE_FORMAT || pose->age>MP_AGE_CHILD ||
       !pose->limb_count || pose->limb_count>MP_MAX_LIMBS || pose->root_valid!=1 ||
       !pose->mesh_count || pose->mesh_count>MP_MAX_MESHES)
        return MP_ARMATURE_INVALID;
    for(uint32_t i=pose->mesh_count;i<MP_MAX_MESHES;i++)
        if((pose->mesh_visible[i/32]>>(i%32))&1u)return MP_ARMATURE_INVALID;
    if(pose->age!=model_age || pose->limb_count!=model_limbs)
        return MP_ARMATURE_MISMATCH;
    for(uint32_t i=0;i<pose->limb_count;i++) for(uint32_t j=0;j<12;j++)
        if((pose->limbs[i][j]&0x7f800000u)==0x7f800000u)
            return MP_ARMATURE_INVALID;
    for(uint32_t i=0;i<12;i++)
        if((pose->render_matrix[i]&0x7f800000u)==0x7f800000u ||
           (pose->root_matrix[i]&0x7f800000u)==0x7f800000u) return MP_ARMATURE_INVALID;
    for(uint32_t i=0;i<3;i++)
        if((pose->position_bits[i]&0x7f800000u)==0x7f800000u) return MP_ARMATURE_INVALID;
    return MP_ARMATURE_APPLIED;
}
#include <zelda3ds/pose.h>
#define MP_READY 1u
#define MP_GUEST_ADDRESS 0x005c8000u
/* The mod's own state, one per player slot (party.h holds the others). The
 * game thread writes the local player; the heartbeat thread its clock. */
typedef struct SharedMemoryBus {
    uint32_t state, mod_heartbeat, thread_result;
    uint32_t pose_valid, scene_id, position_bits[3];
    uint32_t context_guest, scene_valid;
    /* The remote player drawn in this slot. */
    uint32_t remote_epoch, remote_enabled, model_limb_count;
    PoseChannel local_skeleton;
    PoseChannel remote_skeleton;
} SharedMemoryBus;
#ifdef __cplusplus
static_assert(sizeof(PoseChannel)==1836);
static_assert(offsetof(PoseChannel,render_matrix)==1704);
static_assert(sizeof(SharedMemoryBus)<=MP_CAMERA_OFFSET);
static_assert(MP_CAMERA_OFFSET+sizeof(CameraSettingsBus)<=0x1000);
static_assert(sizeof(SharedMemoryBus)<=0x1000);
#else
_Static_assert(sizeof(PoseChannel)==1836, "Pose channel size mismatch");
_Static_assert(offsetof(PoseChannel,render_matrix)==1704, "Transform offset mismatch");
_Static_assert(sizeof(SharedMemoryBus)<=MP_CAMERA_OFFSET, "Camera state overlaps the shared block");
_Static_assert(MP_CAMERA_OFFSET+sizeof(CameraSettingsBus)<=0x1000, "Camera extension exceeds shared reserve");
_Static_assert(sizeof(SharedMemoryBus)<=0x1000, "Shared block overlaps visual state");
#endif
#endif
