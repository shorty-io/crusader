#include <stdlib.h>
#include <proto/dos.h>
#include "game.h"
#include "title.h"
#include "crusader.h"
#include "castle.h"
#include "system.h"
#include "sprite.h"
#include "bob.h"
#include "tiles.h"
#include "animation.h"
#include "sfx.h"
#include "modplayer.h"
#include "scores.h"
#include "ai.h"
#include "copper.h"
#include "joystick.h"
#include "paddle.h"
#include "keyboard_input.h"
#include "debug.h"
#include "dragon_images.h"
#include "kitty_images.h"
#include "helmet_images.h"
#include "gothic_font.h"

extern USHORT initcolortable[];
short roundNo;
BOOL demoModeActive = FALSE;
BOOL demoOver = FALSE;

static void drawGothicCentered(struct RastPort *rp, WORD y, const char *str, UBYTE fgPen, UBYTE bgPen) {
	if (!str) return;
	WORD len = strlen(str);
	WORD textWidth = len * GOTHIC_FONT_WIDTH;
	WORD startX = (resolutionX - textWidth) / 2;
	drawGothicLine(rp, startX, y, str, fgPen, bgPen);
}

static WORD attentionTextX = 0;
static WORD attentionTextY = 0;
static WORD attentionTextW = 0;

static void drawAttentionTwoBallsTo(struct RastPort *rp) {
	if (roundNo <= 2 || !rp) return;
	const char *text = "ATTENTION TWO BALLS";
	attentionTextW = strlen(text) * GOTHIC_FONT_WIDTH;
	attentionTextX = (resolutionX - attentionTextW) / 2;
	attentionTextY = (resolutionY / 2) + 48;

	/* 1. Subtle 1-pixel drop shadow in black (pen 3) rendered transparently directly over playground */
	drawGothicLine(rp, attentionTextX + 1, attentionTextY + 1, text, 3, GOTHIC_TRANSPARENT);

	/* 2. Main text in Bright Gold (pen 18) rendered transparently directly over playground */
	drawGothicLine(rp, attentionTextX, attentionTextY, text, 18, GOTHIC_TRANSPARENT);
}

static void eraseAttentionTwoBallsFrom(struct RastPort *rp) {
	if (!rp || attentionTextW <= 0) return;
	restoreTilesArea(attentionTextX, attentionTextY, attentionTextW + 2, 10, rp);
}

/**
 * Draws a Gothic double-bevel frame with corner cross/skull pips.
 */
static void drawGothicBevelFrame(struct RastPort *rp, UBYTE outerPen, UBYTE innerPen, UBYTE cornerPen, UBYTE cornerCenterPen) {
	if (!rp) return;
	WORD w = resolutionX;
	WORD h = resolutionY;

	/* Outer border */
	SetAPen(rp, outerPen);
	Move(rp, 4, 3);
	Draw(rp, w - 5, 3);
	Draw(rp, w - 5, h - 4);
	Draw(rp, 4, h - 4);
	Draw(rp, 4, 3);

	/* Inner border */
	SetAPen(rp, innerPen);
	Move(rp, 6, 5);
	Draw(rp, w - 7, 5);
	Draw(rp, w - 7, h - 6);
	Draw(rp, 6, h - 6);
	Draw(rp, 6, 5);

	/* Corner cross pips */
	SetAPen(rp, cornerPen);
	/* Top-Left */
	WritePixel(rp, 5, 4); WritePixel(rp, 5, 3); WritePixel(rp, 5, 5);
	WritePixel(rp, 4, 4); WritePixel(rp, 6, 4);
	/* Top-Right */
	WritePixel(rp, w - 6, 4); WritePixel(rp, w - 6, 3); WritePixel(rp, w - 6, 5);
	WritePixel(rp, w - 7, 4); WritePixel(rp, w - 5, 4);
	/* Bottom-Left */
	WritePixel(rp, 5, h - 5); WritePixel(rp, 5, h - 6); WritePixel(rp, 5, h - 4);
	WritePixel(rp, 4, h - 5); WritePixel(rp, 6, h - 5);
	/* Bottom-Right */
	WritePixel(rp, w - 6, h - 5); WritePixel(rp, w - 6, h - 6); WritePixel(rp, w - 6, h - 4);
	WritePixel(rp, w - 7, h - 5); WritePixel(rp, w - 5, h - 5);

	/* Center pip */
	SetAPen(rp, cornerCenterPen);
	WritePixel(rp, 5, 4);
	WritePixel(rp, w - 6, 4);
	WritePixel(rp, 5, h - 5);
	WritePixel(rp, w - 6, h - 5);
}

/**
 * Draws the ominous Gothic double frame in ember red & crimson for Game Over.
 */
static void drawGameOverGothicFrame(struct RastPort *rp) {
	drawGothicBevelFrame(rp, 24, 28, 17, 24);
}


/**
 * Checks if the game is over.
 */
void checkRoundOver() {
	if (isExplosionActive()) {
		return;
	}
	if (demoModeActive) {
		short alive = 0;
		for (int i = 0; i < 4; i++) {
			if (!castles[i].isDestroyed) {
				alive++;
			}
		}
		if (alive <= 1) {
			demoOver = TRUE;
		}
		return;
	}
	short humanPlayersLeft = 0;
	short computerPlayersLeft = 0;
	for(int i=0;i<4;i++) {
		if(!castles[i].isDestroyed) {
			if(castles[i].inputType == Computer1 ||
			   castles[i].inputType == Computer2 ||
			   castles[i].inputType == Computer3 ||
			   castles[i].inputType == Computer4) {
				computerPlayersLeft++;
			} else {
				humanPlayersLeft++;
			}
		}
	}
	if(humanPlayersLeft == 0) {
		gameOver();
	} else if(computerPlayersLeft == 0 && humanPlayersLeft == 1) {
		roundWon();
	}
}

/* 64-entry sine lookup table scaled to [-64, +64] for smooth integer-only flight curves */
static const BYTE dragonSin64[64] = {
	  0,   6,  12,  19,  24,  30,  36,  41,
	 45,  49,  53,  56,  59,  61,  63,  64,
	 64,  64,  63,  61,  59,  56,  53,  49,
	 45,  41,  36,  30,  24,  19,  12,   6,
	  0,  -6, -12, -19, -24, -30, -36, -41,
	-45, -49, -53, -56, -59, -61, -63, -64,
	-64, -64, -63, -61, -59, -56, -53, -49,
	-45, -41, -36, -30, -24, -19, -12,  -6
};

/**
 * Maps a 2D flight velocity vector (dx, dy) to the nearest 8-way dragon direction (0..7).
 * Uses tan(22.5 deg) ~= 5/12 for pure integer octant classification.
 */
static WORD dragonVecToDir(WORD dx, WORD dy, WORD fallback) {
	WORD ax = (dx < 0) ? -dx : dx;
	WORD ay = (dy < 0) ? -dy : dy;
	if (ax == 0 && ay == 0) {
		return fallback;
	}
	if (ax * 12 < ay * 5) {
		return (dy < 0) ? 0 : 4; /* UP or DOWN */
	}
	if (ay * 12 < ax * 5) {
		return (dx > 0) ? 2 : 6; /* RIGHT or LEFT */
	}
	if (dx > 0) {
		return (dy < 0) ? 1 : 3; /* UP_RIGHT or DOWN_RIGHT */
	}
	return (dy > 0) ? 5 : 7;     /* DOWN_LEFT or UP_LEFT */
}

/* Synced vertical lift bob for the 4-frame full-arc wingbeat (0=upstroke, 1=spread, 2=downstroke, 3=recovery) */
static const WORD dragonFlapBob[DRAGON_NUM_FLAP_FRAMES] = { 2, 0, -2, 0 };

/* 8-way unit direction signs for dragon head/body recoil during fire breathing */
static const BYTE dragonDirStepX[DRAGON_NUM_DIRECTIONS] = {  0,  1,  1,  1,  0, -1, -1, -1 };
static const BYTE dragonDirStepY[DRAGON_NUM_DIRECTIONS] = { -1, -1,  0,  1,  1,  1,  0, -1 };

typedef struct {
	BOOL dragonDrawn[2];
	WORD dragonX[2];
	WORD dragonY[2];
	WORD dragonDir[2];
	WORD dragonFlap[2];
	BOOL flameDrawn[2];
	WORD flameX[2];
	WORD flameY[2];
	WORD flameDir[2];
	WORD flameStage[2];
	BOOL attentionDrawn[2];
} DragonIntroState;

static BOOL isHumanCastle(short castleIdx) {
	InputType t = castles[castleIdx].inputType;
	return (t != Computer1 && t != Computer2 && t != Computer3 && t != Computer4);
}

static BOOL rectsOverlap(WORD ax, WORD ay, WORD aw, WORD ah,
                         WORD bx, WORD by, WORD bw, WORD bh) {
	return (ax < bx + bw && ax + aw > bx && ay < by + bh && ay + ah > by);
}

static void eraseDragonIntroOverlays(DragonIntroState *state, struct RastPort *rp) {
	if (!rp) return;
	int bufIdx = (rp == hiddenRastPorts[1]) ? 1 : 0;
	if (state->flameDrawn[bufIdx]) {
		restoreTilesArea(state->flameX[bufIdx], state->flameY[bufIdx],
		                 DRAGON_FLAME_WIDTH, DRAGON_FLAME_HEIGHT, rp);
		state->flameDrawn[bufIdx] = FALSE;
	}
	if (state->dragonDrawn[bufIdx]) {
		restoreTilesArea(state->dragonX[bufIdx], state->dragonY[bufIdx],
		                 DRAGON_WIDTH, DRAGON_HEIGHT, rp);
		state->dragonDrawn[bufIdx] = FALSE;
	}
	if (state->attentionDrawn[bufIdx]) {
		eraseAttentionTwoBallsFrom(rp);
		state->attentionDrawn[bufIdx] = FALSE;
	}
}

/**
 * Renders one double-buffered frame of the dragon launch intro:
 * - Updates human-controlled paddles so players can position themselves before launch
 * - Draws all 4 paddles underneath the flying dragon and flame overlays
 * - Flips the double buffer cleanly on VBlank for flicker-free animation
 */
static void renderDragonIntroFrame(DragonIntroState *state,
                                   BOOL showDragon, WORD dragonX, WORD dragonY,
                                   WORD dragonDir, WORD dragonFlap,
                                   BOOL showFlame, WORD flameStage,
                                   BOOL showAttention) {
	struct RastPort *rp = currentHiddenRP;
	if (!rp) {
		rp = hiddenRastPorts[0];
	}
	int bufIdx = (rp == hiddenRastPorts[1]) ? 1 : 0;
	BOOL wantAttention = (showAttention && roundNo > 2);

	/* Allow F10 FPS counter toggle and ESC abort during the dragon intro */
	checkFPSToggle();

	/* Update human-controlled paddles so players can prepare for the oncoming ball */
	int paddleSteps = use25FpsMode ? 2 : 1;
	for (int s = 0; s < paddleSteps; s++) {
		for (int i = 0; i < 4; i++) {
			if (!castles[i].isDestroyed && isHumanCastle(i)) {
				movePaddle(&castles[i]);
			}
		}
	}

	/* Check whether dragon, flame, or warning text overlays need redrawing on this buffer */
	BOOL overlayNeedsRedraw = FALSE;
	if (showDragon != state->dragonDrawn[bufIdx] ||
	    (showDragon && (dragonX != state->dragonX[bufIdx] ||
	                    dragonY != state->dragonY[bufIdx] ||
	                    dragonDir != state->dragonDir[bufIdx] ||
	                    dragonFlap != state->dragonFlap[bufIdx]))) {
		overlayNeedsRedraw = TRUE;
	}
	if (showFlame != state->flameDrawn[bufIdx] ||
	    (showFlame && (dragonDir != state->flameDir[bufIdx] ||
	                   flameStage != state->flameStage[bufIdx] ||
	                   dragonX != state->dragonX[bufIdx] ||
	                   dragonY != state->dragonY[bufIdx]))) {
		overlayNeedsRedraw = TRUE;
	}
	if (wantAttention != state->attentionDrawn[bufIdx]) {
		overlayNeedsRedraw = TRUE;
	}

	/* If any paddle's tile-aligned erase box or new draw box overlaps an active overlay,
	 * redraw overlays so they stay cleanly layered above the paddles. */
	if (!overlayNeedsRedraw &&
	    (state->dragonDrawn[bufIdx] || state->flameDrawn[bufIdx] || state->attentionDrawn[bufIdx])) {
		for (int i = 0; i < 4 && !overlayNeedsRedraw; i++) {
			struct NativeBob *bob = castles[i].bob;
			if (!bob || castles[i].isDestroyed) continue;

			if (!bob->firstFrame[bufIdx]) {
				WORD ox = bob->oldX[bufIdx];
				WORD oy = bob->oldY[bufIdx];
				WORD ex = (ox < 0) ? 0 : (ox & ~15);
				WORD ey = (oy < 0) ? 0 : (oy & ~15);
				WORD ew = (((ox + bob->width - 1) & ~15) + 16) - ex;
				WORD eh = (((oy + bob->height - 1) & ~15) + 16) - ey;
				if ((state->dragonDrawn[bufIdx] &&
				     rectsOverlap(ex, ey, ew, eh, state->dragonX[bufIdx], state->dragonY[bufIdx], DRAGON_WIDTH, DRAGON_HEIGHT)) ||
				    (state->flameDrawn[bufIdx] &&
				     rectsOverlap(ex, ey, ew, eh, state->flameX[bufIdx], state->flameY[bufIdx], DRAGON_FLAME_WIDTH, DRAGON_FLAME_HEIGHT)) ||
				    (state->attentionDrawn[bufIdx] &&
				     rectsOverlap(ex, ey, ew, eh, attentionTextX, attentionTextY, attentionTextW + 2, 10))) {
					overlayNeedsRedraw = TRUE;
				}
			}

			if (!overlayNeedsRedraw) {
				WORD nx = bob->x;
				WORD ny = bob->y;
				if ((state->dragonDrawn[bufIdx] &&
				     rectsOverlap(nx, ny, bob->width, bob->height, state->dragonX[bufIdx], state->dragonY[bufIdx], DRAGON_WIDTH, DRAGON_HEIGHT)) ||
				    (state->flameDrawn[bufIdx] &&
				     rectsOverlap(nx, ny, bob->width, bob->height, state->flameX[bufIdx], state->flameY[bufIdx], DRAGON_FLAME_WIDTH, DRAGON_FLAME_HEIGHT)) ||
				    (state->attentionDrawn[bufIdx] &&
				     rectsOverlap(nx, ny, bob->width, bob->height, attentionTextX, attentionTextY, attentionTextW + 2, 10))) {
					overlayNeedsRedraw = TRUE;
				}
			}
		}
	}

	/* A. ERASE previous frame objects on the hidden buffer */
	eraseFPS(rp);
	for (int i = 3; i >= 0; i--) {
		if (castles[i].bob && !castles[i].isDestroyed) {
			eraseNativeBob(castles[i].bob, rp);
		}
	}
	if (overlayNeedsRedraw) {
		eraseDragonIntroOverlays(state, rp);
	}

	/* B. DRAW paddles underneath the flying dragon */
	for (int i = 0; i < 4; i++) {
		if (castles[i].bob && !castles[i].isDestroyed) {
			drawNativeBob(castles[i].bob, rp);
			castles[i].lastDrawnAxis[bufIdx] = castles[i].actualAxis;
			castles[i].lastDrawnImage[bufIdx] = castles[i].bob->sourceImage;
		}
	}

	/* C. DRAW overlays (warning text, dragon, flame plume) on top */
	if (overlayNeedsRedraw) {
		if (wantAttention) {
			drawAttentionTwoBallsTo(rp);
			state->attentionDrawn[bufIdx] = TRUE;
		}
		if (showDragon) {
			drawDragon(rp, dragonDir, dragonFlap, dragonX, dragonY);
			state->dragonX[bufIdx] = dragonX;
			state->dragonY[bufIdx] = dragonY;
			state->dragonDir[bufIdx] = dragonDir;
			state->dragonFlap[bufIdx] = dragonFlap;
			state->dragonDrawn[bufIdx] = TRUE;
		}
		if (showFlame && showDragon) {
			drawDragonFlamePlume(rp, dragonDir, flameStage, dragonX, dragonY,
			                     &state->flameX[bufIdx], &state->flameY[bufIdx]);
			state->flameDir[bufIdx] = dragonDir;
			state->flameStage[bufIdx] = flameStage;
			state->flameDrawn[bufIdx] = TRUE;
		}
	}

	drawFPS(rp);

	/* D. FLIP double buffer in sync with VBlank */
	toggleDoubleBuffer(TRUE);
}

/**
 * Renders one flight step of the dragon at (posX, posY) with heading `dir`:
 * - Smooth 4-frame full-arc wingbeat (upstroke -> full spread -> power downstroke -> recovery)
 * - Dynamic vertical lift bobbing in sync with wing strokes (+2, 0, -2, 0 px)
 * - Keeps paddles visible and responsive throughout the flight
 */
static void flyDragonAt(DragonIntroState *state, WORD posX, WORD posY, WORD dir,
                        int *flapTimer, int ticks, BOOL showAttention) {
	while (ticks > 0) {
		int waitTicks = (ticks > 3) ? 3 : ticks;
		int flap = (*flapTimer / 3) & (DRAGON_NUM_FLAP_FRAMES - 1);

		/* Aerodynamic lift bob: downstroke surges body up (-2px), folded upstroke dips (+2px) */
		WORD bobY = dragonFlapBob[flap];
		WORD curX = posX;
		WORD curY = posY + bobY;

		if (curX < 0) curX = 0;
		if (curX > resolutionX - DRAGON_WIDTH) curX = resolutionX - DRAGON_WIDTH;
		if (curY < 0) curY = 0;
		if (curY > resolutionY - DRAGON_HEIGHT) curY = resolutionY - DRAGON_HEIGHT;

		int frameCount = use25FpsMode ? ((waitTicks + 1) >> 1) : waitTicks;
		for (int t = 0; t < frameCount; t++) {
			renderDragonIntroFrame(state, TRUE, curX, curY, dir, (WORD)flap,
			                       FALSE, -1, showAttention);
		}

		*flapTimer += waitTicks;
		ticks -= waitTicks;
	}
}

/**
 * Renders one animated fire-breathing frame (dragon bracing/recoiling + 48x48 directional flame plume).
 */
static void breatheDragonFireStep(DragonIntroState *state, WORD baseX, WORD baseY,
                                  WORD dir, WORD flap, WORD flameStage,
                                  WORD recoil, int waitTicks) {
	WORD curX = baseX + (WORD)(dragonDirStepX[dir] * recoil);
	WORD curY = baseY + (WORD)(dragonDirStepY[dir] * recoil);

	if (curX < 0) curX = 0;
	if (curX > resolutionX - DRAGON_WIDTH) curX = resolutionX - DRAGON_WIDTH;
	if (curY < 0) curY = 0;
	if (curY > resolutionY - DRAGON_HEIGHT) curY = resolutionY - DRAGON_HEIGHT;

	int frameCount = use25FpsMode ? ((waitTicks + 1) >> 1) : waitTicks;
	for (int t = 0; t < frameCount; t++) {
		renderDragonIntroFrame(state, TRUE, curX, curY, dir, flap,
		                       TRUE, flameStage, FALSE);
	}
}

/**
 * Chooses a direction for the ball at game start.
 */
void whichDirection() {
	for(int i=0;i<NUMBER_OF_BALLS;i++) {
		setBallPositionTo(&ball[i], resolutionX, resolutionY);
	}

	WORD baseX = (resolutionX - DRAGON_WIDTH) / 2; /* 128 (starts at byte 16) */
	WORD baseY = (resolutionY / 2) - (DRAGON_HEIGHT / 2); /* 96 on PAL, 68 on NTSC */
	DragonIntroState state = { { FALSE, FALSE } };

	if (castles[CASTLE_LOWER_LEFT].inputType == Joystick1 &&
	    castles[CASTLE_LOWER_RIGHT].inputType != Joystick2) {
		resetMousePlayer1();
	}

	/* Show all paddles immediately even while loading dragon assets */
	renderDragonIntroFrame(&state, FALSE, 0, 0, 0, 0, FALSE, -1, (roundNo > 2));
	loadDragonAssets();

	/* 1. Pick target launch direction, starting orbit angle, and CW/CCW flight direction */
	int targetDir = rand() % 8;
	int cw = (rand() & 1) ? 1 : -1;
	WORD rx = 74;
	WORD ry = (resolutionY >= 240) ? 50 : 34; /* PAL vs NTSC vertical clearance */

	/* Fixed-point angle: 64 << 4 = 1024 units per full revolution */
	LONG ang = (LONG)(rand() % 64) << 4;
	WORD startIdx = (WORD)((ang >> 4) & 63);
	WORD prevX = baseX + (WORD)((rx * dragonSin64[(startIdx + 16) & 63]) >> 6);
	WORD prevY = baseY + (WORD)((ry * dragonSin64[startIdx]) >> 6);
	WORD currentDir = (WORD)targetDir;
	int flapTimer = 0;

	/* 2. Wide Arena Patrol: dragon flies a smooth elliptical circuit around the playfield */
	const int patrolFrames = 30;
	const LONG patrolStep = 37; /* ~1.08 full laps across 30 frames (~1.2s at 25 FPS) */
	for (int i = 1; i <= patrolFrames; i++) {
		ang += cw * patrolStep;
		WORD idx = (WORD)((ang >> 4) & 63);
		WORD curX = baseX + (WORD)((rx * dragonSin64[(idx + 16) & 63]) >> 6);
		WORD curY = baseY + (WORD)((ry * dragonSin64[idx]) >> 6);
		currentDir = dragonVecToDir(curX - prevX, curY - prevY, currentDir);
		flyDragonAt(&state, curX, curY, currentDir, &flapTimer, 2, (roundNo > 2));
		prevX = curX;
		prevY = curY;
	}

	/* 3. Inward Spiral & Deceleration: smoothly spirals back to center and aligns to targetDir */
	const int spiralFrames = 22;
	const LONG spiralStep = 27; /* ~0.58 laps while easing inward (~0.9s) */
	for (int i = 1; i <= spiralFrames; i++) {
		ang += cw * spiralStep;
		WORD idx = (WORD)((ang >> 4) & 63);

		LONG rem = (LONG)(spiralFrames - i);
		WORD curRx = (WORD)((rx * rem * rem) / (spiralFrames * spiralFrames));
		WORD curRy = (WORD)((ry * rem * rem) / (spiralFrames * spiralFrames));

		WORD curX = baseX + (WORD)((curRx * dragonSin64[(idx + 16) & 63]) >> 6);
		WORD curY = baseY + (WORD)((curRy * dragonSin64[idx]) >> 6);

		if (rem * 4 > spiralFrames) {
			currentDir = dragonVecToDir(curX - prevX, curY - prevY, currentDir);
		} else {
			currentDir = (WORD)targetDir;
		}

		int stepTicks = (i > spiralFrames - 4) ? 3 : 2;
		flyDragonAt(&state, curX, curY, currentDir, &flapTimer, stepTicks, (roundNo > 2));
		prevX = curX;
		prevY = curY;
	}

	/* 4. Poised hovering at exact center (gentle lift bob before flame eruption) */
	flyDragonAt(&state, baseX, baseY, (WORD)targetDir, &flapTimer, 12, (roundNo > 2));

	/* 5. Lock-on: animated 4-stage roaring fire-breath sequence (Charge -> Ignite -> Roar -> Embers) */

	/* Stage 1: Inhale & Charge (dragon flares wide and pulls back slightly as jaws ignite) */
	breatheDragonFireStep(&state, baseX, baseY, (WORD)targetDir, 1, 0, -1, 3);
	breatheDragonFireStep(&state, baseX, baseY, (WORD)targetDir, 1, 0, -2, 3);

	/* Stage 2: Ignition Burst (fiery whoosh SFX triggers right as flame erupts) */
	playFastThrow();
	breatheDragonFireStep(&state, baseX, baseY, (WORD)targetDir, 2, 1, 1, 3);
	breatheDragonFireStep(&state, baseX, baseY, (WORD)targetDir, 2, 1, 1, 3);

	/* Stage 3: Full Blazing Fire Stream (billowing roar loop with subtle recoil & wing bracing) */
	static const BYTE roarFlap[6]   = { 1, 2, 1, 2, 3, 1 };
	static const BYTE roarFlame[6]  = { 2, 3, 2, 3, 2, 3 };
	static const BYTE roarRecoil[6] = { -1, -2, -1, -2, -1, -1 };
	for (int f = 0; f < 6; f++) {
		breatheDragonFireStep(&state, baseX, baseY, (WORD)targetDir, roarFlap[f], roarFlame[f], roarRecoil[f], 3);
	}

	int randomNess = targetDir;

	int numberOfBallsToSpawn = 1;
	if (roundNo > 2) {
		numberOfBallsToSpawn = 2;
	}

	for(int i=0;i<numberOfBallsToSpawn;i++) {
		if(i == 0) {
			ball[i].posX = 146;
			ball[i].posY = resolutionY / 2 - 11;
		} else {
			/* Add a little offset to the second ball */
			ball[i].posX = 150;
			ball[i].posY = resolutionY / 2 - 20;
		}
		if (randomNess == 0) {
			changeBallTo(&ball[i], DIR_UP);
		}
		if (randomNess == 1) {
			changeBallTo(&ball[i], DIR_UP_RIGHT);
		}
		if (randomNess == 2) {
			changeBallTo(&ball[i], DIR_RIGHT);
		}
		if (randomNess == 3) {
			changeBallTo(&ball[i], DIR_DOWN_RIGHT);
		}
		if (randomNess == 4) {
			changeBallTo(&ball[i], DIR_DOWN);
		}
		if (randomNess == 5) {
			changeBallTo(&ball[i], DIR_DOWN_LEFT);
		}
		if (randomNess == 6) {
			changeBallTo(&ball[i], DIR_LEFT);
		}
		if (randomNess == 7) {
			changeBallTo(&ball[i], DIR_UP_LEFT);
		}
	}
	ballinplay = numberOfBallsToSpawn - 1;

	/* Stage 4: Trailing Embers & Dissipation as the ball(s) launch out of the flame */
	breatheDragonFireStep(&state, baseX, baseY, (WORD)targetDir, 2, 4, 0, 3);
	breatheDragonFireStep(&state, baseX, baseY, (WORD)targetDir, 3, 4, 0, 3);

	/* Cleanly remove dragon, flame, and warning overlays from both double buffers
	 * while keeping the paddles rendered and tracked for runGameFrame(). */
	renderDragonIntroFrame(&state, FALSE, 0, 0, 0, 0, FALSE, -1, FALSE);
	eraseDragonIntroOverlays(&state, currentHiddenRP);
	unloadDragonAssetsIfLowMem();
}

/**
 * Shows the "Round Won" screen.
 */
void roundWon() {
	for(int i=0;i<NUMBER_OF_BALLS;i++) {
		setBallPositionTo(&ball[i], resolutionX, resolutionY);
	}
	WaitTOF();
	removeBiomeCopperGradient();
	stopScreenQuake();
	hideAllDamageArrows();
	toggleFrame = 0;
	currentHiddenRP = hiddenRastPorts[1];
	screen->RastPort.BitMap = playBitMap[0];
	screen->ViewPort.RasInfo->BitMap = playBitMap[0];
	screen->ViewPort.RasInfo->RxOffset = 0;
	screen->ViewPort.RasInfo->RyOffset = 0;
	screen->BitMap.BytesPerRow = playBitMap[0]->BytesPerRow;
	for (int p = 0; p < screen->BitMap.Depth; p++) {
		screen->BitMap.Planes[p] = playBitMap[0]->Planes[p];
	}
	ScrollVPort(&screen->ViewPort);
	WaitBlit();

	LoadRGB4(vp, &initcolortable[0], 32);
	SetRGB4(vp, 0, 1, 1, 3); /* Deep Royal Midnight Indigo background */
	clearRP(&screen->RastPort);
	startVictoryMusic();
	roundNo++;

	/* Elegant medieval double filigree frame in antique gold (pen 19) */
	SetAPen(&screen->RastPort, 19);
	/* Outer border */
	Move(&screen->RastPort, 4, 3);
	Draw(&screen->RastPort, resolutionX - 5, 3);
	Draw(&screen->RastPort, resolutionX - 5, resolutionY - 4);
	Draw(&screen->RastPort, 4, resolutionY - 4);
	Draw(&screen->RastPort, 4, 3);

	/* Inner border */
	Move(&screen->RastPort, 6, 5);
	Draw(&screen->RastPort, resolutionX - 7, 5);
	Draw(&screen->RastPort, resolutionX - 7, resolutionY - 6);
	Draw(&screen->RastPort, 6, resolutionY - 6);
	Draw(&screen->RastPort, 6, 5);

	/* Corner diamond accent pips */
	SetAPen(&screen->RastPort, 17); /* Pure ivory spark */
	WritePixel(&screen->RastPort, 5, 4);
	WritePixel(&screen->RastPort, resolutionX - 6, 4);
	WritePixel(&screen->RastPort, 5, resolutionY - 5);
	WritePixel(&screen->RastPort, resolutionX - 6, resolutionY - 5);

	char roundWonLevelStr[32];
	fmtPrefixIntSuffix(roundWonLevelStr, "STAGE  ", (LONG)roundNo, 1, "  CLEARED");

	if (resolutionY > 200) {
		drawGothicCentered(&screen->RastPort, 13, "V I C T O R Y !", 19, 0);
		drawGothicCentered(&screen->RastPort, 27, roundWonLevelStr, 17, 0);
	} else {
		drawGothicCentered(&screen->RastPort, 7, "V I C T O R Y !", 19, 0);
	}

	WORD kittyX = (resolutionX - KITTY_WIDTH) / 2;
	WORD kittyY = (resolutionY > 200) ? 44 : 20;
	WORD kittyFrame = 0;
	WORD kittyTick = 0;

	loadWelcomeKittyAssets();
	drawWelcomeKittyBase(&screen->RastPort, kittyX, kittyY);
	drawWelcomeKittyPaw(&screen->RastPort, kittyFrame, kittyX, kittyY);

	if (resolutionY > 200) {
		drawGothicCentered(&screen->RastPort, 216, "PRESS  FIRE  TO  CONTINUE", 19, 0);
	} else {
		drawGothicCentered(&screen->RastPort, 185, "PRESS  FIRE  TO  CONTINUE", 19, 0);
	}

	if (castles[CASTLE_LOWER_RIGHT].inputType == Computer2) {
		level = level + 10;
	} else {
		level = level + 15;
	}

	Delay(15);

	BYTE joyState1 = 0;
	BYTE joyState2 = 0;
	AmigaKey keyPressed = NONE;

	while (!firePressed(joyState1) && !firePressed(joyState2) && keyPressed != SPACE) {
		WaitTOF();
		keyPressed = keyboardAbortCheck(&exitGame);

		if (castles[CASTLE_LOWER_LEFT].inputType == Paddle1) {
			readPaddle(Paddle1);
			if (firePressed(castles[CASTLE_LOWER_LEFT].joyState)) {
				break;
			}
		}

		kittyTick++;
		if (kittyTick >= 8) {
			kittyTick = 0;
			kittyFrame = (kittyFrame + 1) % KITTY_NUM_FRAMES;
			drawWelcomeKittyPaw(&screen->RastPort, kittyFrame, kittyX, kittyY);
		}

		joyState1 = readjoystick1();
		joyState2 = readjoystick2();
	}

	unloadWelcomeKittyAssets();
	SetRGB4(vp, 0, 0, 5, 5);
	stopVictoryMusic();
	drawPlayfield();
	resetGame();
	whichDirection();
}

/**
 * Input your initials for the highscore table.
 */
static void drawInitialPlaque(struct RastPort *rp, WORD px, WORD py, WORD w, WORD h, char ch, BOOL active) {
	/* Clear arrow area above and below to prevent artifacts */
	SetAPen(rp, 0);
	RectFill(rp, px - 3, py - 9, px + w + 2, py + h + 8);

	UBYTE borderPen = active ? 18 : 1;      /* Bright Gold or Stone Slate */
	UBYTE bevelPen  = active ? 19 : 4;      /* Amber Gold or Dark Charcoal */
	UBYTE bgPen     = active ? 4  : 3;      /* Dark Charcoal or Pure Black */
	UBYTE charPen   = active ? 18 : 17;     /* Bright Gold or Silver White */

	/* Interior fill */
	SetAPen(rp, bgPen);
	RectFill(rp, px + 2, py + 2, px + w - 3, py + h - 3);

	/* Chamfered outer border */
	SetAPen(rp, borderPen);
	Move(rp, px + 2, py);     Draw(rp, px + w - 3, py);
	Draw(rp, px + w - 1, py + 2);
	Draw(rp, px + w - 1, py + h - 3);
	Draw(rp, px + w - 3, py + h - 1);
	Draw(rp, px + 2, py + h - 1);
	Draw(rp, px, py + h - 3);
	Draw(rp, px, py + 2);
	Draw(rp, px + 2, py);

	/* Inner bevel */
	SetAPen(rp, bevelPen);
	Move(rp, px + 2, py + 1); Draw(rp, px + w - 3, py + 1);
	Draw(rp, px + w - 2, py + 2);
	Draw(rp, px + w - 2, py + h - 3);
	Draw(rp, px + w - 3, py + h - 2);
	Draw(rp, px + 2, py + h - 2);
	Draw(rp, px + 1, py + h - 3);
	Draw(rp, px + 1, py + 2);
	Draw(rp, px + 2, py + 1);

	/* Corner rivet studs */
	SetAPen(rp, active ? 17 : 2);
	WritePixel(rp, px + 2, py);
	WritePixel(rp, px + w - 3, py);
	WritePixel(rp, px + 2, py + h - 1);
	WritePixel(rp, px + w - 3, py + h - 1);

	/* Character centered */
	WORD charX = px + (w - GOTHIC_FONT_WIDTH) / 2;
	WORD charY = py + (h - GOTHIC_FONT_HEIGHT) / 2;
	drawGothicChar(rp, charX, charY, ch, charPen, bgPen);

	/* Active indicators: decorative arrows above and below */
	if (active) {
		SetAPen(rp, 18);
		WORD ax = px + (w / 2);
		WORD ay = py - 3;
		WritePixel(rp, ax, ay - 3);
		Move(rp, ax - 1, ay - 2); Draw(rp, ax + 1, ay - 2);
		Move(rp, ax - 2, ay - 1); Draw(rp, ax + 2, ay - 1);
		Move(rp, ax - 3, ay);     Draw(rp, ax + 3, ay);

		WORD by = py + h + 2;
		Move(rp, ax - 3, by);     Draw(rp, ax + 3, by);
		Move(rp, ax - 2, by + 1); Draw(rp, ax + 2, by + 1);
		Move(rp, ax - 1, by + 2); Draw(rp, ax + 1, by + 2);
		WritePixel(rp, ax, by + 3);
	}
}

static char checkDirectLetterKey(void) {
	if (!keyMatrix) return 0;
	static const struct { UBYTE rawKey; char ch; } keyTable[] = {
		{ 0x20, 'A' }, { 0x35, 'B' }, { 0x33, 'C' }, { 0x22, 'D' }, { 0x12, 'E' },
		{ 0x23, 'F' }, { 0x24, 'G' }, { 0x25, 'H' }, { 0x17, 'I' }, { 0x26, 'J' },
		{ 0x27, 'K' }, { 0x28, 'L' }, { 0x37, 'M' }, { 0x36, 'N' }, { 0x18, 'O' },
		{ 0x19, 'P' }, { 0x10, 'Q' }, { 0x13, 'R' }, { 0x21, 'S' }, { 0x14, 'T' },
		{ 0x16, 'U' }, { 0x34, 'V' }, { 0x11, 'W' }, { 0x32, 'X' }, { 0x15, 'Y' },
		{ 0x31, 'Z' },
		{ 0x01, '1' }, { 0x02, '2' }, { 0x03, '3' }, { 0x04, '4' }, { 0x05, '5' },
		{ 0x06, '6' }, { 0x07, '7' }, { 0x08, '8' }, { 0x09, '9' }, { 0x0A, '0' },
		{ 0x39, '.' }, { 0x0B, '-' }, { 0x40, ' ' }
	};
	for (int i = 0; i < (int)(sizeof(keyTable) / sizeof(keyTable[0])); i++) {
		UBYTE rk = keyTable[i].rawKey;
		if (keyMatrix[rk >> 3] & (1 << (rk % 8))) {
			return keyTable[i].ch;
		}
	}
	return 0;
}

/**
 * Medieval High Score Initials Entry Screen: Hall of Valor.
 */
void inputScore(short entry) {
	struct RastPort *rp = &screen->RastPort;
	WORD w = resolutionX;
	BOOL isTall = (resolutionY > 200);

	/* 1. Clear screen and render medieval gold frame */
	clearRP(rp);
	drawGothicBevelFrame(rp, 18, 1, 17, 19);

	/* 2. Title & Crest */
	WORD yHeader = isTall ? 14 : 10;
	WORD ySub    = isTall ? 28 : 22;
	drawGothicCentered(rp, yHeader, "+ +   HALL  OF  VALOR   + +", 18, 0);
	drawGothicCentered(rp, ySub,   "A  NEW  CHAMPION  ARISES!", 19, 0);

	/* Crusader Great Helm centered */
	WORD yHelmet = isTall ? 42 : 32;
	drawHelmetToRastPort(rp, helmetImage0, (w - HELMET_WIDTH) / 2, yHelmet);

	/* Decorative horizontal separator with center diamond */
	WORD yDivider = isTall ? 66 : 54;
	SetAPen(rp, 1);
	Move(rp, 24, yDivider);
	Draw(rp, w - 25, yDivider);
	SetAPen(rp, 19);
	WritePixel(rp, (w / 2), yDivider);
	WritePixel(rp, (w / 2) - 1, yDivider);
	WritePixel(rp, (w / 2) + 1, yDivider);

	/* Rank & Stage Announcement */
	static const char *romanRanks[5] = { "RANK  I", "RANK  II", "RANK  III", "RANK  IV", "RANK  V" };
	char rankBuf[48];
	fmtPrefixStr(rankBuf, "CHAMPION  OF  ", romanRanks[entry]);
	WORD yRank = isTall ? 76 : 60;
	drawGothicCentered(rp, yRank, rankBuf, 18, 0);
	fmtPrefixIntSuffix(rankBuf, "SURVIVED  STAGE  ", (LONG)roundNo, 1, NULL);
	WORD yStage = isTall ? 88 : 70;
	drawGothicCentered(rp, yStage, rankBuf, 17, 0);

	/* Prompt */
	WORD yPrompt = isTall ? 104 : 82;
	drawGothicCentered(rp, yPrompt, "ENGRAVE  THY  NAME  INTO  STONE", 19, 0);

	/* Instructions footer */
	WORD yInst1 = isTall ? 198 : 166;
	WORD yInst2 = isTall ? 212 : 178;
	drawGothicCentered(rp, yInst1, "JOY: SELECT LETTER   FIRE: CONFIRM", 15, 0);
	drawGothicCentered(rp, yInst2, "KEY: ARROWS OR TYPE DIRECTLY", 15, 0);

	/* 3. Three Initial Plaques Geometry */
	static const char charSet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ 0123456789.-";
	const int numChars = (int)(sizeof(charSet) - 1);

	WORD plaqueW = 28;
	WORD plaqueH = 24;
	WORD plaqueGap = 12;
	WORD totalPlaquesW = 3 * plaqueW + 2 * plaqueGap; /* 108 */
	WORD startPlaqueX = (w - totalPlaquesW) / 2;       /* 106 */
	WORD plaqueY = isTall ? 122 : 96;

	char initials[3] = { 'A', 'A', 'A' };
	int charIdx[3]   = { 0, 0, 0 };
	int slot = 0;

	BOOL paddleMode = (castles[CASTLE_LOWER_LEFT].inputType == Paddle1);
	short lastPaddlePos = -1;

	BOOL fireHeld = TRUE;
	BOOL keyHeld = FALSE;
	int repeatTimer = 0;
	char lastTypedKey = 0;

	for (int s = 0; s < 3; s++) {
		drawInitialPlaque(rp, startPlaqueX + s * (plaqueW + plaqueGap), plaqueY, plaqueW, plaqueH, initials[s], s == slot);
	}

	while (slot < 3) {
		WaitTOF();
		AmigaKey k = keyboardAbortCheck(&exitGame);

		/* Read Joystick / Paddle inputs */
		BYTE jState = 0;
		if (paddleMode) {
			readPaddle(Paddle1);
			if (firePressed(castles[CASTLE_LOWER_LEFT].joyState)) {
				jState |= (1 << FIRE);
			}
		} else {
			jState = readjoystick1();
		}

		/* Check Backspace (raw key 0x41) and Return (raw key 0x44) */
		BOOL backspacePressed = (keyMatrix && (keyMatrix[0x41 >> 3] & (1 << (0x41 % 8))));
		BOOL returnPressed    = (keyMatrix && (keyMatrix[0x44 >> 3] & (1 << (0x44 % 8))));
		BOOL isFire = firePressed(jState) || (k == SPACE) || returnPressed;

		/* Fire / Confirm current slot */
		if (isFire) {
			if (!fireHeld) {
				fireHeld = TRUE;
				playBell();
				slot++;
				for (int s = 0; s < 3; s++) {
					drawInitialPlaque(rp, startPlaqueX + s * (plaqueW + plaqueGap), plaqueY, plaqueW, plaqueH, initials[s], s == slot);
				}
				if (slot >= 3) break;
			}
		} else {
			fireHeld = FALSE;
		}

		/* Direct typing */
		char typed = checkDirectLetterKey();
		if (typed) {
			if (typed != lastTypedKey) {
				lastTypedKey = typed;
				for (int c = 0; c < numChars; c++) {
					if (charSet[c] == typed) {
						charIdx[slot] = c;
						initials[slot] = typed;
						break;
					}
				}
				playBell();
				slot++;
				for (int s = 0; s < 3; s++) {
					drawInitialPlaque(rp, startPlaqueX + s * (plaqueW + plaqueGap), plaqueY, plaqueW, plaqueH, initials[s], s == slot);
				}
				if (slot >= 3) break;
			}
		} else {
			lastTypedKey = 0;
		}

		/* Backspace */
		if (backspacePressed) {
			if (!keyHeld && slot > 0) {
				keyHeld = TRUE;
				slot--;
				for (int s = 0; s < 3; s++) {
					drawInitialPlaque(rp, startPlaqueX + s * (plaqueW + plaqueGap), plaqueY, plaqueW, plaqueH, initials[s], s == slot);
				}
			}
		}

		/* Paddle rotation */
		if (paddleMode) {
			short pos = castles[CASTLE_LOWER_LEFT].axises.pos;
			if (lastPaddlePos == -1) lastPaddlePos = pos;
			short diff = pos - lastPaddlePos;
			if (diff >= 4 || diff <= -4) {
				int steps = diff / 4;
				lastPaddlePos += steps * 4;
				charIdx[slot] = (charIdx[slot] + steps) % numChars;
				if (charIdx[slot] < 0) charIdx[slot] += numChars;
				initials[slot] = charSet[charIdx[slot]];
				drawInitialPlaque(rp, startPlaqueX + slot * (plaqueW + plaqueGap), plaqueY, plaqueW, plaqueH, initials[slot], TRUE);
			}
		}

		/* Direction navigation */
		BOOL moveLeft  = leftPressed(jState)  || (k == ARROW_LEFT);
		BOOL moveRight = rightPressed(jState) || (k == ARROW_RIGHT);
		BOOL moveUp    = upPressed(jState)    || (k == ARROW_UP);
		BOOL moveDown  = downPressed(jState)  || (k == ARROW_DOWN);

		if (moveLeft || moveRight || moveUp || moveDown || backspacePressed) {
			if (repeatTimer == 0 || (repeatTimer > 12 && (repeatTimer % 4 == 0))) {
				if (moveUp) {
					charIdx[slot] = (charIdx[slot] + 1) % numChars;
					initials[slot] = charSet[charIdx[slot]];
					drawInitialPlaque(rp, startPlaqueX + slot * (plaqueW + plaqueGap), plaqueY, plaqueW, plaqueH, initials[slot], TRUE);
				} else if (moveDown) {
					charIdx[slot] = (charIdx[slot] - 1 + numChars) % numChars;
					initials[slot] = charSet[charIdx[slot]];
					drawInitialPlaque(rp, startPlaqueX + slot * (plaqueW + plaqueGap), plaqueY, plaqueW, plaqueH, initials[slot], TRUE);
				} else if (moveLeft) {
					if (slot > 0) {
						slot--;
						for (int s = 0; s < 3; s++) {
							drawInitialPlaque(rp, startPlaqueX + s * (plaqueW + plaqueGap), plaqueY, plaqueW, plaqueH, initials[s], s == slot);
						}
					}
				} else if (moveRight) {
					if (slot < 2) {
						slot++;
						for (int s = 0; s < 3; s++) {
							drawInitialPlaque(rp, startPlaqueX + s * (plaqueW + plaqueGap), plaqueY, plaqueW, plaqueH, initials[s], s == slot);
						}
					}
				}
			}
			repeatTimer++;
		} else {
			repeatTimer = 0;
			keyHeld = FALSE;
		}
	}

	/* 4. Save Scores to disk */
	score[entry * 4 + 0] = initials[0];
	score[entry * 4 + 1] = initials[1];
	score[entry * 4 + 2] = initials[2];
	score[entry * 4 + 3] = (char) roundNo;
	writeScores();

	/* 5. Celebratory Flash */
	for (int s = 0; s < 3; s++) {
		drawInitialPlaque(rp, startPlaqueX + s * (plaqueW + plaqueGap), plaqueY, plaqueW, plaqueH, initials[s], TRUE);
	}
	playBell();
	Delay(35);
}


/**
 * Show the "Game Over" screen.
 */
void gameOver() {
	/* Every path out of this screen starts a new game: restart the difficulty. */
	resetAIDifficulty();
	for(int i=0;i<NUMBER_OF_BALLS;i++) {
		setBallPositionTo(&ball[i], resolutionX, resolutionY);
	}
	WaitTOF();
	removeBiomeCopperGradient();
	stopScreenQuake();
	hideAllDamageArrows();
	toggleFrame = 0;
	currentHiddenRP = hiddenRastPorts[1];
	screen->RastPort.BitMap = playBitMap[0];
	screen->ViewPort.RasInfo->BitMap = playBitMap[0];
	screen->ViewPort.RasInfo->RxOffset = 0;
	screen->ViewPort.RasInfo->RyOffset = 0;
	screen->BitMap.BytesPerRow = playBitMap[0]->BytesPerRow;
	for (int p = 0; p < screen->BitMap.Depth; p++) {
		screen->BitMap.Planes[p] = playBitMap[0]->Planes[p];
	}
	ScrollVPort(&screen->ViewPort);
	WaitBlit();

	LoadRGB4(vp, &initcolortable[0], 32);
	SetRGB4(vp, 0, 2, 0, 0); /* Blood Moon Abyssal Crimson-Black background */
	clearRP(&screen->RastPort);
	startGameOverMusic();

	/* 1. Ominous Gothic Double Frame in Crimson & Ember Red */
	drawGameOverGothicFrame(&screen->RastPort);

	/* 2. Show the Evil Kitty Game Over Screen FIRST */
	char levelStr[32];
	fmtPrefixIntSuffix(levelStr, "FALLEN  AT  STAGE  ", (LONG)roundNo, 1, NULL);

	if (resolutionY > 200) {
		drawGothicCentered(&screen->RastPort, 13, "G A M E   O V E R", 24, 0);
		drawGothicCentered(&screen->RastPort, 27, levelStr, 17, 0);
	} else {
		drawGothicCentered(&screen->RastPort, 7, "G A M E   O V E R", 24, 0);
	}

	WORD eKittyX = (resolutionX - KITTY_WIDTH) / 2;
	WORD eKittyY = (resolutionY > 200) ? 44 : 20;
	WORD eKittyFrame = 0;
	WORD eKittyTick = 0;

	loadEvilKittyAssets();
	drawEvilKittyBase(&screen->RastPort, eKittyX, eKittyY);
	drawEvilKittyOverlay(&screen->RastPort, eKittyFrame, eKittyX, eKittyY);

	if (resolutionY > 200) {
		drawGothicCentered(&screen->RastPort, 216, "PRESS  FIRE  TO  TRY  AGAIN", 19, 0);
	} else {
		drawGothicCentered(&screen->RastPort, 185, "PRESS  FIRE  TO  TRY  AGAIN", 19, 0);
	}
	Delay(15);

	BYTE eJoyState1 = 0;
	BYTE eJoyState2 = 0;
	AmigaKey eKeyPressed = NONE;

	while (!firePressed(eJoyState1) && !firePressed(eJoyState2) && eKeyPressed != SPACE) {
		WaitTOF();
		eKeyPressed = keyboardAbortCheck(&exitGame);

		if (castles[CASTLE_LOWER_LEFT].inputType == Paddle1) {
			readPaddle(Paddle1);
			if (firePressed(castles[CASTLE_LOWER_LEFT].joyState)) {
				break;
			}
		}

		eKittyTick++;
		if (eKittyTick >= 10) {
			eKittyTick = 0;
			eKittyFrame = (eKittyFrame + 1) % KITTY_NUM_FRAMES;
			drawEvilKittyOverlay(&screen->RastPort, eKittyFrame, eKittyX, eKittyY);
		}

		eJoyState1 = readjoystick1();
		eJoyState2 = readjoystick2();
	}

	unloadEvilKittyAssets();

	/* Wait until fire / Space is released before continuing */
	Delay(15);

	/* 2. Check if a high score was achieved and enter initials */
	short roundOld = 0;
	if (castles[CASTLE_UPPER_RIGHT].inputType != Paddle4) {
		if (roundNo > (int) score[3]) {
			clearRP(&screen->RastPort);
			sortScore(0);
			inputScore(0);
			roundOld = roundNo;
			roundNo = 0;
		}
		if (roundNo > (int) score[7]) {
			clearRP(&screen->RastPort);
			sortScore(1);
			inputScore(1);
			roundOld = roundNo;
			roundNo = 0;
		}
		if (roundNo > (int) score[11]) {
			clearRP(&screen->RastPort);
			sortScore(2);
			inputScore(2);
			roundOld = roundNo;
			roundNo = 0;
		}
		if (roundNo > (int) score[15]) {
			clearRP(&screen->RastPort);
			sortScore(3);
			inputScore(3);
			roundOld = roundNo;
			roundNo = 0;
		}
		if (roundNo > (int) score[19]) {
			clearRP(&screen->RastPort);
			inputScore(4);
		}
		if (roundNo == 0) {
			roundNo = roundOld;
		}
	}

	/* 3. Show high score table */
	showScores();
	Delay(15);

	BYTE scoreJoyState1 = 0;
	BYTE scoreJoyState2 = 0;
	AmigaKey scoreKeyPressed = NONE;
	while (!firePressed(scoreJoyState1) && !firePressed(scoreJoyState2) && scoreKeyPressed != SPACE) {
		WaitTOF();
		scoreKeyPressed = keyboardAbortCheck(&exitGame);

		if (castles[CASTLE_LOWER_LEFT].inputType == Paddle1) {
			readPaddle(Paddle1);
			if (firePressed(castles[CASTLE_LOWER_LEFT].joyState)) {
				break;
			}
		}

		scoreJoyState1 = readjoystick1();
		scoreJoyState2 = readjoystick2();
	}

	SetRGB4(vp, 0, 0, 5, 5);
	stopGameOverMusic();
	if (castles[CASTLE_LOWER_LEFT].inputType == Joystick1) {
		if (castles[CASTLE_LOWER_LEFT].joyState == 2) {
			drawPlayfield();
			resetGame();
			whichDirection();
			return;
		}
	} else {
		WaitTOF();
		readPaddle(Paddle1);
		WaitTOF();
		readPaddle(Paddle1);
		if (castles[CASTLE_LOWER_LEFT].axises.pos < 5) {
			drawPlayfield();
			resetGame();
			whichDirection();
			return;
		}
	}
	resetGame();
	roundNo = 0;
	drawPlayfield();
	whichDirection();
}

/**
 * Reset game.
 */
void resetGame() {
	for(int i=0;i<4;i++) {
		castles[i].remainingBombs = 9;
		castles[i].eatSubTimer = 0;
		castles[i].actualAxis = Horizontal;
		castles[i].lastDrawnAxis[0] = (PaddleAxis)0;
		castles[i].lastDrawnAxis[1] = (PaddleAxis)0;
		castles[i].lastDrawnImage[0] = NULL;
		castles[i].lastDrawnImage[1] = NULL;
		castles[i].isDestroyed = FALSE;
		castles[i].skullIsShown = FALSE;
		switch(i) {
		case CASTLE_LOWER_LEFT:
			castles[i].axises.length = 190;
			castles[i].axises.edge = 111;
			castles[i].axises.xOffset = 4;
			castles[i].axises.yOffset = resolutionY - 169;
			castles[i].axises.xAxis = PADDLE_X_OFFSET_VERTICAL_LEFT;
			castles[i].axises.yAxis = resolutionY - PADDLES_Y_OFFSET_HORIZONTAL_BOTTOM;
			castles[i].posX = PADDLE_X_OFFSET_HORIZONTAL_LEFT;
			castles[i].posY = castles[i].axises.yAxis;
			castles[i].axises.pos = 91;
			castles[i].innerSanctum.minX = 0;
			castles[i].innerSanctum.minY = resolutionY - 32;
			castles[i].innerSanctum.maxX = 48;
			castles[i].innerSanctum.maxY = resolutionY;
			break;
		case CASTLE_LOWER_RIGHT:
			castles[i].axises.length = 189;
			castles[i].axises.edge = 79;
			castles[i].axises.xOffset = PADDLE_X_OFFSET_VERTICAL_RIGHT - 79;
			castles[i].axises.yOffset = (resolutionY - 21) * -1;
			castles[i].axises.xAxis = PADDLE_X_OFFSET_VERTICAL_RIGHT;
			castles[i].axises.yAxis = resolutionY - PADDLES_Y_OFFSET_HORIZONTAL_BOTTOM;
			castles[i].posX = PADDLE_X_OFFSET_HORIZONTAL_RIGHT;
			castles[i].posY = castles[i].axises.yAxis;
			castles[i].axises.pos = 79 + (PADDLE_X_OFFSET_HORIZONTAL_RIGHT - PADDLE_X_OFFSET_VERTICAL_RIGHT);
			castles[i].innerSanctum.minX = resolutionX - 48;
			castles[i].innerSanctum.minY = resolutionY - 32;
			castles[i].innerSanctum.maxX = resolutionX;
			castles[i].innerSanctum.maxY = resolutionY;
			break;
		case CASTLE_UPPER_LEFT:
			castles[i].axises.length = 190;
			castles[i].axises.edge = 111;
			castles[i].axises.xOffset = 4;
			castles[i].axises.yOffset = -158;
			castles[i].axises.xAxis = PADDLE_X_OFFSET_VERTICAL_LEFT;
			castles[i].axises.yAxis = PADDLE_Y_OFFSET_HORIZONTAL_TOP;
			castles[i].posX = PADDLE_X_OFFSET_HORIZONTAL_LEFT;
			castles[i].posY = castles[i].axises.yAxis;
			castles[i].axises.pos = 91;
			castles[i].innerSanctum.minX = 0;
			castles[i].innerSanctum.minY = 0;
			castles[i].innerSanctum.maxX = 48;
			castles[i].innerSanctum.maxY = 32;
			break;
		case CASTLE_UPPER_RIGHT:
			castles[i].axises.length = 189;
			castles[i].axises.edge = 79;
			castles[i].axises.xOffset = PADDLE_X_OFFSET_VERTICAL_RIGHT - 79;
			castles[i].axises.yOffset = 10;
			castles[i].axises.xAxis = PADDLE_X_OFFSET_VERTICAL_RIGHT;
			castles[i].axises.yAxis = PADDLE_Y_OFFSET_HORIZONTAL_TOP;
			castles[i].posX = PADDLE_X_OFFSET_HORIZONTAL_RIGHT;
			castles[i].posY = castles[i].axises.yAxis;
			castles[i].axises.pos = 79 + (PADDLE_X_OFFSET_HORIZONTAL_RIGHT - PADDLE_X_OFFSET_VERTICAL_RIGHT);
			castles[i].innerSanctum.minX = resolutionX - 48;
			castles[i].innerSanctum.minY = 0;
			castles[i].innerSanctum.maxX = resolutionX;
			castles[i].innerSanctum.maxY = 32;
			break;
		}
		if (castles[i].bob) {
			resetNativeBob(castles[i].bob);
			changeImage(castles[i].bob, castles[i].paddleHorizontal);
			castles[i].bob->x = castles[i].posX;
			castles[i].bob->y = castles[i].posY;
		}
	}
	for(int i=0;i<NUMBER_OF_BALLS;i++) {
		ball[i].hold = CASTLE_NONE;
		ball[i].holdold = CASTLE_NONE;
		ball[i].bombflag = 0;
		ball[i].release = 0;
		ball[i].cycloneAniCounter = 0;
		ball[i].stoneexplosion = 0;
		ball[i].collisionDelay = 0;
	}
	ballinplay = 0;
	resetAI();
	startGameMusic();
	if (hiddenRastPorts[0] && hiddenRastPorts[1]) {
		drawAllInnerSanctums(hiddenRastPorts[0]);
		drawAllInnerSanctums(hiddenRastPorts[1]);
	}
	resetFPSTracker();
}

void exitGame(void) {
	dprintf("%s: closingSprites\n", __FUNCTION__);
	closeSprites();
	dprintf("%s: closingAnimation\n", __FUNCTION__);
	closeAnimation();
	dprintf("%s: closingBalls\n", __FUNCTION__);
	closeBalls();
	dprintf("%s: closingBobs\n", __FUNCTION__);
	closeBobs();
	dprintf("%s: closingTilse\n", __FUNCTION__);
	closeTiles();
	dprintf("%s: closingModPlayer\n", __FUNCTION__);
	closeModPlayer();
	dprintf("%s: closingSoundFX\n", __FUNCTION__);
	closeSoundFX();
	dprintf("%s: closingScreen\n", __FUNCTION__);
	closeScreen();
	dprintf("%s: closingKeyboardDevice\n", __FUNCTION__);
	closeKeyboardDevice();
	closeFPSTimer();
	unloadDragonAssets();
	unloadCoreAssets();
	closeDebugLog();
	restoreWorkingDir();
	exit(0);
}

