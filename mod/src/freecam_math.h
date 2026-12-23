#ifndef OOT_FREECAM_MATH_H
#define OOT_FREECAM_MATH_H
#include <stdint.h>
/* Trigonometric approximation from Roberto-Nessy's Free Cam (see NOTICE). */
static inline float fc_sin(uint16_t angle) {
    if(angle<=0x4000) {
        float theta=angle*0.0000958737992429f,theta2=theta*theta,result=theta;
        theta*=theta2*0.166666666667f;result-=theta;
        theta*=theta2*0.05f;result+=theta;
        theta*=theta2*0.0238095238095f;return result-theta;
    }
    if(angle<=0x8000)return fc_sin((uint16_t)(0x8000-angle));
    return -fc_sin((uint16_t)(angle-0x8000));
}
static inline float fc_cos(uint16_t angle){return fc_sin((uint16_t)(angle+0x4000));}
static inline float fc_sqrt(float x) {
    if(!(x>0))return 0;
    float n=(1+x)*0.5f;
    for(unsigned i=0;i<64 && (n*n<x*0.999f || n*n>x*1.001f);i++)n=(n+x/n)*0.5f;
    return n;
}
static inline int16_t fc_clamp_pitch(float value) {
    if(value>=0x3000)return 0x3000;
    if(value<=-0x3000)return -0x3000;
    return (int16_t)value;
}
/* Upstream speed is u8 and therefore promotes to signed int. Keep that
 * arithmetic explicit: unsigned speed would turn a negative pitch into 2^32
 * before conversion to float and clamp it to the wrong vertical limit. */
static inline int16_t fc_advance_pitch(int16_t pitch,int16_t dy,int32_t speed,uint32_t axes) {
    int32_t delta=(int32_t)dy*speed*((axes&2u)?-1:1);
    return fc_clamp_pitch((float)((int32_t)pitch+delta));
}
static inline int16_t fc_advance_yaw(int16_t yaw,int16_t dx,int32_t speed,uint32_t axes,uint32_t mirror) {
    int32_t delta=(int32_t)dx*speed*(((axes&1u)^mirror)?-1:1);
    return (int16_t)(uint16_t)((int32_t)yaw-delta);
}
static inline int fc_stick_active(int16_t x,int16_t y) {
    return (uint32_t)((int32_t)x*x)+(uint32_t)((int32_t)y*y)>900u;
}
static inline float fc_anchor_height(int age,uint32_t flags) {
    return (age?38.0f:50.0f)*((flags&0x2000u)?0.5f:1.0f);
}
static inline int fc_camera_eligible(int in_game,int main_camera,int player,int scene,
    uint32_t flags1,uint32_t flags2,int status,int setting) {
    const int excluded[]={0x14,0x15,0x19,0x1a,0x1b,0x1d,0x23,0x40,0x46};
    if(!in_game || !main_camera || !player || scene==0x45 || (flags1&0x20938230u) ||
       (flags2&0x40000u) || status!=7)return 0;
    for(unsigned i=0;i<sizeof(excluded)/sizeof(excluded[0]);i++)if(setting==excluded[i])return 0;
    return 1;
}
#endif
