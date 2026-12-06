/**
 * Crusader - a Warlords-like castle defense game for the Amiga.
 *
 * Originally written by Shorty in 1986/87 on a humble Amiga 1000,
 * overhauled and polished in 2020-2026.
 * 
 * Thanks go out to:
 * 
 * - Stefan Franke for his Amiga gcc port
 * - Frank Wille for his ptplayer
 *
 * Free for everyone under the Apache 2.0 license.
 */


#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <proto/exec.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include <proto/dos.h>
#include <dos/dos.h>
#include <workbench/startup.h>
#include <hardware/custom.h>
#include "crusader.h"
#include "castle.h"
#include "game.h"
#include "title.h"
#include "ai.h"
#include "system.h"
#include "sfx.h"
#include "tiles.h"
#include "animation.h"
#include "copper.h"
#include "sprite.h"
#include "bob.h"
#include "joystick.h"
#include "debug.h"
#include "scores.h"
#include "keyboard_input.h"
#include "paddle.h"
#include "module.h"
#include "modplayer.h"
#include "ilbmr.h"
#include "gothic_font.h"
#include "asset_loader.h"
#include <devices/timer.h>
#include <clib/alib_protos.h>

extern struct Custom custom;

/* Ensure libnix allocates a safe 32 KB stack even when booted from a bare 4 KB Kickstart 1.3 CLI */
unsigned long __stack = 32768;

static UWORD clxdat __attribute__((used)) = 0;

/* =========================================================================
 * Frames Per Second (FPS) Counter & Timer Subsystem
 * ========================================================================= */
static struct MsgPort *timerMP = NULL;
static struct timerequest *timerIO = NULL;
static BOOL timerDeviceOpened = FALSE;

static BOOL showFPS = FALSE;
static BOOL f9PrevState = FALSE;
static BOOL f10PrevState = FALSE;
static BOOL f3PrevState = FALSE;
static BOOL f4PrevState = FALSE;
static BOOL f5PrevState = FALSE;
static BOOL f6PrevState = FALSE;
static BOOL fpsDrawn[2] = { FALSE, FALSE };
static BOOL fpsDirty[2] = { TRUE, TRUE };
static char fpsBuffer[16] = "FPS: --";
static ULONG lastSec = 0;
static ULONG lastMicro = 0;
static UWORD fpsFramesCount = 0;
static ULONG paceLastSec = 0;
static ULONG paceLastMicro = 0;
static BOOL paceInitialized = FALSE;

BOOL initFPSTimer(void) {
	if ((timerMP = CreatePort(NULL, 0))) {
		if ((timerIO = (struct timerequest *) CreateExtIO(timerMP, sizeof(struct timerequest)))) {
			if (OpenDevice("timer.device", UNIT_MICROHZ, (struct IORequest *) timerIO, 0) == 0) {
				timerDeviceOpened = TRUE;
				return TRUE;
			}
			DeleteExtIO((struct IORequest *) timerIO);
			timerIO = NULL;
		}
		DeletePort(timerMP);
		timerMP = NULL;
	}
	return FALSE;
}

void closeFPSTimer(void) {
	if (timerDeviceOpened && timerIO) {
		CloseDevice((struct IORequest *) timerIO);
		timerDeviceOpened = FALSE;
	}
	if (timerIO) {
		DeleteExtIO((struct IORequest *) timerIO);
		timerIO = NULL;
	}
	if (timerMP) {
		DeletePort(timerMP);
		timerMP = NULL;
	}
}

void resetFPSTracker(void) {
	fpsDrawn[0] = FALSE;
	fpsDrawn[1] = FALSE;
	fpsDirty[0] = TRUE;
	fpsDirty[1] = TRUE;
	paceInitialized = FALSE;
}

/**
 * In 25 FPS (2x step) mode, ensures each rendered frame spans at least 2 VBlanks
 * (40 ms PAL / 33.3 ms NTSC) without ever adding a 3rd VBlank if rendering already
 * took > 1 VBlank. This eliminates 25<->50 FPS speed surges completely.
 */
static void pace25FpsFrame(void) {
	if (!use25FpsMode) {
		paceInitialized = FALSE;
		return;
	}
	if (timerDeviceOpened && timerIO) {
		timerIO->tr_node.io_Command = TR_GETSYSTIME;
		DoIO((struct IORequest *) timerIO);
		ULONG curSec = timerIO->tr_time.tv_secs;
		ULONG curMicro = timerIO->tr_time.tv_micro;

		if (paceInitialized) {
			LONG diffSec = (LONG)(curSec - paceLastSec);
			LONG diffMicro = (LONG)(curMicro - paceLastMicro);
			if (diffMicro < 0) {
				diffMicro += 1000000L;
				diffSec -= 1;
			}
			LONG minUs = palSystem ? 28000L : 24000L;
			if (diffSec == 0 && diffMicro < minUs) {
				WaitTOF();
				timerIO->tr_node.io_Command = TR_GETSYSTIME;
				DoIO((struct IORequest *) timerIO);
				curSec = timerIO->tr_time.tv_secs;
				curMicro = timerIO->tr_time.tv_micro;
			}
		}
		paceLastSec = curSec;
		paceLastMicro = curMicro;
		paceInitialized = TRUE;
	} else {
		WaitTOF();
	}
}

static void toggleFPS(void) {
	showFPS = !showFPS;
	fpsDirty[0] = TRUE;
	fpsDirty[1] = TRUE;
	if (showFPS) {
		fpsFramesCount = 0;
		if (timerDeviceOpened && timerIO) {
			timerIO->tr_node.io_Command = TR_GETSYSTIME;
			DoIO((struct IORequest *) timerIO);
			lastSec = timerIO->tr_time.tv_secs;
			lastMicro = timerIO->tr_time.tv_micro;
		}
		fmtPrefixStr(fpsBuffer, "FPS: --", NULL);
	}
}

void checkFPSToggle(void) {
	if (demoModeActive) return;
	AmigaKey key = keyboardAbortCheck(&exitGame);
	if (debugMode) {
		BOOL f9Down = (key == F9) || (keyMatrix && (keyMatrix[0x58 >> 3] & (1 << (0x58 % 8))));
		if (f9Down && !f9PrevState) {
			use25FpsMode = !use25FpsMode;
			paceInitialized = FALSE;
			fpsFramesCount = 24;
		}
		f9PrevState = f9Down;
	}

	BOOL f10Down = (key == F10) || (keyMatrix && (keyMatrix[0x59 >> 3] & (1 << (0x59 % 8))));
	if (f10Down && !f10PrevState) {
		toggleFPS();
	}
	f10PrevState = f10Down;
}

static void updateFPS(void) {
	if (!showFPS) return;

	fpsFramesCount++;
	if (fpsFramesCount >= 25) {
		if (timerDeviceOpened && timerIO) {
			timerIO->tr_node.io_Command = TR_GETSYSTIME;
			DoIO((struct IORequest *) timerIO);
			ULONG curSec = timerIO->tr_time.tv_secs;
			ULONG curMicro = timerIO->tr_time.tv_micro;

			LONG diffSec = (LONG)(curSec - lastSec);
			LONG diffMicro = (LONG)(curMicro - lastMicro);
			if (diffMicro < 0) {
				diffMicro += 1000000L;
				diffSec -= 1;
			}
			ULONG totalMicros = (ULONG)(diffSec * 1000000L + diffMicro);
			if (diffSec >= 0 && totalMicros > 0) {
				ULONG fps = ((ULONG)fpsFramesCount * 1000000UL + (totalMicros / 2)) / totalMicros;
				if (fps > 99) fps = 99;
				char suf[8];
				int sp = 0;
				if (use25FpsMode) { suf[sp++] = ' '; suf[sp++] = '2'; suf[sp++] = 'X'; }
				suf[sp++] = ' ';
				suf[sp++] = isCopperFastSwapActive() ? 'C' : '-';
				suf[sp++] = isLandscapeBlitterActive() ? 'B' : '-';
				suf[sp] = '\0';
				fmtPrefixIntSuffix(fpsBuffer, "FPS: ", (LONG)fps, 2, suf);
				fpsDirty[0] = TRUE;
				fpsDirty[1] = TRUE;
			}
			lastSec = curSec;
			lastMicro = curMicro;
		} else {
			/* Fallback to nominal refresh rate */
			ULONG nominal = isPAL() ? 50 : 60;
			fmtPrefixIntSuffix(fpsBuffer, "FPS: ", (LONG)nominal, 2, use25FpsMode ? " 2X" : NULL);
			fpsDirty[0] = TRUE;
			fpsDirty[1] = TRUE;
		}
		fpsFramesCount = 0;
	}
}

static BOOL doesBallOverlapFPS(int bufIdx) {
	for (int b = 0; b <= ballinplay; b++) {
		if (ball[b].posY < 24) return TRUE;
		if (ball[b].bob && !ball[b].bob->firstFrame[bufIdx] && ball[b].bob->oldY[bufIdx] < 24) {
			return TRUE;
		}
	}
	return FALSE;
}

void eraseFPS(struct RastPort *rp) {
	if (!rp) return;
	int bufIdx = (rp == hiddenRastPorts[1]) ? 1 : 0;
	if (!fpsDrawn[bufIdx]) return;
	/* Only erase if FPS display was turned off, the text changed, or a ball is near the top */
	if (!showFPS || fpsDirty[bufIdx] || doesBallOverlapFPS(bufIdx)) {
		copyLandscapeRect(96, 0, 128, 16, rp);
		fpsDrawn[bufIdx] = FALSE;
		fpsDirty[bufIdx] = TRUE;
	}
}

void drawFPS(struct RastPort *rp) {
	if (!showFPS || !rp) return;
	int bufIdx = (rp == hiddenRastPorts[1]) ? 1 : 0;

	updateFPS();

	if (!fpsDrawn[bufIdx] || fpsDirty[bufIdx]) {
		if (fpsDrawn[bufIdx]) {
			copyLandscapeRect(96, 0, 128, 16, rp);
		}
		WORD startX = (resolutionX - (WORD)strlen(fpsBuffer) * GOTHIC_FONT_WIDTH) / 2;
		drawGothicLine(rp, startX, 2, fpsBuffer, 18, GOTHIC_TRANSPARENT);
		fpsDrawn[bufIdx] = TRUE;
		fpsDirty[bufIdx] = FALSE;
	}
}

static BOOL doesBallOverlapPaddleBuf(short castleIdx, int bufIdx) {
	if (castles[castleIdx].isDestroyed || !castles[castleIdx].bob) return FALSE;

	WORD px = castles[castleIdx].posX;
	WORD py = castles[castleIdx].posY;
	WORD pw = castles[castleIdx].bob->width;
	WORD ph = castles[castleIdx].bob->height;

	/* 24px safety margin accounts for 16x16 tile-aligned erasures around ball/paddle */
	WORD minX = px - 24;
	WORD maxX = px + pw + 24;
	WORD minY = py - 24;
	WORD maxY = py + ph + 24;

	for (int b = 0; b <= ballinplay; b++) {
		if (ball[b].posX < maxX && ball[b].posX + BALL_WIDTH > minX &&
		    ball[b].posY < maxY && ball[b].posY + BALL_HEIGHT > minY) {
			return TRUE;
		}
		if (ball[b].bob && !ball[b].bob->firstFrame[bufIdx]) {
			WORD ox = ball[b].bob->oldX[bufIdx];
			WORD oy = ball[b].bob->oldY[bufIdx];
			if (ox < maxX && ox + BALL_WIDTH > minX &&
			    oy < maxY && oy + BALL_HEIGHT > minY) {
				return TRUE;
			}
		}
	}

	return FALSE;
}

static BOOL demoBannerDrawn[2] = { FALSE, FALSE };

void eraseDemoBanner(struct RastPort *rp) {
	if (!rp) return;
	int bufIdx = (rp == hiddenRastPorts[1]) ? 1 : 0;
	if (demoBannerDrawn[bufIdx]) {
		copyLandscapeRect(114, 2, 92, 10, rp);
		demoBannerDrawn[bufIdx] = FALSE;
	}
}

void drawDemoBanner(struct RastPort *rp) {
	if (!demoModeActive || !rp) return;
	int bufIdx = (rp == hiddenRastPorts[1]) ? 1 : 0;

	/* Draw DEMO MODE at top in Bright Gold (pen 18) transparently with 1px black drop shadow */
	WORD demoX = (resolutionX - 9 * GOTHIC_FONT_WIDTH) / 2;
	drawGothicLine(rp, demoX + 1, 3, "DEMO MODE", 3, GOTHIC_TRANSPARENT);
	drawGothicLine(rp, demoX, 2, "DEMO MODE", 18, GOTHIC_TRANSPARENT);
	demoBannerDrawn[bufIdx] = TRUE;
}

void runGameFrame(void) {
	int bufIdx = (currentHiddenRP == hiddenRastPorts[1]) ? 1 : 0;

	// A. MOVE PADDLES FIRST so we can skip erase+redraw for stationary paddles far from the ball
	for (int i = 0; i < 4; i++) {
		movePaddle(&castles[i]);
	}

	BOOL explActive = isExplosionActive();
	BOOL stoneExpl = (ball[0].stoneexplosion > 0) || (ballinplay == 1 && ball[1].stoneexplosion > 0);
	BOOL paddleDirty[4];
	for (int i = 0; i < 4; i++) {
		struct NativeBob *pb = castles[i].bob;
		if (!pb || castles[i].isDestroyed) {
			paddleDirty[i] = FALSE;
		} else if (pb->firstFrame[bufIdx] ||
		           pb->x != pb->oldX[bufIdx] ||
		           pb->y != pb->oldY[bufIdx] ||
		           castles[i].lastDrawnAxis[bufIdx] != castles[i].actualAxis ||
		           castles[i].lastDrawnImage[bufIdx] != pb->sourceImage ||
		           explActive || stoneExpl ||
		           doesBallOverlapPaddleBuf(i, bufIdx)) {
			paddleDirty[i] = TRUE;
		} else {
			paddleDirty[i] = FALSE;
		}
	}

	// B. ERASE: Restore background in reverse order of drawing
	eraseDemoBanner(currentHiddenRP);
	eraseFPS(currentHiddenRP);
	eraseExplosion(currentHiddenRP);
	if (ballinplay == 1) {
		eraseNativeBob(ball[1].bob, currentHiddenRP);
	}
	eraseNativeBob(ball[0].bob, currentHiddenRP);
	for (int i = 3; i >= 0; i--) {
		if (paddleDirty[i]) {
			eraseNativeBob(castles[i].bob, currentHiddenRP);
		}
	}

	rotatebomb(&ball[0]);
	moveBall(&ball[0], TRUE);
	isAnyCastleDestroyed(&ball[0], currentHiddenRP);
	if (ball[0].release == 1) {
		moveBall(&ball[0], FALSE);
		isAnyCastleDestroyed(&ball[0], currentHiddenRP);
	}

	if (ballinplay == 1) {
		rotatebomb(&ball[1]);
		moveBall(&ball[1], FALSE);
		isAnyCastleDestroyed(&ball[1], currentHiddenRP);
		if (ball[1].release == 1) {
			moveBall(&ball[1], FALSE);
			isAnyCastleDestroyed(&ball[1], currentHiddenRP);
		}
	}
	checkBallToBallCollision();
	updateExplosion();

	/* In locked 25 FPS mode (auto-enabled on 7 MHz 68000/68010), run a 2nd full
	 * physics/collision sub-step so real-world ball & paddle speed match 50 FPS exactly
	 * with zero collision tunneling. Reuse sub-step 0's joyState for paddles to avoid
	 * running AI and hardware input reads twice per frame. */
	if (use25FpsMode) {
		for (int i = 0; i < 4; i++) {
			if (!castles[i].isDestroyed) {
				calculatePaddlePosition(&castles[i]);
				if (castles[i].bob) {
					castles[i].bob->x = castles[i].posX;
					castles[i].bob->y = castles[i].posY;
				}
			}
		}
		rotatebomb(&ball[0]);
		moveBall(&ball[0], FALSE);
		isAnyCastleDestroyed(&ball[0], currentHiddenRP);
		if (ball[0].release == 1) {
			moveBall(&ball[0], FALSE);
			isAnyCastleDestroyed(&ball[0], currentHiddenRP);
		}
		if (ballinplay == 1) {
			rotatebomb(&ball[1]);
			moveBall(&ball[1], FALSE);
			isAnyCastleDestroyed(&ball[1], currentHiddenRP);
			if (ball[1].release == 1) {
				moveBall(&ball[1], FALSE);
				isAnyCastleDestroyed(&ball[1], currentHiddenRP);
			}
		}
		checkBallToBallCollision();
		updateExplosion();
	}

	checkRoundOver();

	/* Re-check if any skipped paddle became dirty during ball/collision/2nd-step updates */
	BOOL postExpl = isExplosionActive();
	for (int i = 0; i < 4; i++) {
		if (!paddleDirty[i] && castles[i].bob && !castles[i].isDestroyed) {
			struct NativeBob *pb = castles[i].bob;
			if (pb->x != pb->oldX[bufIdx] ||
			    pb->y != pb->oldY[bufIdx] ||
			    castles[i].lastDrawnAxis[bufIdx] != castles[i].actualAxis ||
			    castles[i].lastDrawnImage[bufIdx] != pb->sourceImage ||
			    postExpl || doesBallOverlapPaddleBuf(i, bufIdx)) {
				eraseNativeBob(pb, currentHiddenRP);
				paddleDirty[i] = TRUE;
			}
		}
	}

	if (!demoModeActive) {
		AmigaKey key = keyboardAbortCheck(&exitGame);

		BOOL f10Down = (key == F10) || (keyMatrix && (keyMatrix[0x59 >> 3] & (1 << (0x59 % 8))));
		if (f10Down && !f10PrevState) {
			toggleFPS();
		}
		f10PrevState = f10Down;

		if (debugMode) {
			BOOL f9Down = (key == F9) || (keyMatrix && (keyMatrix[0x58 >> 3] & (1 << (0x58 % 8))));
			if (f9Down && !f9PrevState) {
				use25FpsMode = !use25FpsMode;
				paceInitialized = FALSE;
			}
			f9PrevState = f9Down;

			BOOL f6Down = (key == F6) || (keyMatrix && (keyMatrix[0x55 >> 3] & (1 << (0x55 % 8))));
			if (f6Down && !f6PrevState) {
				castles[CASTLE_LOWER_LEFT].isDestroyed = FALSE;
				castleDestroyed(CASTLE_LOWER_LEFT, currentHiddenRP);
			}
			f6PrevState = f6Down;

			BOOL f3Down = (key == F3) || (keyMatrix && (keyMatrix[0x52 >> 3] & (1 << (0x52 % 8))));
			if (f3Down && !f3PrevState) {
				castles[CASTLE_LOWER_RIGHT].isDestroyed = FALSE;
				castleDestroyed(CASTLE_LOWER_RIGHT, currentHiddenRP);
			}
			f3PrevState = f3Down;

			BOOL f4Down = (key == F4) || (keyMatrix && (keyMatrix[0x53 >> 3] & (1 << (0x53 % 8))));
			if (f4Down && !f4PrevState) {
				castles[CASTLE_UPPER_LEFT].isDestroyed = FALSE;
				castleDestroyed(CASTLE_UPPER_LEFT, currentHiddenRP);
			}
			f4PrevState = f4Down;

			BOOL f5Down = (key == F5) || (keyMatrix && (keyMatrix[0x54 >> 3] & (1 << (0x54 % 8))));
			if (f5Down && !f5PrevState) {
				castles[CASTLE_UPPER_RIGHT].isDestroyed = FALSE;
				castleDestroyed(CASTLE_UPPER_RIGHT, currentHiddenRP);
			}
			f5PrevState = f5Down;

			if (key == F1) {
				roundWon();
				return;
			} else if (key == F2) {
				gameOver();
				return;
			}
		}
	}

	// C. DRAW: Render bobs at their new positions onto the hidden buffer
	for(int i = 0; i < 4; i++) {
		if (paddleDirty[i] && castles[i].bob && !castles[i].isDestroyed) {
			drawNativeBob(castles[i].bob, currentHiddenRP);
			castles[i].lastDrawnAxis[bufIdx] = castles[i].actualAxis;
			castles[i].lastDrawnImage[bufIdx] = castles[i].bob->sourceImage;
		}
	}
	drawNativeBob(ball[0].bob, currentHiddenRP);
	if (ballinplay == 1) {
		drawNativeBob(ball[1].bob, currentHiddenRP);
	}
	drawExplosion(currentHiddenRP);
	drawFPS(currentHiddenRP);
	drawDemoBanner(currentHiddenRP);

	// D. HARDWARE SPRITES: Update and position damage arrows
	updateDamageArrows();

	// =================================================================
	// STEP 3: FLIP WORK PLANES & TIMING SYNCHRONISATION
	// =================================================================
	toggleDoubleBuffer(TRUE); // True double buffering is active now!
	pace25FpsFrame();
}

static void runDemoMode(void) {
	InputType savedInputs[4];
	for (int i = 0; i < 4; i++) {
		savedInputs[i] = castles[i].inputType;
	}

	castles[CASTLE_LOWER_LEFT].inputType = Computer1;
	castles[CASTLE_LOWER_RIGHT].inputType = Computer2;
	castles[CASTLE_UPPER_LEFT].inputType = Computer3;
	castles[CASTLE_UPPER_RIGHT].inputType = Computer4;

	demoModeActive = TRUE;
	demoOver = FALSE;
	roundNo = 0;

	drawPlayfield();
	resetGame();
	whichDirection();

	WORD demoTimer = 0;
	const WORD DEMO_MAX_FRAMES = 1200; /* ~24s at 50 FPS */

	while (!demoOver && demoTimer < DEMO_MAX_FRAMES) {
		demoTimer++;

		BYTE j1 = readjoystick1();
		BYTE j2 = readjoystick2();
		AmigaKey k = keyboardAbortCheck(&exitGame);

		BOOL returnPressed = (keyMatrix && (keyMatrix[0x44 >> 3] & (1 << (0x44 % 8))));
		if (firePressed(j1) || firePressed(j2) || k != NONE || returnPressed) {
			/* User interrupted demo to play! */
			demoModeActive = FALSE;
			stopGameMusic();
			removeBiomeCopperGradient();
			stopScreenQuake();
			hideAllDamageArrows();

			for (int i = 0; i < 4; i++) {
				castles[i].inputType = savedInputs[i];
			}

			WaitTOF();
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

			clearRP(&screen->RastPort);
			Delay(5);
			optionScreen();
			drawPlayfield();
			resetGame();
			whichDirection();
			return;
		}

		runGameFrame();
	}

	/* Demo finished on its own: clean up and return to title loop */
	demoModeActive = FALSE;
	stopGameMusic();
	removeBiomeCopperGradient();
	stopScreenQuake();
	hideAllDamageArrows();

	for (int i = 0; i < 4; i++) {
		castles[i].inputType = savedInputs[i];
	}
}

/********** Working Directory Setup (Workbench & CLI) *********/

static BPTR origCurrentDir = 0;
static BPTR ownedProgramDirLock = 0;
static BOOL changedCurrentDir = FALSE;

static void initWorkingDir(int argc, char **argv) {
	/* 1. Workbench launch: argc == 0, argv points to struct WBStartup */
	if (argc == 0 && argv != NULL) {
		struct WBStartup *wbMsg = (struct WBStartup *)argv;
		if (wbMsg->sm_NumArgs > 0 && wbMsg->sm_ArgList != NULL && wbMsg->sm_ArgList[0].wa_Lock) {
			origCurrentDir = CurrentDir(wbMsg->sm_ArgList[0].wa_Lock);
			changedCurrentDir = TRUE;
			return;
		}
	}

	/* 2. CLI launch: if "assets" is already in the current directory, keep it */
	BPTR testLock = Lock((CONST_STRPTR)"assets", ACCESS_READ);
	if (testLock) {
		UnLock(testLock);
		return;
	}

	/* 3. CLI launch from another directory: extract directory prefix from argv[0] */
	if (argc > 0 && argv != NULL && argv[0] != NULL) {
		const char *p = argv[0];
		const char *lastSep = NULL;
		while (*p) {
			if (*p == '/' || *p == ':') {
				lastSep = p;
			}
			p++;
		}
		if (lastSep != NULL) {
			/* Keep ':' (e.g. "DH0:"), strip trailing '/' (in AmigaDOS trailing '/' means parent) */
			ULONG dirLen = (ULONG)(lastSep - argv[0]) + ((*lastSep == ':') ? 1 : 0);
			if (dirLen > 0 && dirLen < 256) {
				char dirBuf[256];
				CopyMem((APTR)argv[0], dirBuf, dirLen);
				dirBuf[dirLen] = '\0';
				BPTR dirLock = Lock((CONST_STRPTR)dirBuf, ACCESS_READ);
				if (dirLock) {
					origCurrentDir = CurrentDir(dirLock);
					ownedProgramDirLock = dirLock;
					changedCurrentDir = TRUE;
				}
			}
		}
	}
}

void restoreWorkingDir(void) {
	if (changedCurrentDir) {
		CurrentDir(origCurrentDir);
		changedCurrentDir = FALSE;
	}
	if (ownedProgramDirLock) {
		UnLock(ownedProgramDirLock);
		ownedProgramDirLock = 0;
	}
}

/********** Mainloop *********/

int main(int argc, char **argv) {
	initWorkingDir(argc, argv);

	if (argc > 1 && argv != NULL) {
		for (int i = 1; i < argc; i++) {
			if (argv[i] != NULL && strcmp(argv[i], "--debug") == 0) {
				debugMode = TRUE;
			}
		}
	}

	dprintf("Starting up...\n");

	if(!openScreen()) {
		closeScreen();
		closeDebugLog();
		restoreWorkingDir();
		exit(1);
	}
	initCpuDetection();
	if(!loadCoreAssets()) {
		exitGame();
	}
	if(!initKeyboardDevice()) {
		exitGame();
	}
	initFPSTimer();
	
	initModPlayer();

	if(!initSoundFX()) {
		exitGame();
	}

	if(!initTiles()) {
		exitGame();
	}
	
	struct BitMap explosionImage;
	BitMapHeader explosionHeader = loadImage("assets/explosion.lbm", &explosionImage);
	if(explosionHeader.nPlanes > 0) {
		dprintf("OpenScreen currentHiddenRP=%d, bitMap=%d, depth=%d\n", currentHiddenRP, currentHiddenRP->BitMap, currentHiddenRP->BitMap->Depth);
		if(!initBalls(&explosionImage, currentHiddenRP)) {
			dprintf("%s: initBalls failed :-(\n", __FUNCTION__);
			freeBitMap(&explosionImage);
			exitGame();
		}
	}
	freeBitMap(&explosionImage);

	if(!initAnimation()) {
		exitGame();
	}

	if(!initSprites()) {
		exitGame();
	}
	loadScores();

#ifdef _ROM13
	/**
	 * Removes Intuitions Input-Handler, as it interferes with paddles :-(
	 */
	struct Task *inputDevice = FindTask("input.device");
	RemTask(inputDevice);
#endif

	for (;;) {
		TitleAction action = showTitle();
		if (action == TITLE_ACTION_DEMO) {
			runDemoMode();
		} else {
			drawPlayfield();
			resetGame();
			whichDirection();

			for (;;) {
				runGameFrame();
			}
		}
	}

	exitGame();
	return 0;
}

/**
 * Moves ball and checks for collision.
 */
void moveBall(struct Ball* ball, BOOL readCollisionRegister) {
	if (readCollisionRegister) {
		clxdat = custom.clxdat;
	} else {
		clxdat = 0;
	}
	if (ball->stoneexplosion > 0) {
		breakStone(ball, NULL);
		return;
	}
	if (ball->hold != CASTLE_NONE) {
		Holdball(ball);
		throwBomb(ball);
		ball->holdold = CASTLE_NONE;
		return;
	}

	animateBall(ball);

	checkArenaBoundaryCollision(ball);

	setBallPosition(ball);

	/*********** Collisionsdetection only done when coldelay == 0 ***/
	if (ball->collisionDelay == 0) {
		Tile *tile = checkForBackgroundCollision(ball);
		if (tile) {
			/* Step back out of the tile so ball is never positioned inside an intact tile */
			ball->posX -= ball->velocityX;
			ball->posY -= ball->velocityY;
			setBallPosition(ball);

			ball->lastVelocityX = ball->velocityX;
			ball->lastVelocityY = ball->velocityY;

			ball->stoneexplosion = BALL_EXPLOSION_TIME;
			ball->release = 0;
			changeBallTo(ball, EMPTY);
			breakStone(ball, tile);
			return;
		}

		short padcol = checkPaddleCollision(ball);
		if (padcol >= 0) {
			if (firePressed(castles[padcol].joyState) && !ballHoldByCastle(padcol)) {
				ball->hold = padcol;
				ball->release = 0;
				castles[padcol].skullIsShown = TRUE;
				changeImage(castles[padcol].bob, castles[padcol].skull);
				changeBallTo(ball, EMPTY);
				Holdball(ball);
				return;
			}
			paddleReflect(ball, padcol);
			return;
		}
	} else {
		if (ball->collisionDelay == 1) {
			clxdat = custom.clxdat;
		}
		ball->collisionDelay--;
	}
}

/******** Routine wenn Ball gehalten wird *******/

void Holdball(struct Ball *ball) {
	if (ball->hold == CASTLE_LOWER_LEFT) {
		if (firePressed(castles[CASTLE_LOWER_LEFT].joyState)) {
			ball->posX = castles[CASTLE_LOWER_LEFT].posX;
			ball->posY = castles[CASTLE_LOWER_LEFT].posY;
			setBallPosition(ball);
			eatCastle(ball);
			return;
		} else {
			ball->release = 1;
			playFastThrow();
			ball->cycloneAniCounter = 0;
			ball->aniDelayCounter = 0;
			ball->holdold = CASTLE_LOWER_LEFT;
			castles[CASTLE_LOWER_LEFT].skullIsShown = FALSE;
			if (castles[CASTLE_LOWER_LEFT].actualAxis == Horizontal) {
				changeImage(castles[CASTLE_LOWER_LEFT].bob, castles[CASTLE_LOWER_LEFT].paddleHorizontal);
			} else {
				changeImage(castles[CASTLE_LOWER_LEFT].bob, castles[CASTLE_LOWER_LEFT].paddleVertical);
			}
			if (castles[CASTLE_LOWER_LEFT].inputType != Paddle1) {
				if (rightPressed(castles[CASTLE_LOWER_LEFT].joyState)) {
					if (castles[CASTLE_LOWER_LEFT].actualAxis == Horizontal) {
						changeBallTo(ball, DIR_UP_RIGHT);
					} else {
						changeBallTo(ball, DIR_DOWN_RIGHT);
					}
				} else if (leftPressed(castles[CASTLE_LOWER_LEFT].joyState)) {
					if (castles[CASTLE_LOWER_LEFT].actualAxis == Horizontal) {
						changeBallTo(ball, DIR_UP_LEFT);
					} else {
						changeBallTo(ball, DIR_UP_RIGHT);
					}
				} else {
					if (castles[CASTLE_LOWER_LEFT].actualAxis == Horizontal) {
						changeBallTo(ball, DIR_UP);
					} else {
						changeBallTo(ball, DIR_RIGHT);
					}
				}
				ball->collisionDelay = 11;
				ball->hold = CASTLE_NONE;
				return;
			}
			if (castles[CASTLE_LOWER_LEFT].inputType == Paddle1) {
				if (pot1 < pot1Previous) {
					if (castles[CASTLE_LOWER_LEFT].actualAxis == Horizontal) {
						changeBallTo(ball, DIR_UP_RIGHT);
					} else {
						changeBallTo(ball, DIR_DOWN_RIGHT);
					}
				} else if (pot1 > pot1Previous) {
					if (castles[CASTLE_LOWER_LEFT].actualAxis == Horizontal) {
						changeBallTo(ball, DIR_UP_LEFT);
					} else {
						changeBallTo(ball, DIR_UP_RIGHT);
					}
				} else {
					if (castles[CASTLE_LOWER_LEFT].actualAxis == Horizontal) {
						changeBallTo(ball, DIR_UP);
					} else {
						changeBallTo(ball, DIR_RIGHT);
					}
				}
				ball->collisionDelay = 11;
				ball->hold = CASTLE_NONE;
				return;
			}
		}
		return;
	}

	if (ball->hold == CASTLE_LOWER_RIGHT) {
		if (firePressed(castles[CASTLE_LOWER_RIGHT].joyState)) {
			ball->posX = castles[CASTLE_LOWER_RIGHT].posX;
			ball->posY = castles[CASTLE_LOWER_RIGHT].posY;
			setBallPosition(ball);
			eatCastle(ball);
			return;
		} else {
			ball->release = 1;
			playFastThrow();
			ball->cycloneAniCounter = 0;
			ball->aniDelayCounter = 0;
			ball->holdold = CASTLE_LOWER_RIGHT;
			castles[CASTLE_LOWER_RIGHT].skullIsShown = FALSE;
			if (castles[CASTLE_LOWER_RIGHT].actualAxis == Horizontal) {
				changeImage(castles[CASTLE_LOWER_RIGHT].bob, castles[CASTLE_LOWER_RIGHT].paddleHorizontal);
			} else {
				changeImage(castles[CASTLE_LOWER_RIGHT].bob, castles[CASTLE_LOWER_RIGHT].paddleVertical);
			}
			//ChangeSprite(vp, &sprite7, dead_data);
			//ChangeSprite(vp, &sprite7, leer2_data);
			if (castles[CASTLE_LOWER_RIGHT].inputType != Paddle2) {
				if (rightPressed(castles[CASTLE_LOWER_RIGHT].joyState)) {
					if (castles[CASTLE_LOWER_RIGHT].actualAxis == Horizontal) {
						changeBallTo(ball, DIR_UP_RIGHT);
					} else {
						changeBallTo(ball, DIR_UP_LEFT);
					}
				} else if (leftPressed(castles[CASTLE_LOWER_RIGHT].joyState)) {
					if (castles[CASTLE_LOWER_RIGHT].actualAxis == Horizontal) {
						changeBallTo(ball, DIR_UP_LEFT);
					} else {
						changeBallTo(ball, DIR_DOWN_LEFT);
					}
				} else {
					if (castles[CASTLE_LOWER_RIGHT].actualAxis == Horizontal) {
						changeBallTo(ball, DIR_UP);
					} else {
						changeBallTo(ball, DIR_LEFT);
					}
				}
				ball->collisionDelay = 11;
				ball->hold = CASTLE_NONE;
				return;
			}
			if (castles[CASTLE_LOWER_RIGHT].inputType == Paddle2) {
				if (pot2 < pot2Previous) {
					if (castles[CASTLE_LOWER_RIGHT].actualAxis == Horizontal) {
						changeBallTo(ball, DIR_UP_RIGHT);
					} else {
						changeBallTo(ball, DIR_UP_LEFT);
					}
				} else if (pot2 > pot2Previous) {
					if (castles[CASTLE_LOWER_RIGHT].actualAxis == Horizontal) {
						changeBallTo(ball, DIR_UP_LEFT);
					} else {
						changeBallTo(ball, DIR_DOWN_LEFT);
					}
				} else {
					if (castles[CASTLE_LOWER_RIGHT].actualAxis == Horizontal) {
						changeBallTo(ball, DIR_UP);
					} else {
						changeBallTo(ball, DIR_LEFT);
					}
				}
				ball->collisionDelay = 11;
				ball->hold = CASTLE_NONE;
				return;
			}
		}
		return;
	}

	if (ball->hold == CASTLE_UPPER_LEFT) {
		if (firePressed(castles[CASTLE_UPPER_LEFT].joyState)) {
			//printf("fire3 still pressed!\n");
			ball->posX = castles[CASTLE_UPPER_LEFT].posX;
			ball->posY = castles[CASTLE_UPPER_LEFT].posY;
			setBallPosition(ball);
			eatCastle(ball);
			return;
		} else {
			ball->release = 1;
			playFastThrow();
			ball->cycloneAniCounter = 0;
			ball->aniDelayCounter = 0;
			ball->holdold = CASTLE_UPPER_LEFT;
			castles[CASTLE_UPPER_LEFT].skullIsShown = FALSE;
			if (castles[CASTLE_UPPER_LEFT].actualAxis == Horizontal) {
				changeImage(castles[CASTLE_UPPER_LEFT].bob, castles[CASTLE_UPPER_LEFT].paddleHorizontal);
			} else {
				changeImage(castles[CASTLE_UPPER_LEFT].bob, castles[CASTLE_UPPER_LEFT].paddleVertical);
			}
			if (castles[CASTLE_UPPER_LEFT].inputType != Paddle3) {
				if (rightPressed(castles[CASTLE_UPPER_LEFT].joyState)) {
					if (castles[CASTLE_UPPER_LEFT].actualAxis == Horizontal) {
						changeBallTo(ball, DIR_DOWN_RIGHT);
					} else {
						changeBallTo(ball, DIR_UP_RIGHT);
					}
				} else if (leftPressed(castles[CASTLE_UPPER_LEFT].joyState)) {
					if (castles[CASTLE_UPPER_LEFT].actualAxis == Horizontal) {
						changeBallTo(ball, DIR_DOWN_LEFT);
					} else {
						changeBallTo(ball, DIR_DOWN_RIGHT);
					}
				} else {
					if (castles[CASTLE_UPPER_LEFT].actualAxis == Horizontal) {
						changeBallTo(ball, DIR_DOWN);
					} else {
						changeBallTo(ball, DIR_RIGHT);
					}
				}
				ball->collisionDelay = 11;
				ball->hold = CASTLE_NONE;
				return;
			}
			if (castles[CASTLE_UPPER_LEFT].inputType == Paddle3) {
				if (pot3 < pot3Previous) {
					if (castles[CASTLE_UPPER_LEFT].actualAxis == Horizontal) {
						changeBallTo(ball, DIR_DOWN_RIGHT);
					} else {
						changeBallTo(ball, DIR_UP_RIGHT);
					}
				} else if (pot3 > pot3Previous) {
					if (castles[CASTLE_UPPER_LEFT].actualAxis == Horizontal) {
						changeBallTo(ball, DIR_DOWN_LEFT);
					} else {
						changeBallTo(ball, DIR_DOWN_RIGHT);
					}
				} else {
					if (castles[CASTLE_UPPER_LEFT].actualAxis == Horizontal) {
						changeBallTo(ball, DIR_DOWN);
					} else {
						changeBallTo(ball, DIR_RIGHT);
					}
				}
				ball->collisionDelay = 11;
				ball->hold = CASTLE_NONE;
				return;
			}
		}
		return;
	}

	if (ball->hold == CASTLE_UPPER_RIGHT) {
		if (firePressed(castles[CASTLE_UPPER_RIGHT].joyState)) {
			ball->posX = castles[CASTLE_UPPER_RIGHT].posX;
			ball->posY = castles[CASTLE_UPPER_RIGHT].posY;
			setBallPosition(ball);
			eatCastle(ball);
			return;
		} else {
			ball->release = 1;
			playFastThrow();
			ball->cycloneAniCounter = 0;
			ball->aniDelayCounter = 0;
			ball->holdold = CASTLE_UPPER_RIGHT;
			castles[CASTLE_UPPER_RIGHT].skullIsShown = FALSE;
			if (castles[CASTLE_UPPER_RIGHT].actualAxis == Horizontal) {
				changeImage(castles[CASTLE_UPPER_RIGHT].bob, castles[CASTLE_UPPER_RIGHT].paddleHorizontal);
			} else {
				changeImage(castles[CASTLE_UPPER_RIGHT].bob, castles[CASTLE_UPPER_RIGHT].paddleVertical);
			}
			if (castles[CASTLE_UPPER_RIGHT].inputType != Paddle4) {
				if (rightPressed(castles[CASTLE_UPPER_RIGHT].joyState)) {
					if (castles[CASTLE_UPPER_RIGHT].actualAxis == Horizontal) {
						changeBallTo(ball, DIR_DOWN_RIGHT);
					} else {
						changeBallTo(ball, DIR_DOWN_LEFT);
					}
				} else if (leftPressed(castles[CASTLE_UPPER_RIGHT].joyState)) {
					if (castles[CASTLE_UPPER_RIGHT].actualAxis == Horizontal) {
						changeBallTo(ball, DIR_DOWN_LEFT);
					} else {
						changeBallTo(ball, DIR_UP_LEFT);
					}
				} else {
					if (castles[CASTLE_UPPER_RIGHT].actualAxis == Horizontal) {
						changeBallTo(ball, DIR_DOWN);
					} else {
						changeBallTo(ball, DIR_LEFT);
					}
				}
				ball->collisionDelay = 11;
				ball->hold = CASTLE_NONE;
				return;
			}
			if (castles[CASTLE_UPPER_RIGHT].inputType == Paddle4) {
				if (pot4 < pot4Previous) {
					if (castles[CASTLE_UPPER_RIGHT].actualAxis == Horizontal) {
						changeBallTo(ball, DIR_DOWN_RIGHT);
					} else {
						changeBallTo(ball, DIR_DOWN_LEFT);
					}
				} else if (pot4 > pot4Previous) {
					if (castles[CASTLE_UPPER_RIGHT].actualAxis == Horizontal) {
						changeBallTo(ball, DIR_DOWN_LEFT);
					} else {
						changeBallTo(ball, DIR_UP_LEFT);
					}
				} else {
					if (castles[CASTLE_UPPER_RIGHT].actualAxis == Horizontal) {
						changeBallTo(ball, DIR_DOWN);
					} else {
						changeBallTo(ball, DIR_LEFT);
					}
				}
				ball->collisionDelay = 11;
				ball->hold = CASTLE_NONE;
				return;
			}
		}
	}
}

/************ bei Hochgedruecktem Joystick Bombenwurf ********/
void throwBomb(struct Ball* ball) {
	if (castles[CASTLE_LOWER_LEFT].inputType == Paddle1)
		return;
	if (ball->holdold == CASTLE_LOWER_LEFT) {
		if (ball->bombflag == 1 || castles[CASTLE_LOWER_LEFT].remainingBombs == 0) {
			return;
		}
		if (upPressed(castles[CASTLE_LOWER_LEFT].joyState)) {
			castles[CASTLE_LOWER_LEFT].remainingBombs--;
			eraseBombIcon(CASTLE_LOWER_LEFT, castles[CASTLE_LOWER_LEFT].remainingBombs);
			startBombanimation(ball);
			playBell();
		}
		return;
	}
	if (ball->holdold == CASTLE_LOWER_RIGHT) {
		if (ball->bombflag == 1 || castles[CASTLE_LOWER_RIGHT].remainingBombs == 0) {
			return;
		}
		if (castles[CASTLE_LOWER_RIGHT].inputType == Computer2) {
			if (!aiBombRequest[CASTLE_LOWER_RIGHT]) {
				return;
			}
			castles[CASTLE_LOWER_RIGHT].remainingBombs--;
			eraseBombIcon(CASTLE_LOWER_RIGHT, castles[CASTLE_LOWER_RIGHT].remainingBombs);
			startBombanimation(ball);
			playBell();
			return;
		}
		if (upPressed(castles[CASTLE_LOWER_RIGHT].joyState)) {
			castles[CASTLE_LOWER_RIGHT].remainingBombs--;
			eraseBombIcon(CASTLE_LOWER_RIGHT, castles[CASTLE_LOWER_RIGHT].remainingBombs);
			startBombanimation(ball);
			playBell();
		}
		return;
	}
	if (ball->holdold == CASTLE_UPPER_LEFT) {
		if (ball->bombflag == 1 || castles[CASTLE_UPPER_LEFT].remainingBombs == 0) {
			return;
		}
		if (aiBombRequest[CASTLE_UPPER_LEFT]) {
			castles[CASTLE_UPPER_LEFT].remainingBombs--;
			eraseBombIcon(CASTLE_UPPER_LEFT, castles[CASTLE_UPPER_LEFT].remainingBombs);
			startBombanimation(ball);
			playBell();
		}
		return;
	}
	if (ball->holdold == CASTLE_UPPER_RIGHT) {
		if (ball->bombflag == 1 || castles[CASTLE_UPPER_RIGHT].remainingBombs == 0) {
			return;
		}
		if (aiBombRequest[CASTLE_UPPER_RIGHT]) {
			castles[CASTLE_UPPER_RIGHT].remainingBombs--;
			eraseBombIcon(CASTLE_UPPER_RIGHT, castles[CASTLE_UPPER_RIGHT].remainingBombs);
			startBombanimation(ball);
			playBell();
		}
	}
}
