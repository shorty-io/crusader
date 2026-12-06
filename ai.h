#ifndef _AI_H_
#define _AI_H_

/**
 * ============================================================================
 *  Crusader - Computer opponent ("AI") for the castle paddles
 * ============================================================================
 *
 * The AI does not move paddles directly. Each frame it produces a *virtual
 * joystick state* (the same BYTE bitmask a real joystick would deliver, see
 * joystick.h). The rest of the game treats it exactly like human input:
 *
 *   castle.c  movePaddle()  -> castle->joyState = computerMoveXxx();
 *                           -> calculatePaddlePosition() applies LEFT/RIGHT
 *   crusader.c Holdball()   -> FIRE held   = keep the caught ball
 *                              FIRE released = shoot; LEFT/RIGHT/none select
 *                              the shot direction
 *   crusader.c throwBomb()  -> reads aiBombRequest[] in the release frame
 *
 * Paddle movement model (important for understanding the AI):
 *   Every paddle runs along an L-shaped rail around its castle. The position
 *   on that rail is the scalar castle->axises.pos (0 .. axises.length).
 *   Pressing RIGHT always increases pos, LEFT always decreases it. At
 *   pos == axises.edge the rail turns the corner between the horizontal and
 *   the vertical arm. Because of this, the AI works in "rail positions":
 *   it converts any screen coordinate it wants to reach into a target pos
 *   and then simply presses RIGHT or LEFT until it gets there.
 *
 * See ai.c for the decision pipeline and the tuning constants.
 */

#include <exec/types.h>

/**
 * Difficulty value: number of frames an AI castle may "stall" while holding a
 * ball (a held ball keeps damaging the castle it points at, see eatCastle()).
 * Raised by game.c after every won round.
 */
extern short level;

/**
 * Bomb throw requests, indexed by castle number (CASTLE_LOWER_LEFT ..
 * CASTLE_UPPER_RIGHT). Set to TRUE by the AI in the frame in which it
 * releases a ball and wants that ball to be a bomb. Cleared again on the
 * next AI update of that castle.
 */
extern BOOL aiBombRequest[4];

/**
 * Generic entry point: computes the virtual joystick state for any castle.
 * Returns 0 for destroyed castles.
 */
BYTE computerMove(short castleNum);

/* Convenience wrappers used by castle.c (one per computer InputType). */
BYTE computerMoveLowerLeft(void);
BYTE computerMoveLowerRight(void);
BYTE computerMoveUpperLeft(void);
BYTE computerMoveUpperRight(void);

/**
 * Resets the per-round AI state (coordinated tactics, stall timers, bomb
 * requests). Must be called at the start of every round. Does NOT touch
 * the difficulty ('level').
 */
void resetAI(void);

/**
 * Resets the difficulty ('level') to its starting value.
 * Must be called when a new game starts (e.g. after game over).
 */
void resetAIDifficulty(void);

#endif /* _AI_H_ */
