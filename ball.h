#ifndef _BALL_H
#define _BALL_H

#include <exec/types.h>
#include <graphics/sprite.h>
#include <graphics/rastport.h>
#include "tiles.h"

#define BALLSPEED 2
#define NUMBER_OF_BALL_ANIMATIONS 12
#define NUMBER_OF_BOMB_ANIMATIONS 8
#define BOMB_ANIMATION_DELAY 2
#define NUMBER_OF_CYCLONE_ANIMATIONS 8
#define CYCLONE_ANIMATION_DELAY 2
#define NUMBER_OF_HIT_ANIMATIONS 6
#define BALL_WIDTH 32
#define BALL_HEIGHT 32
#define BALL_EXPLOSION_TIME 30
#define BALL_ANIMATION_DELAY 2
typedef enum BallDirection {DIR_UP, DIR_UP_RIGHT, DIR_RIGHT, DIR_DOWN_RIGHT, DIR_DOWN, DIR_DOWN_LEFT, DIR_LEFT, DIR_UP_LEFT, EMPTY} BallDirection;
extern short ballinplay;

struct FireballHeadOffset {
	BYTE x;
	BYTE y;
};
extern const struct FireballHeadOffset fireballHeadCenter[8];

struct Ball {
	short posX;
	short posY;
	short velocityX;
	short velocityY;
	short lastVelocityX;
	short lastVelocityY;
	short collisionDelay;
	short stoneexplosion;
	short hold;
	short holdold;
	short release;
	short bombflag;
	short aniCounter;
	short aniDelayCounter;
	short bombAniCounter;
	short cycloneAniCounter;
	short collisionMask1;
	short collisionMask2;
	short colorRegisterStart;
	Tile *hitTile;
	struct NativeBob *bob;
	UBYTE *chipImage;
	const UBYTE *currentSourceImage;
	UBYTE *ballUp[NUMBER_OF_BALL_ANIMATIONS];
	UBYTE *ballUpRight[NUMBER_OF_BALL_ANIMATIONS];
	UBYTE *ballRight[NUMBER_OF_BALL_ANIMATIONS];
	UBYTE *ballDownRight[NUMBER_OF_BALL_ANIMATIONS];
	UBYTE *ballDown[NUMBER_OF_BALL_ANIMATIONS];
	UBYTE *ballDownLeft[NUMBER_OF_BALL_ANIMATIONS];
	UBYTE *ballLeft[NUMBER_OF_BALL_ANIMATIONS];
	UBYTE *ballUpLeft[NUMBER_OF_BALL_ANIMATIONS];
	UBYTE *bomb[NUMBER_OF_BOMB_ANIMATIONS];
	UBYTE *cyclone[NUMBER_OF_CYCLONE_ANIMATIONS];
	UBYTE *hit[NUMBER_OF_HIT_ANIMATIONS];
	UBYTE *empty;
};

#define NUMBER_OF_BALLS 2

extern struct Ball ball[NUMBER_OF_BALLS];

void startBombanimation(struct Ball *ball);
BOOL ballHoldByCastle(short castle);
void boundaryReflect(struct Ball *ball);
void hitReflect(struct Ball *ball);
void reflectUpwards(struct Ball *ball, short collisionDelay);
void reflectDownwards(struct Ball *ball, short collisionDelay);
void reflectLeftwards(struct Ball *ball, short collisionDelay);
void reflectRightwards(struct Ball *ball, short collisionDelay);
Tile *checkForBackgroundCollision(struct Ball *ball);
Tile *checkForPixelBackgroundCollision(struct Ball *ball);
void rotatebomb(struct Ball *ball);
void changeBallTo(struct Ball *ball, BallDirection direction);
void changeBallToImage(struct Ball *ball, UBYTE *image);
void animateBall(struct Ball *ball);
void setBallPosition(struct Ball *ball);
void setBallPositionTo(struct Ball *ball, short x, short y);
BOOL initBalls(struct BitMap *explosionImage, struct RastPort *rp);
void resetBallBobs();
void closeBalls();
BallDirection getDirectionFromVelocity(short vx, short vy);
BOOL getBallPixelBounds(const struct Ball *ball, WORD *outLeft, WORD *outRight, WORD *outTop, WORD *outBottom);
BOOL checkBallsPixelCollision(const struct Ball *b1, const struct Ball *b2);
void checkBallToBallCollision(void);
void checkArenaBoundaryCollision(struct Ball *ball);

#endif
