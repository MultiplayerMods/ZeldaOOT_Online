#ifndef MP_ENEMY_CATALOG_H
#define MP_ENEMY_CATALOG_H
#include <zelda3ds/enemy_type.h>
/* Stable explicit choice indices. Only actual combat creatures; no collider
 * proxies, projectiles, spawners, pickups, traps, shopkeepers or cutscene actors. */
#define MP_ENEMY_CATALOG_VERSION 2u
static const EnemyType mp_enemy_catalog[]={
 {0x002,0,0,0,"stalfos","Stalfos (squelettes en armure)","Rencontres et portes parfois scriptees"},
 {0x00d,1,0,0,"poe","Poe (fantomes a lanterne)","Certaines variantes sont liees a des dialogues"},
 {0x00e,2,0,1,"octorok","Octorok (poulpes cracheurs de pierres)",""},
 {0x011,3,0,1,"wallmaster","Wallmaster (mains tombant du plafond)",""},
 {0x012,4,0,1,"dodongo","Dodongo (lezards cracheurs de feu)",""},
 {0x013,5,0,1,"keese","Keese (chauves-souris)",""},
 {0x01b,6,0,1,"tektite","Tektite (creatures sauteuses a quatre pattes)",""},
 {0x01c,7,0,0,"leever","Leever (creatures surgissant du sable)","Apparitions dynamiques"},
 {0x01d,8,0,1,"peahat","Peahat (plantes volantes a pales)",""},
 {0x025,9,0,0,"lizalfos","Lizalfos / Dinolfos (guerriers lezards)","Combats parfois lies a la progression"},
 {0x02b,10,0,0,"gohma_larva","Larves de Gohma (petites creatures a oeil unique)","Liees au combat de Gohma"},
 {0x02d,11,0,1,"shabom","Shabom (bulles flottantes)",""},
 {0x02f,12,0,1,"baby_dodongo","Dodongo junior (petits lezards explosifs)",""},
 {0x034,13,0,1,"biri","Biri (petites meduses electriques)",""},
 {0x035,14,0,0,"tailpasaran","Tailpasaran (vers electriques segmentes)","Ennemi compose de plusieurs segments"},
 {0x037,15,0,1,"skulltula","Skulltula (grosses araignees suspendues)",""},
 {0x038,16,0,1,"torch_slug","Limace de feu (limaces rampantes enflammees)",""},
 {0x03a,17,0,1,"stinger_floor","Stinger (raies surgissant du sol)",""},
 {0x04b,18,0,1,"moblin","Moblin (grands gardes a lance ou massue)",""},
 {0x054,19,0,1,"armos","Armos (statues de pierre animees)",""},
 {0x055,20,0,1,"deku_baba","Deku Baba (plantes carnivores)",""},
 {0x060,21,0,0,"mad_scrub","Peste Mojo agressive (vegetaux cracheurs de noix)","Retraite et interactions particulieres"},
 {0x063,22,0,0,"bari","Bari (grosses meduses electriques)","Division en Biri a la mort"},
 {0x069,23,0,1,"bubble","Bubble (cranes volants)",""},
 {0x08a,24,0,1,"beamos","Beamos (tourelles a rayon laser)",""},
 {0x08e,25,0,0,"floormaster","Floormaster (mains rampantes)","Division en plusieurs mains"},
 {0x090,26,0,1,"redead","Redead / Gibdo (morts-vivants et momies)",""},
 {0x095,28,0,1,"skullwalltula","Skullwalltula (araignees murales non dorees)","Les Skulltulas d'or sont exclues"},
 {0x0c5,31,0,1,"shell_blade","Coquillage tranchant (coquillages aux machoires dentees)",""},
 {0x0c7,33,0,1,"withered_baba","Deku Baba dessechee (plantes carnivores fletries)",""},
 {0x0dd,34,0,1,"like_like","Like Like (tubes vivants avalant l'equipement)",""},
 {0x0e0,35,0,0,"anubis","Anubis (creatures flottantes a tete de chacal)","Mecanisme d'enigme et vulnerabilite au feu"},
 {0x0ec,36,0,1,"spike","Spike (boules herissees de pointes)",""},
 {0x121,38,0,1,"freezard","Freezard (creatures de glace au souffle givrant)",""},
 {0x175,39,0,0,"field_poe","Poe de la plaine (fantomes a lanterne de la plaine)","Variantes et captures particulieres"},
 {0x18c,40,0,1,"stinger_water","Stinger (raies aquatiques)",""},
 {0x197,41,0,0,"gerudo_fighter","Guerriere Gerudo (combattantes aux deux sabres)","Defaite liee a la liberation des prisonniers"},
 {0x1af,42,0,1,"wolfos","Wolfos (loups)",""},
 {0x1b0,43,0,0,"stalchild","Stalchild (petits squelettes)","Apparitions dynamiques dans la plaine"},
 {0x1c0,44,0,1,"guay","Guay (corbeaux)",""},
 {0x027,45,1,0,"king_dodongo","King Dodongo (lezard geant cracheur de feu)","Boss : progression et cinematiques"},
 {0x028,46,1,0,"gohma","Gohma (araignee geante a oeil unique)","Boss : progression et cinematiques"},
 {0x052,47,1,0,"phantom_ganon","Ganon spectral (cavalier spectral du Temple de la Foret)","Boss : progression et cinematiques"},
 {0x0ba,48,1,0,"barinade","Barinade (meduse geante du ventre de Jabu-Jabu)","Boss : vie du corps en phase finale ; objectifs initiaux locaux"},
 {0x096,49,1,0,"volvagia","Volvagia (dragon de feu du Temple du Feu)","Boss : tete et corps partagent la meme vie"},
 {0x0c4,50,1,0,"morpha","Morpha (noyau aquatique du Temple de l'Eau)","Boss : seuls les PV du noyau sont partages"},
 {0x0e9,51,1,0,"bongo_bongo","Bongo Bongo (esprit geant aux deux mains)","Boss : seuls les PV de la tete sont partages"},
 {0x0dc,52,1,0,"twinrova","Twinrova (sorcieres de glace et de feu)","Boss : fusion et cinematiques natives"},
 {0x0e8,53,1,0,"ganondorf","Ganondorf (roi Gerudo dans sa tour)","Boss : progression et cinematiques"},
 {0x17a,54,1,0,"ganon","Ganon (forme bestiale du combat final)","Boss : recuperation de l'epee et coup final natifs"},
};
#define MP_ENEMY_CHOICES 56u
#define MP_ENEMY_CATALOG_COUNT (sizeof(mp_enemy_catalog)/sizeof(mp_enemy_catalog[0]))
#include <zelda3ds/enemy_choices.h>
/* A displayed choice always has a native health/death adapter. The sparse
 * indices are reserved for future phase-based encounters without moving keys. */
static inline int mp_enemy_supported(uint32_t type) {return mp_enemy_type(type)!=0;}
static inline int mp_enemy_variant_allowed(uint32_t type,uint32_t params) {
    if(!mp_enemy_supported(type))return 0;
    if(type==0xe && (params&0xffu)!=0)return 0; /* Octorok stones share the actor profile. */
    if(type==0x54 && params==0)return 0; /* inert statue */
    if(type==0x35 && (int16_t)params>=0)return 0; /* only segmented enemy head */
    if(type==0x60 && (params&0xffu)==10)return 0; /* scrub projectile */
    if(type==0x95 && (params&0xe000u))return 0; /* Gold Skulltulas, tokens/progression. */
    if(type==0x2b && (params&0xffffu)>=10)return 0; /* egg/debris variants */
    if(type==0xc4 && params!=0 && params!=0xffff)return 0; /* Morpha core, never tentacles. */
    if(type==0xe9 && params!=0xffff)return 0; /* Bongo Bongo head, never hands. */
    if(type==0xdc && params!=2 && params!=0xffff)return 0; /* owner; init normalizes default to 2 */
    if(type==0xe8 && params!=0 && params!=0xffff)return 0; /* no organ actor or projectiles */
    if(type==0xba && params!=0xffff)return 0; /* Barinade body, never tentacles/jellyfish. */
    return 1;
}
#endif
