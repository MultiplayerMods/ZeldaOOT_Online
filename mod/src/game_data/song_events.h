#ifndef MP_SONG_EVENTS_H
#define MP_SONG_EVENTS_H
#include <stdint.h>
#define MP_SONG_WARP 1u
#define MP_SONG_SUN 2u
#define MP_SONG_ACTOR 5u
#define MP_SONG_AMBIENT 6u
#define MP_SONG_CAPACITY 16u
/* Stable values only. No native address ever crosses the bus or network. */
typedef struct {
 uint32_t kind,song,scene,room,form,action,day,time;
 uint32_t target_id,target_params,target_home[3],target_variant,target_flag;
} SongEvent;
typedef struct {
 uint32_t peer_lo,peer_hi,sequence;
 SongEvent event;
} ReceivedSongEvent;
typedef struct {
 uint32_t enabled,origin_lo,origin_hi;
 uint32_t outgoing_write,outgoing_read,incoming_write,incoming_read;
 SongEvent outgoing[MP_SONG_CAPACITY];
 ReceivedSongEvent incoming[MP_SONG_CAPACITY];
 uint32_t cycle_seq,cycle[3],applied,ignored,overflow,last_kind,last_result;
} SongEventBus;
static inline int mp_song_valid(const SongEvent *e) {
 if(e->scene>=0x80 || e->room>255 || e->form>1 || e->day>1 || e->song>12)return 0;
 switch(e->kind) {
 case MP_SONG_WARP:return e->song<=5;
 case MP_SONG_SUN:return e->song==9 && e->time<=65535 && e->action<=1;
 case MP_SONG_ACTOR:
  if(e->target_params>65535 || e->target_variant>255)return 0;
  for(unsigned i=0;i<3;i++)if((e->target_home[i]&0x7f800000u)==0x7f800000u)return 0;
  if(e->action==1)return e->target_id==0x1b9 && e->song>=6 && e->song<=11;
  if(e->action==2 || e->action==3)return e->target_id==0x12e && e->song>=6 && e->song<=12;
  if(e->action==5 && e->target_flag==1) {
   if(e->target_id==0x16d)return e->song==6 && e->scene==0x5b;
   if(e->target_id==0x98)return e->song==6;
   if(e->target_id==0xd9)return e->song==7;
   if(e->target_id==0x115)return e->song==6 && e->target_params==0;
   return 0;
  }
  return e->action==4 && e->target_id==0x1d1 && e->song==10 && e->target_flag<=1;
 case MP_SONG_AMBIENT:return e->song>=6 && e->song<=12 && e->song!=9;
 default:return 0;
 }
}
#endif
