#ifndef MP_SONG_CATALOG_H
#define MP_SONG_CATALOG_H
#include <stdint.h>
#define MP_SONG_COUNT 13u
#define MP_SONG_ALL ((1u<<MP_SONG_COUNT)-1u)
/* Conversations, horse calls and the scarecrow stay local by default. */
#define MP_SONG_DEFAULT (MP_SONG_ALL & ~((1u<<6)|(1u<<7)|(1u<<12)))
static inline int mp_song_selection_valid(uint32_t mask){return !(mask&~MP_SONG_ALL);}
static inline int mp_song_selected(uint32_t mask,uint32_t song){
 return mp_song_selection_valid(mask)&&song<MP_SONG_COUNT&&(mask&(1u<<song))!=0;
}
#ifdef __cplusplus
struct SongChoice {uint32_t id;const char*key;const char*name;};
static constexpr SongChoice mp_song_catalog[]={
 {0,"minuet","Menuet des Bois"},{1,"bolero","Bolero du Feu"},
 {2,"serenade","Serenade de l'Eau"},{3,"requiem","Requiem des Esprits"},
 {4,"nocturne","Nocturne de l'Ombre"},{5,"prelude","Prelude de la Lumiere"},
 {6,"saria","Chant de Saria"},{7,"epona","Chant d'Epona"},
 {8,"lullaby","Berceuse de Zelda"},{9,"sun","Chant du Soleil"},
 {10,"time","Chant du Temps"},{11,"storms","Chant des Tempetes"},
 {12,"scarecrow","Chant de l'Epouvantail"}
};
static_assert(sizeof(mp_song_catalog)/sizeof(*mp_song_catalog)==MP_SONG_COUNT);
#endif
#endif
