/* Pinned OoT3D EUR: only committed native effects cross the event bus. */
#include "song_sync.h"
#include <modrelay/words.h>
#include <modrelay/config.h>
#include "game_data/song_sync.h"
#include "game_data/protocol.h"
#include "gameplay.h"
#define U32(a) (*(volatile uint32_t *)(uintptr_t)(a))
#define U16(a) (*(volatile uint16_t *)(uintptr_t)(a))
#define U8(a) (*(volatile uint8_t *)(uintptr_t)(a))
#define SH ((volatile SongSyncBus *)MP_SONG_ADDRESS)
#define SB (&SH->bus)
typedef struct {
 uint32_t context,scene,player,sun_effect;
 uint32_t replaying,message,sun_before,remote_sun,actor_valid,actor_ptr,actor_before;
 SongEvent actor_event;
} SongState;
#define SS ((SongState *)0x5e8000u)
_Static_assert(MP_SONG_ADDRESS+sizeof(SongSyncBus)<=0x5e8000,"Song bus overlap");
_Static_assert(0x5e8000u+sizeof(SongState)<0x600000,"Song state overlap");
static int pointer(uint32_t p){return p>=0x100000 && p<0x40000000 && !(p&3);}
static int base(SongEvent*e,uint32_t c,uint32_t kind,uint32_t song){
 if(SS->replaying || SB->enabled!=1 || !mp_song_selected(SH->selection,song) || !pointer(c) || ((volatile SharedMemoryBus *)MP_GUEST_ADDRESS)->context_guest!=c)return 0;
 mr_zero_words(e,sizeof(*e));e->kind=kind;e->song=song;e->scene=U16(c+0x104);e->room=U8(c+0x4c30);e->form=U32(0x58795c);e->time=U16(0x587964);
 return e->scene<0x80 && e->form<=1;
}
static void emit(SongEvent*e){
 if(!mp_song_valid(e)||!mp_song_selected(SH->selection,e->song))return;
 uint32_t w=SB->outgoing_write;
 if(w-SB->outgoing_read>=MP_SONG_CAPACITY){SB->overflow++;return;}
 mr_copy_words((void*)&SB->outgoing[w%MP_SONG_CAPACITY],e,sizeof(*e));mr_config_fence();SB->outgoing_write=w+1;
}
void song_sync_init(void){mr_zero_words((void*)SH,sizeof(*SH));mr_zero_words(SS,sizeof(*SS));SH->selection=MP_SONG_DEFAULT;}
/* One accepted-performance path for NPC listeners. Native addresses are local
 * descriptors, never packet fields. Learning/minigame modes are not mode 3. */
typedef struct {uint32_t id,song,offset,listen,idle,done,update,text;} SongNpc;
static const SongNpc song_npcs[]={
 {0x16d,6,0x3f4,0x196354,0x105bd0,0x105bd0,0x1b736c,0x1067},
 {0x98,6,0x3f4,0x194824,0x194994,0x1508c8,0x1af900,0},
 {0xd9,7,0x3f4,0x1c5338,0x1c53ec,0x152300,0x1da0d4,0},
 {0x115,6,0x9ac,0x217fb8,0x256ea8,0x234514,0x1de890,0x102d}
};
static const SongNpc* npc_spec(uint32_t a){
 if(!pointer(a))return 0;
 for(unsigned i=0;i<sizeof(song_npcs)/sizeof(song_npcs[0]);i++){
  const SongNpc*n=&song_npcs[i];
  if(U16(a)==n->id && U32(a+0x13c)==n->update && (n->id!=0x115 || U16(a+0x1c)==0))return n;
 }
 return 0;
}
static int npc_song_claimed(uint32_t c,uint32_t song){
 if(!pointer(c))return 0;
 uint32_t p=U32(c+0x20ac);if(!pointer(p))return 0;
 uint32_t a=U32(p+0x1740);const SongNpc*n=npc_spec(a);
 return n && n->song==song && (U32(a+n->offset)==n->listen || U32(a+n->offset)==n->done);
}
void song_message_before(uint32_t c){SS->message=U8(c+0x2a90);}
void song_message_after(uint32_t c){
 uint32_t song=U16(c+0x2b7c);SongEvent e;
 /* 0x17 is the native completed-song fanfare. Warp confirmation follows it. */
 if(SS->message==0x17 && U8(c+0x2a90)==0 && song>=6 && song<=12 && song!=9 && !npc_song_claimed(c,song) &&
    base(&e,c,MP_SONG_AMBIENT,song))emit(&e);
}
void song_spawned(uint32_t actor,uint32_t c){
 if(pointer(actor) && U16(actor)==0x17e && U16(actor+0x1c)==0)SS->sun_effect=actor;
 SongEvent e;
 if(pointer(actor) && U16(actor)==0x8c && U16(actor+0x1c)==0xf && U16(c+0x2b7e)==2 &&
    base(&e,c,MP_SONG_WARP,U16(c+0x2b7c)))emit(&e);
}
void song_sun_before(uint32_t actor,uint32_t c){(void)actor;(void)c;SS->sun_before=U16(0x588f08);}
void song_sun_after(uint32_t actor,uint32_t c){
 if(actor==SS->sun_effect && !U32(actor+0x13c))SS->sun_effect=0;
 if(actor==SS->remote_sun){if(!U32(actor+0x13c))SS->remote_sun=0;return;}
 SongEvent e;
 if(!SS->sun_before && U16(0x588f08)==1 && base(&e,c,MP_SONG_SUN,9)){
  e.action=(uint16_t)(e.time-0x4555u)<0x7aadu?0:1;emit(&e);
 }
}
static uint32_t flag(uint32_t c,uint32_t n){return ((uint32_t(*)(uint32_t,uint32_t))0x36e864)(c,n);}
static uint32_t actor_value(uint32_t a,uint32_t c,uint32_t kind){
 if(kind==5){const SongNpc*n=npc_spec(a);return n && U32(a+n->offset)==n->done;}
 if(kind==1)return flag(c,(U16(a+0x1c)&0x3fff)>>8)!=0;
 if(kind==4)return U8(a+0x1cf)?(flag(c,U16(a+0x1c)&0x3f)!=0):(U16(a+0x1c)>>15);
 return U32(a+0x1a4);
}
void song_actor_before(uint32_t a,uint32_t c,uint32_t kind){
 SS->actor_valid=0;if(!pointer(a)||!pointer(c))return;
 const SongNpc*n=kind==5?npc_spec(a):0;
 uint32_t song=kind==4?10:kind==5?(n?n->song:99):U16(c+0x2b82);
 if(kind==5 && (!n || U32(a+n->offset)!=n->listen || U16(c+0x2b7e)!=3 ||
    U16(c+0x2b82)!=n->song || (n->id==0x16d && (U16(0x588844)&0x400u))))return;
 if(kind==1 && (U8(a+0x201)&1)==0)return;
 if((kind==2 || kind==3) && U16(c+0x2b7e)!=3)return;
 if(kind==4 && (int16_t)U16(a+0x1c4)>0)return;
 SongEvent*e=&SS->actor_event;if(!base(e,c,MP_SONG_ACTOR,song))return;
 e->action=kind;e->target_id=U16(a);e->target_params=U16(a+0x1c)&(kind==4?0x7fff:0xffff);e->target_variant=U8(a+3);
 for(unsigned i=0;i<3;i++)e->target_home[i]=U32(a+8+4*i);
 if(kind==5)e->target_flag=1;
 SS->actor_before=actor_value(a,c,kind);SS->actor_ptr=a;SS->actor_valid=mp_song_valid(e);
}
void song_actor_after(uint32_t a,uint32_t c){
 if(!SS->actor_valid||a!=SS->actor_ptr||SS->replaying)return;
 SS->actor_valid=0;SongEvent*e=&SS->actor_event;uint32_t value=actor_value(a,c,e->action);
 if(value!=SS->actor_before){e->target_flag=(e->action==2||e->action==3)?0:value;emit(e);}
}
static uint32_t find_actor(uint32_t c,const SongEvent*e){
 for(unsigned cat=0;cat<12;cat++){
  uint32_t list=c+0x2098+cat*8,p=U32(list+4),n=U32(list);if(n>256)continue;
  for(unsigned i=0;i<n&&pointer(p);i++,p=U32(p+0x130)){
   if(U16(p)!=e->target_id||U8(p+3)!=e->target_variant||
      (U16(p+0x1c)&(e->action==4?0x7fff:0xffff))!=e->target_params||!U32(p+0x13c))continue;
   unsigned j;for(j=0;j<3;j++)if(U32(p+8+4*j)!=e->target_home[j])break;
   if(j==3)return p;
  }
 }
 return 0;
}
extern uint32_t song_spawn_native(uint32_t,uint32_t,uint32_t);
static uint32_t spawn(uint32_t c,uint32_t id,uint32_t params){return song_spawn_native(c,id,params);}
extern void song_native_warp(uint32_t,uint32_t);
static uint32_t force_block(uint32_t a,uint32_t c){(void)a;(void)c;return 1;}
static int replay(uint32_t c,uint32_t p,const SongEvent*e){
 if(!mp_song_valid(e)||!mp_song_selected(SH->selection,e->song))return 2;
 if((e->kind==MP_SONG_ACTOR||e->kind==MP_SONG_AMBIENT) &&
    (U16(c+0x104)!=e->scene||U8(c+0x4c30)!=e->room||U32(0x58795c)!=e->form))return 2;
 if(!mp_gameplay_now(c,p)||song_sync_busy())return 0;
 SS->replaying=1;int result=1;
 if(e->kind==MP_SONG_WARP){
  U16(c+0x2b7c)=(uint16_t)e->song;U16(c+0x2b82)=(uint16_t)e->song;U16(c+0x2b7e)=2;
  /* Enter the pinned native post-YES branch, including native Player action. */
  song_native_warp(p,c);
 }else if(e->kind==MP_SONG_SUN){
  uint32_t day=(uint16_t)(U16(0x587964)-0x4555u)<0x7aadu;
  if(day==e->action)result=2;
  else {SS->remote_sun=spawn(c,0x17e,0);if(!SS->remote_sun)result=2;}
 }else if(e->kind==MP_SONG_AMBIENT){
  /* Exact native effect table, verified against the ROM below at build time. */
  uint32_t id=U16(0x5349ba+e->song*2),params=U16(0x5349c8+e->song*2);
  if(!spawn(c,id,params))result=2;
  if(e->song==7)U16(U32(0x51b2f4)+0x5be)=1;
 }else if(e->kind==MP_SONG_ACTOR){
  uint32_t a=find_actor(c,e);
  if(!a)result=2;
  else if(e->action==1){
   if(actor_value(a,c,1))result=2;
   else if(U32(a+0x1fc)!=0x3e339c)result=0;
   else {
    uint32_t distance=U32(a+0x98);uint8_t phase=U8(a+0x201);uint16_t mode=U16(c+0x2b7e),song=U16(c+0x2b82);
    U32(a+0x98)=0;U8(a+0x201)=1;U16(c+0x2b7e)=4;U16(c+0x2b82)=(uint16_t)e->song;
    ((void(*)(uint32_t,uint32_t))0x3e339c)(a,c);
    U32(a+0x98)=distance;U8(a+0x201)=phase;U16(c+0x2b7e)=mode;U16(c+0x2b82)=song;
   }
  }else if(e->action==2||e->action==3){
   uint32_t fn=e->action==2?0x274acc:0x288e3c,ready=e->action==2?0x274900:U32(0x28900c);
   int16_t index=(int16_t)U16(a+0x1ac);
   if((index>=0&&flag(c,(uint32_t)index)) || (U32(a+0x1a4)!=ready&&U32(a+0x1a4)!=fn))result=2;
   else {
    uint16_t mode=U16(c+0x2b7e);U16(c+0x2b7e)=3;
    ((void(*)(uint32_t,uint32_t))fn)(a,c);U16(c+0x2b7e)=mode;
   }
  }else if(e->action==5){
   const SongNpc*n=npc_spec(a);
   uint32_t action=n?U32(a+n->offset):0;
   if(!n || n->song!=e->song)result=2;
   else if((n->id==0x16d && (U16(0x588844)&0x400u)) ||
           (n->id!=0x16d && action==n->done))result=2;
   else if(action!=n->idle && action!=n->listen)result=2;
   else if(n->id==0x16d && U16(a+0x450)!=0)result=0;
   else {
    uint8_t talk=U8(a+0x114);
    U16(c+0x2b7c)=(uint16_t)n->song;U16(c+0x2b82)=(uint16_t)n->song;U16(c+0x2b7e)=3;
    U8(a+0x114)=1;
    ((void(*)(uint32_t,uint32_t))(uintptr_t)n->listen)(a,c);
    U8(a+0x114)=talk;
    /* Some listeners start a cutscene themselves. Others offer a conversation;
     * enter the same native Player lifecycle so it opens without another input. */
    if(n->text){
     U16(a+0x116)=U16(p+0x116)=(uint16_t)n->text;U32(p+0x172c)=a;
     U32(a+4)|=0x100u;U32(p+4)|=0x100u;
     ((void(*)(uint32_t,uint32_t))0x4bee00)(c,p);
    }
   }
  }else {
   if(actor_value(a,c,4)==e->target_flag)result=2;
   else if((int16_t)U16(a+0x1c4)>0)result=0;
   else {
    uint32_t fn=U32(a+0x1bc),old=U32(a+0x1c0);
    if(fn!=0x3f74a0&&fn!=0x1cf11c&&fn!=0x1a2864)result=2;
    else {U32(a+0x1c0)=(uint32_t)(uintptr_t)force_block;((void(*)(uint32_t,uint32_t))fn)(a,c);U32(a+0x1c0)=old;}
   }
  }
 }
 SS->replaying=0;return result;
}
int song_sync_busy(void){return SS->sun_effect!=0 || U16(0x588f08)!=0;}
void song_sync_tick(uint32_t c,uint32_t p){
 if(!pointer(c)||!pointer(p))return;
 if(SS->context!=c || SS->scene!=U16(c+0x104) || SS->player!=p){SS->remote_sun=SS->sun_effect=0;SS->context=c;SS->scene=U16(c+0x104);SS->player=p;}

 if(SB->enabled!=1){SB->incoming_read=SB->incoming_write;return;}
 uint32_t r=SB->incoming_read,w=SB->incoming_write;mr_config_fence();
 if(w-r>MP_SONG_CAPACITY||r==w)return;
 ReceivedSongEvent e;mr_copy_words(&e,(const void*)&SB->incoming[r%MP_SONG_CAPACITY],sizeof(e));mr_config_fence();
 int result=replay(c,p,&e.event);
 if(result){SB->last_kind=e.event.kind;SB->last_result=(uint32_t)result;if(result==1)SB->applied++;else SB->ignored++;mr_config_fence();SB->incoming_read=r+1;}
}
