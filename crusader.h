#ifndef _CRUSADER_H
#define _CRUSADER_H
#include <graphics/sprite.h>
#include "castle.h"
#include "ball.h"


extern struct Ball ball[NUMBER_OF_BALLS];
extern struct Castle castles[4];

void resetGame();
void moveBall(struct Ball* ball, BOOL readCollisionRegister);
void Holdball(struct Ball* ball);
void throwBomb(struct Ball* ball);
BOOL initFPSTimer(void);
void closeFPSTimer(void);
void resetFPSTracker(void);
void checkFPSToggle(void);
void eraseFPS(struct RastPort *rp);
void drawFPS(struct RastPort *rp);
void restoreWorkingDir(void);

#endif
