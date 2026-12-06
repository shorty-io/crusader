#ifndef _ANIMATION_H
#define _ANIMATION_H
#include <stdio.h>
#include <exec/types.h>
#include <graphics/rastport.h>

#define BIG_EXPLOSION_WIDTH  32
#define BIG_EXPLOSION_HEIGHT 32

#define MAX_ACTIVE_EXPLOSIONS 3

BOOL initAnimation();
void closeAnimation();
void startExplosion(short x, short y, struct RastPort *rp);
void startCastleExplosionSequence(short castleNum);
void showExplosion();
void updateExplosion();
void eraseExplosion(struct RastPort *rp);
void drawExplosion(struct RastPort *rp);
BOOL isExplosionActive();
void showDirection(short direction);

#endif
