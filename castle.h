#ifndef _CASTLE_H
#define _CASTLE_H
#include <exec/types.h>
#include <proto/graphics.h>
#include <graphics/rastport.h>
#include "system.h"
#include "ball.h"
#include "tiles.h"

#define CASTLE_LOWER_LEFT 0
#define CASTLE_LOWER_RIGHT 1
#define CASTLE_UPPER_LEFT 2
#define CASTLE_UPPER_RIGHT 3
#define CASTLE_NONE 99

typedef enum INPUTTYPE {Joystick1 = 1,
						Joystick2 = 2,
						Computer2 = 3,
						Computer3 = 4,
						Computer4 = 5,
						Paddle1 = 6,
						Paddle2 = 7,
						Paddle3 = 8,
						Paddle4 = 9,
						Computer1 = 10} InputType;

typedef enum AXIS { Horizontal = 1, Vertical = 2 } PaddleAxis;

struct Axises {
	short length;
	short pos;
	short edge;
	short xOffset;
	short yOffset;
	short xAxis;
	short yAxis;
};



struct Castle {
	short posX;
	short posY;
	InputType inputType;
	BYTE joyState;
	BOOL isDestroyed;
	PaddleAxis actualAxis;
	PaddleAxis lastDrawnAxis[2];
	UBYTE *lastDrawnImage[2];
	struct Axises axises;
	struct Box innerSanctum;
	BOOL skullIsShown;
	short remainingBombs;
	short eatSubTimer;
	struct NativeBob *bob;
	UBYTE *paddleHorizontal;
	UBYTE *paddleVertical;
	UBYTE *skull;
	UBYTE *empty;
};

extern struct Castle castles[4];
extern BOOL pixelPerfectCollision;

void movePaddle(struct Castle *castle);
void calculatePaddlePosition(struct Castle *castle);
short checkPaddleCollision(struct Ball *ball);
BOOL checkPaddlePixelCollision(const struct Ball *ball, short castleIdx);
BOOL isBallFromInsideCastle(const struct Ball *ball, short castleIdx);
void paddleReflect(struct Ball *ball, short castleNr);
void paddleHorizontal(struct Ball *ball);
void eatCastle(struct Ball *ball);
void drawCastleExplosion(long explx, long exply, struct RastPort *rp);
void demolishCastleStage(short castleNum, short stage);
void demolishCastleSanctum(short castleNum);
short demolishCastleAtRadius(short castleNum, WORD radius, WORD *outPopX, WORD *outPopY, short maxPops);
void clearCastleWalls(short castleNum);
void castleDestroyed(short castleNum, struct RastPort *rp);
void breakStone(struct Ball *ball, Tile *tile);
void isAnyCastleDestroyed(struct Ball *ball, struct RastPort *rp);
Tile *checkDamageVertical(struct Ball *ball, int increment);
Tile *checkDamageHorizontal(struct Ball *ball, int increment);
Tile *findTargetDamageTile(struct Ball *ball, short castleNum, int *outDir);
void drawInnerSanctum(short castleNum, struct RastPort *rp);
void restoreSanctumFloor(short castleNum, struct RastPort *rp);
void drawAllInnerSanctums(struct RastPort *rp);
void drawBurnedSanctum(short castleNum, struct RastPort *rp);
void drawBombCounter(short castleNum, struct RastPort *rp);
void eraseBombIcon(short castleNum, short bombIndex);
void drawHelmetToRastPort(struct RastPort *rp, const UWORD *planarData, WORD startX, WORD startY);

#endif
