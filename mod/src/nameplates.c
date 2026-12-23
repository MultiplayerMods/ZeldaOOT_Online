/* Render-only name meshes. Never borrow or edit a game's CMB/texture/buffer. */
#include "nameplates.h"
#include <zelda3ds/nameplates.h>
#include "game_data/nameplates.h"
#include "game_data/protocol.h"
#include "nameplate_template.h"
/* The engine's square root (nameplates.S). */
extern float nameplate_sqrt(float);
#define U32(a) (*(uint32_t *)(uintptr_t)(a))
#define U8(a) (*(uint8_t *)(uintptr_t)(a))
#define SH ((volatile mr_nameplate_bus *)MP_NAMES_ADDRESS)
#define RAW_CAPACITY (0x414u+MR_NAME_VERTICES*12u+MR_NAME_INDICES*2u+4u)
typedef struct {
    uint32_t cm[0x48/4],skel[0x84/4],actor[0x1a4/4];
    uint32_t joints[13],morph[13];
    uint32_t raw,resource_ready,model,player,context;
    MpNameplateFrames in;
} NameState;
static NameState *state(unsigned slot){return (NameState *)(0x652000u+slot*0x1000u);}
_Static_assert(sizeof(NameState)<=0x1000,"Nameplate state overflow");
_Static_assert(MP_NAMES_ADDRESS+sizeof(mr_nameplate_bus)<=0x6773e8,"Nameplate bus overflow");
void nameplates_remove(unsigned slot){
    NameState *s=state(slot);
    if(s->model){((void(*)(void*))0x350be0)(s->skel);s->model=0;}
    s->player=0;s->context=0;
}
static uint32_t allocate(unsigned n){return ((uint32_t(*)(unsigned))0x35010c)(n);}
void nameplates_init(void){
    for(unsigned slot=0;slot<3;slot++)mr_zero_words(state(slot),sizeof(NameState));
    mp_nameplates_init(SH);
}
static int resource(unsigned slot){
    NameState *s=state(slot);mr_nameplate_frame *f=mp_nameplate_frame(&s->in);
    if(s->resource_ready && s->in.built_hash==s->in.content_hash)return 1;
    nameplates_remove(slot);
    if(!s->raw){s->raw=allocate(RAW_CAPACITY);if(!s->raw)return 0;}
    if(s->resource_ready){((void(*)(void*))0x2da0e4)(s->cm);s->resource_ready=0;}
    uint8_t *raw=(uint8_t *)(uintptr_t)s->raw;
    mr_copy_words(raw,nameplate_template,sizeof(nameplate_template));
    MpNameplateMesh mesh=mp_nameplate_write_mesh(raw,0x414,f);
    unsigned vb=mesh.vertex_bytes,ib=mesh.index_bytes,index_offset=mesh.index_offset,total=mesh.total;
    U32(raw+4)=total;U32(raw+0x20)=(ib+3u)/4u*2u;U32(raw+0x3c)=index_offset;
    U32(raw+0x3cc)=76+vb;U32(raw+0x3d0)=f->vertex_count;U32(raw+0x3d4)=vb;
    for(unsigned i=1;i<8;i++){U32(raw+0x3d4+i*8)=0;U32(raw+0x3d8+i*8)=76+vb;}
    *(uint16_t *)(raw+0x3b4)=(uint16_t)f->index_count;
    ((void(*)(void*,void*))0x320458)(s->cm,raw);s->cm[0x38/4]=0x5be720;
    ((void(*)(void*,unsigned))0x31ff64)(s->cm,1);
    s->resource_ready=1;s->in.built_hash=s->in.content_hash;return 1;
}
void nameplates_draw(unsigned slot,uint32_t player,uint32_t context,const PoseChannel *pose){
    NameState *s=state(slot);unsigned percent=mp_nameplate_scale(SH);
    if(!percent || !mp_nameplate_receive(SH,slot,&s->in,allocate) ||
       !mp_nameplate_current(&s->in,pose->source_epoch))return;
    if(s->model && (s->player!=player || s->context!=context))nameplates_remove(slot);
    if(!resource(slot))return;
    if(!s->model){
        mr_copy_words(s->actor,(void *)player,sizeof(s->actor));
        mr_zero_words(&s->actor[0x124/4],0x144-0x124+4);
        for(unsigned i=0;i<13;i++){s->joints[i]=s->morph[i]=0;}
        s->joints[0]=s->joints[5]=s->joints[10]=0x3f800000;
        mr_copy_words(s->morph,s->joints,sizeof(s->joints));
        ((void(*)(void*,uint32_t,uint32_t,void*,uint32_t,int,void*,void*))0x3220f4)(s->skel,U32(player+0x24e0),context,s->cm,U32(player+0x178),-1,s->joints,s->morph);
        s->model=s->skel[0x28/4];if(!s->model)return;
        ((void(*)(uint32_t,int))0x37266c)(s->model,0);
        s->player=player;s->context=context;
    }
    float dx=*(float *)(context+0x1b8)-*(float *)(context+0x1c4),dz=*(float *)(context+0x1c0)-*(float *)(context+0x1cc);
    float length=dx*dx+dz*dz;
    if(length<0.000001f)return;
    /* Soft-float build: use the engine's square root to avoid VFP ABI changes. */
    length=nameplate_sqrt(length);dx/=length;dz/=length;
    float scale=(float)percent*0.006f;
    float *m=(float *)&s->actor[0x148/4];const float *pos=(const float *)pose->position_bits;
    m[0]=dz*scale;m[1]=0;m[2]=dx*scale;m[3]=pos[0];
    m[4]=0;m[5]=scale;m[6]=0;m[7]=pos[1]+(pose->age==MP_AGE_CHILD?50.0f:70.0f);
    m[8]=-dx*scale;m[9]=0;m[10]=dz*scale;m[11]=pos[2];
    ((void(*)(void*,void*,void*,void*,void*,unsigned))0x35e240)(s->skel,m,0,0,s->actor,0);
}
