/* Rendering-only remote Epona. Never call Horse_Init/Update/Draw on a clone. */
#include "horse.h"
#include <modrelay/words.h>
#include <modrelay/config.h>
#include "game_data/horse.h"
#include "game_data/pose_snapshot.h"
#include "pose_smoothing.h"
#define U32(a) (*(uint32_t *)(uintptr_t)(a))
#define U16(a) (*(uint16_t *)(uintptr_t)(a))
#define U8(a) (*(uint8_t *)(uintptr_t)(a))
#define BUS ((volatile HorseSyncBus *)MP_HORSE_ADDRESS)
#define MAIN ((volatile SharedMemoryBus *)MP_GUEST_ADDRESS)
typedef struct {uint32_t context,player,scene,source,epoch,sequence,busy,loading;uint32_t object[0x984/4];} HorseGlobal;
#define HS ((HorseGlobal *)0x650000u)
typedef struct {
 uint32_t active,epoch;
 uint32_t actor[0x1a4/4],skel[0x84/4],joints[0x800/4],morph[0x800/4];
 PoseChannel incoming;
} HorseVisual;
static HorseVisual*state(unsigned i){return (HorseVisual*)(0x630000u+i*0x8000u);}
static PoseSmoother*smooth(unsigned i){return (PoseSmoother*)(0x633000u+i*0x8000u);}
_Static_assert(sizeof(HorseVisual)<0x3000,"Horse visual reserve");
_Static_assert(sizeof(PoseSmoother)<0x2000,"Horse smooth reserve");
_Static_assert(sizeof(HorseGlobal)<0x2000,"Horse archive reserve");
static int ptr(uint32_t p){return p>=0x100000&&p<0x40000000&&!(p&3);}
static void remove(unsigned i){HorseVisual*s=state(i);if(s->active){s->active=0;((void(*)(void*))0x350be0)(s->skel);}smooth(i)->initialized=0;}
static void reset(void){
 for(unsigned i=0;i<3;i++)remove(i);
 if(HS->object[0])((void(*)(uint32_t,void*))0x45fdc0)(0,HS->object);
 mr_zero_words(HS->object,sizeof(HS->object));
}
static void absent(void){
 uint32_t seq=(BUS->local.seq&~1u)+2;BUS->local.seq=seq-1;mr_config_fence();BUS->local.valid=0;BUS->local.heartbeat=MAIN->mod_heartbeat;BUS->local.source_seq=seq;BUS->local.source_epoch=HS->epoch;mr_config_fence();BUS->local.seq=seq;
}
void horse_init(void){
 mr_zero_words((void*)BUS,sizeof(*BUS));mr_zero_words(HS,sizeof(*HS));
 for(unsigned i=0;i<3;i++){mr_zero_words(state(i),sizeof(HorseVisual));mr_zero_words(smooth(i),sizeof(PoseSmoother));}
}
static int epona(uint32_t a){return ptr(a)&&U16(a)==0x14&&U8(a+0x1b0)==0&&!U32(a+0x134)&&ptr(U32(a+0x13c));}
static uint32_t select_horse(uint32_t c,uint32_t p){
 if(U32(p+0x1710)&0x800000u){uint32_t a=U32(p+0x12b8);if(epona(a))return a;}
 uint32_t list=c+0x2098+8,count=U32(list),a=U32(list+4),found=0;if(count>256)return 0;
 for(unsigned n=0;n<count&&ptr(a);n++,a=U32(a+0x130))if(epona(a)){
  if(found)return 0; /* Do not attribute ambiguous NPC horses to this player. */
  found=a;
 }
 return found;
}
static int present(unsigned i){
 HorseVisual*s=state(i);return BUS->enabled[i]&&HS->context&&
   s->incoming.source_epoch&&s->incoming.limb_count==25&&mp_horse_valid(&s->incoming)&&
   mp_remote_present(&s->incoming,HS->scene,MAIN->mod_heartbeat);
}
void horse_observe(uint32_t c,uint32_t p){
 uint32_t scene=c?U16(c+0x104):0xffff;
 if(HS->context!=c||HS->player!=p||HS->scene!=scene){reset();HS->source=0;++HS->epoch;HS->context=c;HS->player=p;HS->scene=scene;absent();}
 uint32_t source=ptr(c)&&ptr(p)?select_horse(c,p):0;
 if(source!=HS->source){HS->source=source;if(!++HS->epoch)++HS->epoch;absent();}
 if(!source)absent();
 for(unsigned i=0;i<3;i++){
  HorseVisual*s=state(i);mp_read_pose_snapshot(&BUS->remote[i],&s->incoming,mr_config_fence);
  if(!present(i)||s->epoch!=s->incoming.source_epoch)remove(i);
 }
}
static void capture(uint32_t a,const void*matrix){
 if(HS->busy||a!=HS->source||!epona(a)||(U32(a+0xe54)&0x2000))return;
 uint32_t skel=a+0x1c4,model=U32(skel+0x28),joints=U32(skel+0x78),bones=U8(skel+0x74);
 uint32_t control=ptr(model)?U32(model+0x14):0,meshes=ptr(control)?U32(control+0x68):0,visible=ptr(control)?U32(control+0x6c):0;
 if(bones!=25||!ptr(joints)||!ptr(visible)||!meshes||meshes>128)return;
 volatile PoseChannel*out=&BUS->local;uint32_t seq=(out->seq&~1u)+2;out->seq=seq-1;mr_config_fence();out->valid=0;
 out->age=U32(0x58795c);out->limb_count=bones;out->scene=HS->scene;out->heartbeat=MAIN->mod_heartbeat;
 out->format=MP_POSE_FORMAT;out->source_seq=seq;out->source_epoch=HS->epoch;out->reserved=0;
 mr_copy_words((void*)out->limbs,(void*)joints,bones*0x34);mr_copy_words((void*)out->render_matrix,matrix,48);mr_copy_words((void*)out->position_bits,(void*)(a+0x28),12);
 mr_zero_words((void*)out->root_matrix,48);out->root_matrix[0]=out->root_matrix[5]=out->root_matrix[10]=0x3f800000;out->root_valid=1;
 out->mesh_count=meshes;for(unsigned i=0;i<4;i++)out->mesh_visible[i]=0;
 for(unsigned i=0;i<meshes;i++)if(U8(visible+i))out->mesh_visible[i/32]|=1u<<(i%32);
 out->valid=1;mr_config_fence();out->seq=seq;
}
void horse_updated(uint32_t a,uint32_t c){
 if(a!=HS->source||c!=HS->context||!epona(a))return;
 /* Native pure root constructor, also used by Actor_DrawSkelAnime341E68.
  * Capture even when native horse drawing is culled by the source camera. */
 if(U32(a+0x248))return; /* Nonstandard extra yaw waits for the native draw root. */
 uint32_t matrix[12];float xyz[3]={*(float*)(a+0x28),*(float*)(a+0x2c),*(float*)(a+0x30)};xyz[1]+=*(float*)(a+0xc4) * *(float*)(a+0x58);
 ((void(*)(void*,void*,void*,void*))0x3a5778)(matrix,(void*)(a+0x54),(void*)(a+0xbc),xyz);capture(a,matrix);
}
static uint32_t resource(void){
 if(!HS->object[0]){
  if(HS->loading)return 0;
  HS->loading=1;
  int slot=((int(*)(void*,uint32_t))0x32e21c)(HS->object,0x27);HS->loading=0;
  if(slot!=0||U16((uint32_t)HS->object+4)!=0x27)return 0;
 }
 if(!U32((uint32_t)HS->object+8)||!U32((uint32_t)HS->object+12))return 0;
 return (uint32_t)HS->object+0x14;
}
static int create(unsigned i,const PoseChannel*pose){
 HorseVisual*s=state(i);uint32_t res=resource();if(!res)return 0;
 uint32_t cmb=((uint32_t(*)(uint32_t,uint32_t))0x358ef8)(res,0);if(!ptr(cmb))return 0;
 uint32_t bones_ptr=U32(cmb+0x18);if(!ptr(bones_ptr)||!ptr(U32(bones_ptr))||U32(U32(bones_ptr)+8)!=24)return 0;
 mr_zero_words(s->actor,sizeof(s->actor));mr_zero_words(s->skel,sizeof(s->skel));
 ((void(*)(void*,uint32_t,uint32_t,uint32_t,uint32_t,int,void*,void*))0x3220f4)(s->skel,res,HS->context,cmb,U32(HS->player+0x178),-1,s->joints,s->morph);
 if(!ptr(s->skel[10]))return 0;
 s->active=1;s->epoch=pose->source_epoch;
 /* Native normalhorse asset: preserve its own UVs, texture and single mesh. */
 if(((uint32_t(*)(uint32_t))0x2bb71c)(s->skel[10])!=1){remove(i);return 0;}
 ((void(*)(uint32_t,uint32_t))0x37266c)(s->skel[10],0);
 return 1;
}
static void draw(void){
 if(HS->busy||!HS->context||!HS->player)return;
 HS->busy=1;
 for(unsigned i=0;i<3;i++){
  HorseVisual*s=state(i);mp_read_pose_snapshot(&BUS->remote[i],&s->incoming,mr_config_fence);
  if(!present(i)){remove(i);continue;}
  if(s->active&&s->epoch!=s->incoming.source_epoch)remove(i);
  if(!s->active&&!create(i,&s->incoming))continue;
  const PoseChannel*p=mp_smooth_pose(smooth(i),&s->incoming,MAIN->mod_heartbeat);
  if(p->limb_count!=25){remove(i);continue;}
  /* Both rest skeletons and their parents match exactly after omitting the
   * one extra Epona joint14. No texture transplant onto incompatible UVs. */
  for(unsigned bone=0;bone<24;bone++){
   unsigned from=bone<14?bone:bone+1;
   mr_copy_words(s->joints+bone*13,p->limbs[from],0x34);
   mr_copy_words(s->morph+bone*13,p->limbs[from],0x34);
  }
  mr_copy_words(&s->actor[0x148/4],p->render_matrix,48);mr_copy_words(&s->actor[0x28/4],p->position_bits,12);
  ((void(*)(void*,void*,uint32_t,uint32_t,void*,uint32_t))0x35e240)(s->skel,&s->actor[0x148/4],0,0,s->actor,0);
 }
 HS->busy=0;
}
void horse_before_skeleton(uint32_t skel,const void*matrix){
 if(HS->busy)return;
 if(HS->source&&skel==HS->source+0x1c4)capture(HS->source,matrix);
 if(HS->player&&skel==HS->player+0x254)draw();
}
void horse_destroyed(uint32_t a){if(a==HS->source){HS->source=0;++HS->epoch;absent();}}
void horse_player_destroyed(uint32_t p){if(HS->player==p){reset();HS->source=HS->context=HS->player=0;++HS->epoch;absent();}}
