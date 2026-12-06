#include "joystick.h"

/* Player 1 uses Port 2 (JOY1DAT / FIR1) so the mouse can stay in Port 1.
 * Player 2 uses Port 1 (JOY0DAT / FIR0).
 */
volatile short *joy = (volatile short *) JOY1DAT_ADDR;
volatile char *cia = (volatile char *) CIAAPRA_ADDR;
volatile short *joy1 = (volatile short *) JOY0DAT_ADDR;
static volatile UWORD *potinp = (volatile UWORD *) POTINP_ADDR;
static volatile UWORD *potgo  = (volatile UWORD *) POTGO_ADDR;

static UBYTE prevMouseX = 0;
static BOOL mouseP1Initialized = FALSE;

void resetMousePlayer1(void) {
	/* Ensure POTGO has pull-up inputs enabled so RMB (bit 10) reads cleanly */
	*potgo = 0xFF00;
	prevMouseX = (UBYTE)(*(volatile UWORD *)JOY0DAT_ADDR & 0xFF);
	mouseP1Initialized = TRUE;
}

/**
 * Reads Port 1 mouse for Player 1:
 *   - Relative X delta from JOY0DAT low byte -> *outDx (signed horizontal step)
 *   - Button 1 (LMB): FIRE (hold ball) when Button 2 is not pressed
 *   - Button 2 (RMB): UP (release with bomb) and overrides LMB hold so pressing
 *     Button 2 while holding Button 1 immediately releases the ball as a bomb.
 */
BYTE readMousePlayer1(WORD *outDx) {
	UBYTE curX = (UBYTE)(*(volatile UWORD *)JOY0DAT_ADDR & 0xFF);
	WORD dx = 0;

	if (!mouseP1Initialized) {
		*potgo = 0xFF00;
		prevMouseX = curX;
		mouseP1Initialized = TRUE;
	} else {
		dx = (WORD)(BYTE)(curX - prevMouseX);
		prevMouseX = curX;
	}

	if (outDx) {
		*outDx = dx;
	}

	BOOL lmbDown = ((*cia & FIR0_MASK) == 0);
	BOOL rmbDown = ((*potinp & RMB0_MASK) == 0);

	BYTE mouseState = 0;
	if (rmbDown) {
		mouseState |= (1UL << UP);
	} else if (lmbDown) {
		mouseState |= (1UL << FIRE);
	}

	return mouseState;
}

BYTE readjoystick1() {
	BYTE joyState = 0;

	if((*joy>>1^*joy)&1) {
		joyState |= 1UL <<  DOWN;
	}
	if (*joy & 2) {
		joyState |= 1UL << RIGHT;
	}
	if (*joy & 512) {
		joyState |= 1UL << LEFT;
	}
	if((*joy >> 1 ^ *joy) & 256) {
		joyState |= 1UL << UP;
	}
	if (!(*cia & FIR1_MASK)) {
			joyState |= 1UL << FIRE;
	}

	return joyState;
}

BYTE readjoystick2() {
	BYTE joyState = 0;

	if((*joy1>>1^*joy1)&1) {
		joyState |= 1UL <<  DOWN;
	}
	if (*joy1 & 2) {
		joyState |= 1UL << RIGHT;
	}
	if (*joy1 & 512) {
		joyState |= 1UL << LEFT;
	}
	if((*joy1 >> 1 ^ *joy1) & 256) {
		joyState |= 1UL << UP;
	}
	if (!(*cia & FIR0_MASK)) {
			joyState |= 1UL << FIRE;
	}
	return joyState;
}

BOOL rightPressed(BYTE joyState) {
	return (joyState >> RIGHT) & 1U;
}

BOOL leftPressed(BYTE joyState) {
	return (joyState >> LEFT) & 1U;
}

BOOL upPressed(BYTE joyState) {
	return (joyState >> UP) & 1U;
}

BOOL downPressed(BYTE joyState) {
	return (joyState >> DOWN) & 1U;
}

BOOL firePressed(BYTE joyState) {
	return (joyState >> FIRE) & 1U;
}

BYTE pressFire(BYTE currentState) {
	currentState |= 1UL << FIRE;
	return currentState;
}

BYTE clearFire(BYTE currentState) {
	currentState &= ~(1UL << FIRE);
	return currentState;
}
BYTE pressRight(BYTE currentState) {
	currentState |= 1UL << RIGHT;
	return currentState;
}
BYTE pressLeft(BYTE currentState) {
	currentState |= 1UL << LEFT;
	return currentState;
}
