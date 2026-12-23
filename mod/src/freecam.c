/* Camera algorithm adapted from Roberto-Nessy/OoT3D_Standalone_Free_Cam,
 * commit 47d2cf74185438ae0360ec13ab1f7c00f26388ce; see third_party/freecam/NOTICE.md.
 * No independent loader, framebuffer writer or service framework is included. */
#include "freecam_runtime.h"
#include "freecam_math.h"
#define pitch (FC->pitch)
#define yaw (FC->yaw)
#define dist (FC->distance)
#define controls ((FC_BUS->camera_settings >> 1) & 3u)
#define screenPlanePhase (FC->phase)
#define freeCamEnabled (FC->active)
#define rInputCtx (FC->input)
static int IsInGameOrBossChallenge(void) {
    int entr=gSaveContext.entranceIndex,mode=gSaveContext.gameMode;
    return mode==0 || (mode==1 && (gSaveContext.cutsceneIndex<0xfff0 ||
        (entr!=0x629 && entr!=0x147 && entr!=0xa0 && entr!=0x8d)));
}
f32 distXYZ(Vec3f a, Vec3f b) {
    f32 x = a.x - b.x, y = a.y - b.y, z = a.z - b.z;
    return fc_sqrt(x * x + y * y + z * z);
}


f32 lerpf(f32 a, f32 b, f32 t) {
    return a + (b - a) * t;
}

Vec3f lerpv(Vec3f a, Vec3f b, f32 t) {
    a.x += (b.x - a.x) * t;
    a.y += (b.y - a.y) * t;
    a.z += (b.z - a.z) * t;
    return a;
}

// Original function got inlined so recreated with help from decomp
#define CAM_DEG_TO_BINANG(degrees) (s16)(s32)((degrees)*182.04167 + 0.5)
void Camera_UpdateDistortion(Camera* camera) {

    f32 screenPlanePhaseStep;
    f32 xScale;
    f32 yScale;
    f32 distortion_speed;
    f32 speedFactor;
    f32 scaleFactor;

    if (camera->distortionFlags) {
        if (camera->distortionFlags & 4) {
            // DISTORTION_UNDERWATER_MEDIUM
            screenPlanePhaseStep = 170;
            xScale               = -0.01;
            yScale               = 0.01;
            distortion_speed     = 0.6;
            scaleFactor          = camera->waterDistortionTimer / 60.0;
            speedFactor          = 1;
        } else if (camera->distortionFlags & 8) {
            // DISTORTION_UNDERWATER_STRONG
            screenPlanePhaseStep = -90;
            xScale               = -0.22;
            yScale               = 0.12;
            distortion_speed     = 0.1;
            scaleFactor          = camera->waterDistortionTimer / 80.0;
            speedFactor          = 1;
        } else if (camera->distortionFlags & 2) {
            // DISTORTION_UNDERWATER_WEAK
            screenPlanePhaseStep = -18.5;
            xScale               = 0.09;
            yScale               = 0.09;
            distortion_speed     = 0.08;
            scaleFactor          = camera->waterYPos - camera->eye.y;
            scaleFactor          = ((scaleFactor > 150) ? 1 : scaleFactor / 150) * 0.45 + camera->speedRatio * 0.45;
            speedFactor          = scaleFactor;
        } else if (camera->distortionFlags & 1) {
            // DISTORTION_HOT_ROOM
            screenPlanePhaseStep = 150;
            xScale               = -0.01;
            yScale               = 0.01;
            distortion_speed     = 0.6;
            scaleFactor          = 1;
            speedFactor          = 1;
        } else {
            // DISTORTION_UNDERWATER_FISHING
            return;
        }

        screenPlanePhase += CAM_DEG_TO_BINANG(screenPlanePhaseStep * 2 / 3.0);
        speedFactor *= 2 / 3.0;

        camera->globalCtx->view.distortionScale.x = xScale * scaleFactor * fc_sin(screenPlanePhase) + 1;
        camera->globalCtx->view.distortionScale.y = yScale * scaleFactor * fc_cos(screenPlanePhase) + 1;
        camera->globalCtx->view.distortionSpeed   = distortion_speed * speedFactor;

        camera->stateFlags |= 0x0040;
    } else if (camera->stateFlags & 0x0040) {
        camera->globalCtx->view.distortionScale.x = 1;
        camera->globalCtx->view.distortionScale.y = 1;
        camera->globalCtx->view.distortionSpeed   = 1;
        camera->stateFlags &= ~0x0040;
    }
}

s32 Camera_UpdateHotRoom(Camera* camera) {
    camera->distortionFlags &= 0xFFFE;
    // Parts of RoomContext, bool value seems new to 3D
    if (camera->globalCtx->unk_4C31[1] == 3 || camera->globalCtx->unk_4C31[6]) {
        camera->distortionFlags |= 1;
    }
    return 1;
}

uint32_t freecam_enabled(Camera* camera) {


    if (!(FC_BUS->camera_settings & MP_CAMERA_ENABLED) || !FC->ready || !camera || !camera->globalCtx) {
        freeCamEnabled=0;FC_BUS->camera_active=0;return 0;
    }
    // Keep track of these to smoothly switch to free cam
    dist = distXYZ(camera->at, camera->eye);
    if (!freeCamEnabled) {
        pitch = camera->camDir.x;
        yaw   = camera->camDir.y;
    }

    // Deadzone of 30 units
    if (fc_stick_active(rInputCtx.cStick.dx,rInputCtx.cStick.dy)) {
        freeCamEnabled = 1;
    }

    // Titlescreen or cutscene or no player or targeting or first person or cutscene or horse or crawlspace or special
    // camera state/setting (MK balcony, chu bowling, static, rotating, hedge maze, GF cells, shops, back alley)
    if (!fc_camera_eligible(IsInGameOrBossChallenge(),camera==&camera->globalCtx->mainCamera,
        camera->player!=0,camera->globalCtx->sceneNum,camera->player?camera->player->stateFlags1:0,
        camera->player?camera->player->stateFlags2:0,camera->status,camera->setting)) {
        freeCamEnabled = 0;
    }

    FC_BUS->camera_active=freeCamEnabled;
    return freeCamEnabled;
}

void freecam_update(Vec3s* out, Camera* camera) {
    Camera_CheckWater(camera);       // Changes skybox colour and audio when camera is underwater
    Camera_UpdateHotRoom(camera);    // Check if in a hot room (mainly for DC load planes)
    Camera_UpdateDistortion(camera); // Handle heat/water screen distortions
    Camera_UpdateInterface(0);       // Remove the black bars at the top/bottom of the screen
    /* Same EUR HUD byte as upstream; only changed during free camera. */
    *(volatile u8*)0x4FC648 = 0;             // Remove the icon in the top right indicating motion controls
    if (camera->player) {
        Vec3f at;
        CamColChk eye = {0};

        // Fixes some weird camera behaviour when leaving free cam out of bounds
        // Causes some issues with pulling objects so don't run while in bounds
        if (!camera->player->actor.floorPoly) {
            camera->animState     = 1;
            camera->behaviorFlags = 0;
        }

        // Aim camera at Link's head. Aim lower when hanging from a ledge as position and model become disjointed
        camera->playerPosRot = camera->player->actor.world;
        at = eye.pos = camera->playerPosRot.pos;
        at.y = eye.pos.y += fc_anchor_height(gSaveContext.linkAge,camera->player->stateFlags1);

        if (fc_stick_active(rInputCtx.cStick.dx,rInputCtx.cStick.dy)) {
            // Invert X input in mirror world
            yaw = fc_advance_yaw(yaw,rInputCtx.cStick.dx,(int32_t)FC->speed,controls,gSaveContext.masterQuestFlag);
            pitch = fc_advance_pitch(pitch,rInputCtx.cStick.dy,(int32_t)FC->speed,controls);
        }

        // Set intended camera position
        dist = lerpf(dist, ((gSaveContext.linkAge) ? 150 : 200) - 50 * fc_sin(pitch), 0.5);
        eye.pos.x -= dist * fc_cos(pitch) * fc_sin(yaw);
        eye.pos.y -= dist * fc_sin(pitch);
        eye.pos.z -= dist * fc_cos(pitch) * fc_cos(yaw);
        // Move intended position in front of collision
        Camera_BGCheckInfo(camera, &at, &eye);

        // Move actual camera positions towards intended positions
        camera->globalCtx->view.at = camera->at = lerpv(camera->at, at, 0.3);
        camera->globalCtx->view.eye = camera->eye = camera->eyeNext = lerpv(camera->eye, eye.pos, 0.3);

        // Apply quake offsets
        ShakeInfo camShake = {0};
        if (Quake_Update(camera, &camShake)) {
            camera->globalCtx->view.at.x += camShake.atOffset.x;
            camera->globalCtx->view.at.y += camShake.atOffset.y;
            camera->globalCtx->view.at.z += camShake.atOffset.z;
            camera->globalCtx->view.eye.x += camShake.eyeOffset.x;
            camera->globalCtx->view.eye.y += camShake.eyeOffset.y;
            camera->globalCtx->view.eye.z += camShake.eyeOffset.z;
        }

        // Set up vector
        camera->globalCtx->view.up.x = 0;
        camera->globalCtx->view.up.y = 1;
        camera->globalCtx->view.up.z = 0;

        // Set the direction of control stick inputs
        out->x = camera->inputDir.x = camera->camDir.x = pitch;
        out->y = camera->inputDir.y = camera->camDir.y = yaw;
        out->z = camera->inputDir.z = camera->camDir.z = 0;

        // Update camera setting
        s16 bgId          = camera->player->actor.floorBgId;
        s16 newCamDataIdx = camera->player->actor.floorPoly ?
            Camera_GetCamDataId(&camera->globalCtx->colCtx, camera->player->actor.floorPoly, bgId) : -1;
        CollisionHeader *header=camera->globalCtx->colCtx.stat.colHeader;
        s16 newSetting = (newCamDataIdx>=0 && bgId==0x32 && header && header->camDataList) ?
            header->camDataList[newCamDataIdx].setting : 0;

        if (newCamDataIdx != -1 && newSetting && (newSetting != 0x35 || gSaveContext.linkAge) && camera->player->actor.world.pos.y - camera->player->actor.floorHeight < 2) {
            camera->camDataIdx = newCamDataIdx;
            if (newSetting != camera->setting) {
                camera->prevSetting = camera->setting;
                camera->setting     = newSetting;
                camera->mode        = 0; // TODO: calculate mode properly, using default for now as applies to all settings
            }
        }
    }
    return;
}
