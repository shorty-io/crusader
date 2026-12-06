#ifndef _SPRITE_H
#define _SPRITE_H
#include <exec/types.h>

#define ARROW_DIR_DOWN        0
#define ARROW_DIR_UP          1
#define ARROW_DIR_RIGHT       2
#define ARROW_DIR_LEFT        3
#define ARROW_DIR_DOWN_LEFT   4
#define ARROW_DIR_UP_LEFT     5
#define ARROW_DIR_DOWN_RIGHT  6
#define ARROW_DIR_UP_RIGHT    7

BOOL initSprites();
void closeSprites();
void setPaddleBiome(int biome);

void initDamageArrows();
void closeDamageArrows();
void updateDamageArrows();
void hideAllDamageArrows();

void triggerCastleDebris(short castleNum, short phase);
void spawnShockwaveShrapnel(short castleNum, WORD tileX, WORD tileY, WORD originX, WORD originY);
void updateCastleDebris(void);
void hideCastleDebris(void);
BOOL isCastleDebrisActive(void);

#endif
