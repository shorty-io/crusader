#ifndef _GAME_H
#define _GAME_H
#include <exec/types.h>

static const int PADDLE_X_OFFSET_VERTICAL_LEFT = 115;
static const int PADDLE_X_OFFSET_HORIZONTAL_LEFT = 95;
static const int PADDLE_Y_OFFSET_HORIZONTAL_TOP = 81;
static const int PADDLE_Y_OFFSET_VERTICAL_TOP = 64;
static const int PADDLE_X_OFFSET_HORIZONTAL_RIGHT = 201;
static const int PADDLE_X_OFFSET_VERTICAL_RIGHT = 190;
static const int PADDLES_Y_OFFSET_VERTICAL_BOTTOM = 75;
static const int PADDLES_Y_OFFSET_HORIZONTAL_BOTTOM = 100;

extern short roundNo;
extern BOOL demoModeActive;
extern BOOL demoOver;

void checkRoundOver();
void whichDirection();
void roundWon();
void gameOver();
void inputScore(short entry);
void exitGame(void);
void resetGame();

#endif
