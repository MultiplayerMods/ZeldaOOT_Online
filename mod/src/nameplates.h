#ifndef OOT_NAMEPLATES_H
#define OOT_NAMEPLATES_H
#include "game_data/protocol.h"
void nameplates_init(void);
void nameplates_remove(unsigned slot);
void nameplates_draw(unsigned slot,uint32_t player,uint32_t context,const PoseChannel *pose);
#endif
