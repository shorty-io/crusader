#include <exec/execbase.h>
#include <exec/memory.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/graphics.h>
#include <hardware/custom.h>
#include "title.h"
#include "system.h"
#include "castle.h"
#include "sfx.h"
#include "joystick.h"
#include "keyboard_input.h"
#include "game.h"
#include "debug.h"
#include "gothic_font.h"
#include "option_icons.h"
#include "sprite.h"
#include "asset_loader.h"

#define SCROLL_MIN_X   32
#define SCROLL_MAX_X   287
#define SCROLL_MIN_Y   192
#define SCROLL_MAX_Y   249
#define PARCHMENT_PEN  15
#define GOTHIC_INK_PEN 0

extern struct Custom custom;

typedef struct {
	UBYTE r29, g29, b29;  /* Pen 29: core lightning bolt */
	UBYTE r16, g16, b16;  /* Pen 16: lightning branches / edges */
} LightningFrame;

/* Quiescent / dark stormy sky state: lightning bolts hidden in dark clouds */
static const LightningFrame idleDark = {
	0x4, 0x5, 0x6,   /* Pen 29 */
	0x3, 0x4, 0x5    /* Pen 16 */
};

/* Original palette in title.lbm: used to restore colors on title exit */
static const LightningFrame baseColors = {
	0xB, 0xC, 0xD,   /* Pen 29: 0xBCD */
	0xA, 0xB, 0xC    /* Pen 16: 0xABC */
};

/* Pattern 0: Quick sharp crack (4 frames) */
static const LightningFrame strikeQuick[] = {
	{ 0xF, 0xF, 0xF,  0xE, 0xF, 0xF },
	{ 0xF, 0xF, 0xF,  0xD, 0xE, 0xF },
	{ 0xA, 0xB, 0xC,  0x7, 0x8, 0x9 },
	{ 0x7, 0x8, 0x9,  0x5, 0x6, 0x7 }
};

/* Pattern 1: Classic double strike with return stroke (9 frames) */
static const LightningFrame strikeDouble[] = {
	{ 0xD, 0xE, 0xF,  0xA, 0xB, 0xC },
	{ 0xF, 0xF, 0xF,  0xF, 0xF, 0xF },
	{ 0xF, 0xF, 0xF,  0xE, 0xF, 0xF },
	{ 0x6, 0x7, 0x8,  0x4, 0x5, 0x6 },
	{ 0x5, 0x6, 0x7,  0x3, 0x4, 0x5 },
	{ 0xF, 0xF, 0xF,  0xF, 0xF, 0xF },
	{ 0xD, 0xE, 0xF,  0xB, 0xD, 0xE },
	{ 0x9, 0xA, 0xB,  0x6, 0x7, 0x8 },
	{ 0x6, 0x7, 0x8,  0x4, 0x5, 0x6 }
};

/* Pattern 2: Intense multi-pulse strike (11 frames) */
static const LightningFrame strikeIntense[] = {
	{ 0xF, 0xF, 0xF,  0xE, 0xF, 0xF },
	{ 0xF, 0xF, 0xF,  0xE, 0xF, 0xF },
	{ 0x8, 0x9, 0xA,  0x5, 0x6, 0x7 },
	{ 0xF, 0xF, 0xF,  0xF, 0xF, 0xF },
	{ 0xD, 0xE, 0xF,  0xB, 0xD, 0xE },
	{ 0x7, 0x8, 0x9,  0x4, 0x5, 0x6 },
	{ 0xE, 0xF, 0xF,  0xB, 0xC, 0xD },
	{ 0xB, 0xC, 0xD,  0x8, 0x9, 0xA },
	{ 0x8, 0x9, 0xA,  0x6, 0x7, 0x8 },
	{ 0x6, 0x7, 0x8,  0x4, 0x5, 0x6 },
	{ 0x5, 0x6, 0x7,  0x3, 0x4, 0x5 }
};

/* Pattern 3: Sheet lightning / distant rumbling flash (5 frames) */
static const LightningFrame strikeSheet[] = {
	{ 0x8, 0x9, 0xA,  0x6, 0x7, 0x8 },
	{ 0x9, 0xA, 0xB,  0x7, 0x8, 0x9 },
	{ 0xA, 0xB, 0xC,  0x8, 0x9, 0xA },
	{ 0x8, 0x9, 0xA,  0x6, 0x7, 0x8 },
	{ 0x6, 0x7, 0x8,  0x4, 0x5, 0x6 }
};

static WORD lightningCooldown = 0;
static WORD flashStep = 0;
static const LightningFrame *currentStrike = NULL;
static WORD currentStrikeLen = 0;

static void applyLightningFrame(const LightningFrame *f) {
	SetRGB4(vp, 29, f->r29, f->g29, f->b29);
	SetRGB4(vp, 16, f->r16, f->g16, f->b16);
}

static void initTitleLightning() {
	applyLightningFrame(&idleDark);
	flashStep = 0;
	currentStrike = NULL;
	lightningCooldown = 25 + rnd(75);
}

static void updateTitleLightning() {
	if (currentStrike != NULL) {
		applyLightningFrame(&currentStrike[flashStep]);
		flashStep++;
		if (flashStep >= currentStrikeLen) {
			currentStrike = NULL;
			flashStep = 0;
			applyLightningFrame(&idleDark);
			if (rnd(4) == 0) {
				lightningCooldown = 5 + rnd(15);
			} else {
				lightningCooldown = 30 + rnd(120);
			}
		}
	} else {
		if (lightningCooldown > 0) {
			lightningCooldown--;
		} else {
			WORD r = rnd(9);
			if (r < 4) {
				currentStrike = strikeQuick;
				currentStrikeLen = sizeof(strikeQuick) / sizeof(strikeQuick[0]);
			} else if (r < 7) {
				currentStrike = strikeDouble;
				currentStrikeLen = sizeof(strikeDouble) / sizeof(strikeDouble[0]);
			} else if (r < 9) {
				currentStrike = strikeIntense;
				currentStrikeLen = sizeof(strikeIntense) / sizeof(strikeIntense[0]);
			} else {
				currentStrike = strikeSheet;
				currentStrikeLen = sizeof(strikeSheet) / sizeof(strikeSheet[0]);
			}
			flashStep = 0;
			applyLightningFrame(&currentStrike[0]);
			flashStep = 1;
			playThunder();
		}
	}
}

static void restoreTitleLightning() {
	applyLightningFrame(&baseColors);
}

#define TITLE_TIMEOUT_FRAMES 1200 /* ~24s at 50 FPS timeout before entering Demo Mode */

static ULONG readRasterLine(void);

/**
 * Renders a single 256-pixel 1-bit ink mask row (32 bytes) for a centered
 * Gothic text slice into dstRow (1 = ink, 0 = parchment).
 */
static void writeScrollMaskRow(UBYTE *dstRow, const char *line, WORD glyphRow) {
	ULONG *dst32 = (ULONG *)dstRow;
	for (int q = 0; q < 8; q++) {
		dst32[q] = 0UL;
	}

	if (!line || line[0] == '\0' || glyphRow < 0 || glyphRow >= GOTHIC_FONT_HEIGHT) {
		return;
	}

	WORD textLen = (WORD)strlen(line);
	WORD textWidth = textLen * GOTHIC_FONT_WIDTH;
	WORD relX = ((SCROLL_MAX_X - SCROLL_MIN_X + 1) - textWidth) / 2;

	for (WORD i = 0; i < textLen; i++) {
		UBYTE ch = (UBYTE)line[i];
		if (ch < 32 || ch > 126) ch = ' ';
		UBYTE gByte = gothicFont[ch - 32][glyphRow];
		if (gByte != 0 && relX >= 0 && relX < 256) {
			WORD byteIdx = relX >> 3;
			WORD bitShift = relX & 7;
			dstRow[byteIdx] |= (UBYTE)(gByte >> bitShift);
			if (bitShift > 0 && byteIdx + 1 < 32) {
				dstRow[byteIdx + 1] |= (UBYTE)(gByte << (8 - bitShift));
			}
		}
		relX += GOTHIC_FONT_WIDTH;
	}
}

/**
 * Renders the 1-bit scrollMask (scrollHeight+1 rows x 32 bytes) into all 5
 * interleaved bitplanes of hidBase[scrollMinY..scrollMinY+scrollHeight-1].
 *
 * When halfStep is FALSE (integer Y):
 *   A=0 -> Pen 15 (0xEDA parchment), A=1 -> Pen 0 (0x000 ink).
 * When halfStep is TRUE (Y - 0.5 sub-pixel anti-aliased frame):
 *   A=row[y], B=row[y+1]:
 *   ~A & ~B -> Pen 15 (0xEDA parchment)
 *    A ^  B -> Pen 25 (0x753 50% warm sepia midpoint)
 *    A &  B -> Pen  0 (0x000 ink)
 *
 * This produces continuous 0.5 px/frame motion at full 50 Hz (25 px/sec),
 * eliminating the 25 Hz double-image / shimmer on thin horizontal strokes.
 */
static void bltRenderScrollMask(UBYTE *hidBase, UBYTE *scrollMask, WORD scrollMinY, WORD scrollHeight, BOOL halfStep) {
	const WORD byteOff = SCROLL_MIN_X >> 3; /* 32 >> 3 = 4 */
	const UWORD numWords = (UWORD)((SCROLL_MAX_X - SCROLL_MIN_X + 1) >> 4); /* 16 */
	const WORD dstMod = 200 - (WORD)(numWords << 1); /* 168 bytes between same plane of adjacent rows */
	const UWORD bltSize = (UWORD)((scrollHeight << 6) | numWords);
	UBYTE *dstBase = hidBase + (ULONG)scrollMinY * 200UL + (ULONG)byteOff;

	static const UWORD halfCon0[5] = {
		0x0D3F, /* Plane 0: ~(A & B) */
		0x0D03, /* Plane 1: ~A & ~B  */
		0x0D03, /* Plane 2: ~A & ~B  */
		0x0D3F, /* Plane 3: ~(A & B) */
		0x0D3C  /* Plane 4:  A ^ B   */
	};

	if (!halfStep) {
		for (int p = 0; p < 5; p++) {
			WaitBlit();
			custom.bltcon1 = 0;
			custom.bltafwm = 0xFFFF;
			custom.bltalwm = 0xFFFF;
			custom.bltdmod = dstMod;
			custom.bltdpt  = (APTR)(dstBase + (p * 40));
			if (p < 4) {
				custom.bltcon0 = 0x090F; /* USEA | USED, D = ~A */
				custom.bltamod = 0;
				custom.bltapt  = (APTR)scrollMask;
			} else {
				custom.bltcon0 = 0x0100; /* USED, D = 0 */
			}
			custom.bltsize = bltSize;
		}
	} else {
		for (int p = 0; p < 5; p++) {
			WaitBlit();
			custom.bltcon0 = halfCon0[p];
			custom.bltcon1 = 0;
			custom.bltafwm = 0xFFFF;
			custom.bltalwm = 0xFFFF;
			custom.bltamod = 0;
			custom.bltbmod = 0;
			custom.bltdmod = dstMod;
			custom.bltapt  = (APTR)scrollMask;
			custom.bltbpt  = (APTR)(scrollMask + 32);
			custom.bltdpt  = (APTR)(dstBase + (p * 40));
			custom.bltsize = bltSize;
		}
	}
	WaitBlit();
}

/**
 * Shows title screen.
 */
TitleAction showTitle() {
	hideAllDamageArrows();
	startTitleMusic();
	screen->RastPort.BitMap = playBitMap[0];
	if(!loadPlayField("assets/title.lbm", TRUE)) {
		exitGame();
	}
	syncDoubleBufferFromPrimary();
	initTitleLightning();
	static const char *titleLines[] = {
			"CRUSADER, A WARLORDS CLONE",
			"",
			"CREATED BY SHORTY IN 1987",
			"REWORKED IN 2019/20", 
			"",
			"MOD PLAYER BY FRANK WILLE",
			"",
			"THE UNIQUE CASTLE DEFENCE GAME:",
			"CAN YOU SURVIVE AND BEAT",
			"THE COMPUTER?",
			"",
			"FOR MAXIMUM FUN",
			"LOOK FOR HUMAN PARTNERS!",
			"",
			"TO PLAY, PLUG JOYSTICK",
			"IN PORT 2",
			"AND PRESS FIREBUTTON",
			"",
			""
	};
	const WORD numLines = sizeof(titleLines) / sizeof(titleLines[0]);

	BYTE joyState1 = 0;
	BYTE joyState2 = 0;
	AmigaKey keyPressed = NONE;
	Delay(5);

	SetBPen(&screen->RastPort, PARCHMENT_PEN);
	SetAPen(&screen->RastPort, GOTHIC_INK_PEN);

	WORD lineIdx = 0;
	WORD scrollStep = 0;
	const WORD linePitch = 10;
	BOOL halfStep = FALSE;
	WORD timeoutFrames = 0;

	WORD scrollMaxY = (resolutionY > 200) ? SCROLL_MAX_Y : 197;
	WORD scrollMinY = (resolutionY > 200) ? SCROLL_MIN_Y : 148;
	WORD scrollHeight = scrollMaxY - scrollMinY + 1;
	ULONG maskBytes = (ULONG)(scrollHeight + 1) * 32UL;
	UBYTE *scrollMask = (UBYTE *)AllocMem(maskBytes, MEMF_CHIP | MEMF_CLEAR);

	if (scrollMask) {
		/* Pre-populate 1-row lookahead so the very first scanline fades in smoothly */
		writeScrollMaskRow(scrollMask + (ULONG)scrollHeight * 32UL, titleLines[0], 0);
		scrollStep = 1;
	}

	while (!firePressed(joyState1) && !firePressed(joyState2) && keyPressed != SPACE) {
		/* Render every 50 Hz frame into the hidden backbuffer at 0.5 px/frame
		 * (alternating integer and vertically anti-aliased half-pixel frames),
		 * then swap atomically at VBlank past the top-of-frame copper BPLPT window. */
		if (scrollMask) {
			UBYTE *hidBase = (UBYTE *)playBitMap[toggleFrame ^ 1]->Planes[0];

			OwnBlitter();
			bltRenderScrollMask(hidBase, scrollMask, scrollMinY, scrollHeight, halfStep);
			if (halfStep) {
				/* Advance 1-bit scrollMask up by 1 full row for the next integer frame */
				WaitBlit();
				custom.bltcon0 = 0x09F0; /* A -> D straight ascending copy */
				custom.bltcon1 = 0;
				custom.bltafwm = 0xFFFF;
				custom.bltalwm = 0xFFFF;
				custom.bltamod = 0;
				custom.bltdmod = 0;
				custom.bltapt  = (APTR)(scrollMask + 32);
				custom.bltdpt  = (APTR)scrollMask;
				custom.bltsize = (UWORD)((scrollHeight << 6) | 16);
				WaitBlit();
			}
			DisownBlitter();

			if (halfStep) {
				const char *line = (scrollStep < GOTHIC_FONT_HEIGHT) ? titleLines[lineIdx] : NULL;
				writeScrollMaskRow(scrollMask + (ULONG)scrollHeight * 32UL, line, scrollStep);
				scrollStep++;
				if (scrollStep >= linePitch) {
					scrollStep = 0;
					lineIdx = (lineIdx + 1) % numLines;
				}
			}
			halfStep = !halfStep;

			/* Ensure the copper has finished its top-of-frame BPLxPT load before patching */
			while (readRasterLine() < 50) { }
			toggleDoubleBuffer(FALSE);
			screen->RastPort.BitMap = playBitMap[toggleFrame];
		} else {
			WaitTOF();
		}

		updateTitleLightning();

		timeoutFrames++;
		if (timeoutFrames >= TITLE_TIMEOUT_FRAMES) {
			if (scrollMask) {
				FreeMem(scrollMask, maskBytes);
				scrollMask = NULL;
			}
			restoreTitleLightning();
			stopTitleMusic();
			return TITLE_ACTION_DEMO;
		}

		joyState1 = readjoystick1();
		joyState2 = readjoystick2();

		if (debugMode) {
			if (keyPressed == F1) {
				restoreTitleLightning();
				stopTitleMusic();
				roundWon();
				break;
			}
			if (keyPressed == F2) {
				restoreTitleLightning();
				stopTitleMusic();
				gameOver();
				break;
			}
			if (keyPressed == F5) playThunder();
			if (keyPressed == F3) {
				stopTitleMusic();
				startGameOverMusic();
			}
			if (keyPressed == F4) {
				stopGameOverMusic();
				startTitleMusic();
			}
		}

		keyPressed = keyboardAbortCheck(&exitGame);
	}
	if (scrollMask) {
		FreeMem(scrollMask, maskBytes);
		scrollMask = NULL;
	}
	restoreTitleLightning();
	SetAPen(&screen->RastPort, 0);
	RectFill(&screen->RastPort, 0, 184, resolutionX - 1, resolutionY - 1);
	dprintf("Before clearRp title currentHiddenRP=%d, bitMap=%d, depth=%d\n", currentHiddenRP, currentHiddenRP->BitMap, currentHiddenRP->BitMap->Depth);
	clearRP(&screen->RastPort);
	dprintf("After clearRp currentHiddenRP=%d, bitMap=%d, depth=%d\n", currentHiddenRP, currentHiddenRP->BitMap, currentHiddenRP->BitMap->Depth);
	Delay(10);
	optionScreen();
	dprintf("After optionScreen currentHiddenRP=%d, bitMap=%d, depth=%d\n", currentHiddenRP, currentHiddenRP->BitMap, currentHiddenRP->BitMap->Depth);
	stopTitleMusic();
	return TITLE_ACTION_PLAY;
}

/**
 * Shows the option selection screen.
 */
#define OPT_PEN_BLACK        0
#define OPT_PEN_SLATE        1
#define OPT_PEN_RED          2
#define OPT_PEN_LIGHT_SLATE  3
#define OPT_PEN_DARK_NAVY    4
#define OPT_PEN_CHARCOAL     5
#define OPT_PEN_YELLOW       6
#define OPT_PEN_IVORY        7
#define OPT_PEN_DARK_SLATE   10
#define OPT_PEN_BLUE         11
#define OPT_PEN_MID_SLATE    12
#define OPT_PEN_BRASS        13
#define OPT_PEN_MAHOGANY     14
#define OPT_PEN_PARCHMENT    15
#define OPT_PEN_STEEL        16
#define OPT_PEN_GOLD         17
#define OPT_PEN_WOOD         25
#define OPT_PEN_DARK_WOOD    27
#define OPT_PEN_SILVER       29

typedef enum {
	BOX_NORMAL,
	BOX_SELECTED,
	BOX_FOCUSED,
	BOX_DISABLED
} BoxState;

static void drawGothicCentered(struct RastPort *rp, WORD y, const char *str, UBYTE fgPen, UBYTE bgPen) {
	if (!str) return;
	WORD len = (WORD)strlen(str);
	WORD totalW = len * GOTHIC_FONT_WIDTH;
	WORD startX = (resolutionX - totalW) / 2;
	drawGothicLine(rp, startX, y, str, fgPen, bgPen);
}

static void detectTotalRamKB(ULONG *chipKB, ULONG *fastKB) {
	ULONG chipBytes = 0;
	ULONG fastBytes = 0;

	Forbid();
	struct Node *node = SysBase->MemList.lh_Head;
	while (node && node->ln_Succ) {
		struct MemHeader *mh = (struct MemHeader *)node;
		ULONG upper = (ULONG)mh->mh_Upper;
		ULONG lower = (ULONG)mh->mh_Lower;
		if (upper > lower) {
			/* Round each Exec memory region up to 64K to account for low-mem/MemHeader overhead */
			ULONG regionBytes = (upper - lower + 65535UL) & ~65535UL;
			if (mh->mh_Attributes & MEMF_CHIP) {
				chipBytes += regionBytes;
			} else if (mh->mh_Attributes & MEMF_FAST) {
				fastBytes += regionBytes;
			}
		}
		node = node->ln_Succ;
	}
	Permit();

	if (chipKB) *chipKB = chipBytes >> 10;
	if (fastKB) *fastKB = fastBytes >> 10;
}

static void formatRamAmount(char *dst, ULONG kb) {
	if (kb >= 10240UL) {
		fmtPrefixIntSuffix(dst, NULL, (LONG)(kb >> 10), 0, "M");
	} else {
		fmtPrefixIntSuffix(dst, NULL, (LONG)kb, 0, "K");
	}
}

#ifndef AFF_68030
#define AFF_68030 (1L << 2)
#endif
#ifndef AFF_68040
#define AFF_68040 (1L << 3)
#endif
#ifndef AFF_68060
#define AFF_68060 (1L << 7)
#endif

static ULONG readRasterLine(void) {
	ULONG vpos = *(volatile ULONG *)0xDFF004;
	return (vpos >> 8) & 0x1FFUL;
}

static const char *detectedCpuName = "68000";
static ULONG detectedCpuMHz = 7;
static BOOL cpuInfoDetected = FALSE;
BOOL use25FpsMode = FALSE;

void initCpuDetection(void) {
	if (cpuInfoDetected) {
		return;
	}

	UWORD attn = SysBase->AttnFlags;
	ULONG cyclesPerBatch = 785; /* 68000/68010: 64*10 dbf + outer poll + 5-bpl DMA wait states */

	if (attn & AFF_68060) {
		detectedCpuName = "68060";
		cyclesPerBatch = 108;   /* 68060: 64 * 1 (dbf in cache) + ~44 */
	} else if (attn & AFF_68040) {
		detectedCpuName = "68040";
		cyclesPerBatch = 224;   /* 68040: 64 * 3 (dbf in cache) + ~32 */
	} else if (attn & AFF_68030) {
		detectedCpuName = "68030";
		cyclesPerBatch = 288;   /* 68030: 64 * 4 (dbf in cache) + ~32 */
	} else if (attn & AFF_68020) {
		detectedCpuName = "68020";
		cyclesPerBatch = 288;   /* 68020: 64 * 4 (dbf in cache) + ~32 */
	} else if (attn & AFF_68010) {
		detectedCpuName = "68010";
		cyclesPerBatch = 785;
	} else {
		detectedCpuName = "68000";
		cyclesPerBatch = 785;
	}

	/* Time 64-iteration dbf batches across 150 scanlines (raster 30..179):
	 * ~9,600 us on PAL (64.0 us/line), ~9,533 us on NTSC (63.555 us/line). */
	ULONG durationUs = palSystem ? 9600UL : 9533UL;
	ULONG batches = 0;

	Forbid();
	while (readRasterLine() >= 30) { }
	while (readRasterLine() < 30) { }

	while (readRasterLine() >= 30 && readRasterLine() < 180) {
		UWORD cnt = 63;
		__asm__ volatile (
			"1:\n\t"
			"dbf %0,1b\n\t"
			: "+d"(cnt)
			:
			: "cc"
		);
		batches++;
	}
	Permit();

	ULONG mhz = (batches * cyclesPerBatch + (durationUs >> 1)) / durationUs;
	if (mhz < 1) mhz = 1;
	if (mhz > 999) mhz = 999;

	detectedCpuMHz = mhz;
	/* Auto-enable locked 25 FPS (2x simulation step) on stock 7 MHz 68000/68010
	 * so ball and paddle speed stay rock-steady and identical to 50 FPS. */
	use25FpsMode = (!(attn & AFF_68020) && mhz <= 10) ? TRUE : FALSE;
	cpuInfoDetected = TRUE;
}

static void renderRamInfoLine(struct RastPort *rp, WORD y) {
	ULONG chipKB = 0;
	ULONG fastKB = 0;
	char chipBuf[12];
	char fastBuf[12];
	char mhzBuf[12];

	initCpuDetection();
	detectTotalRamKB(&chipKB, &fastKB);
	formatRamAmount(chipBuf, chipKB);
	formatRamAmount(fastBuf, fastKB);
	fmtPrefixIntSuffix(mhzBuf, "~", (LONG)detectedCpuMHz, 0, "MHZ");

	WORD cpuLen  = (WORD)strlen(detectedCpuName);
	WORD mhzLen  = (WORD)strlen(mhzBuf);
	WORD chipLen = (WORD)strlen(chipBuf);
	WORD fastLen = (WORD)strlen(fastBuf);

	/* "<cpu> <~mhz> | <chip> CHIP / <fast> FAST" */
	WORD totalChars = cpuLen + 1 + mhzLen + 3 + chipLen + 6 + 2 + fastLen + 5;
	WORD curX = (resolutionX - totalChars * GOTHIC_FONT_WIDTH) / 2;
	if (curX < 4) curX = 4;

	drawGothicLine(rp, curX, y, detectedCpuName, OPT_PEN_BRASS, OPT_PEN_BLACK);
	curX += (cpuLen + 1) * GOTHIC_FONT_WIDTH;

	drawGothicLine(rp, curX, y, mhzBuf, OPT_PEN_PARCHMENT, OPT_PEN_BLACK);
	curX += mhzLen * GOTHIC_FONT_WIDTH;

	drawGothicLine(rp, curX, y, " | ", OPT_PEN_MID_SLATE, OPT_PEN_BLACK);
	curX += 3 * GOTHIC_FONT_WIDTH;

	drawGothicLine(rp, curX, y, chipBuf, OPT_PEN_PARCHMENT, OPT_PEN_BLACK);
	curX += chipLen * GOTHIC_FONT_WIDTH;

	drawGothicLine(rp, curX, y, " CHIP ", OPT_PEN_SLATE, OPT_PEN_BLACK);
	curX += 6 * GOTHIC_FONT_WIDTH;

	drawGothicLine(rp, curX, y, "/ ", OPT_PEN_MID_SLATE, OPT_PEN_BLACK);
	curX += 2 * GOTHIC_FONT_WIDTH;

	drawGothicLine(rp, curX, y, fastBuf, OPT_PEN_PARCHMENT, OPT_PEN_BLACK);
	curX += fastLen * GOTHIC_FONT_WIDTH;

	drawGothicLine(rp, curX, y, " FAST", OPT_PEN_SLATE, OPT_PEN_BLACK);
}

/**
 * Draws a 3D carved rounded plaque (r=3 px) with lit top/left and shaded
 * bottom/right bevels, plus flanking arrowheads when focused.
 */
static void drawRoundedBox(struct RastPort *rp, WORD x0, WORD y0, WORD x1, WORD y1, BoxState state) {
	UBYTE fillPen, rimPen, hiPen, loPen;

	if (state == BOX_FOCUSED) {
		fillPen = OPT_PEN_DARK_SLATE;
		rimPen  = OPT_PEN_GOLD;
		hiPen   = OPT_PEN_IVORY;
		loPen   = OPT_PEN_BRASS;
	} else if (state == BOX_SELECTED) {
		fillPen = OPT_PEN_DARK_NAVY;
		rimPen  = OPT_PEN_BRASS;
		hiPen   = OPT_PEN_GOLD;
		loPen   = OPT_PEN_DARK_WOOD;
	} else if (state == BOX_DISABLED) {
		fillPen = OPT_PEN_BLACK;
		rimPen  = OPT_PEN_DARK_NAVY;
		hiPen   = OPT_PEN_CHARCOAL;
		loPen   = OPT_PEN_DARK_NAVY;
	} else {
		fillPen = OPT_PEN_CHARCOAL;
		rimPen  = OPT_PEN_MID_SLATE;
		hiPen   = OPT_PEN_STEEL;
		loPen   = OPT_PEN_DARK_NAVY;
	}

	/* Outer rounded silhouette (r=3 inset: [2, 1, 0]) */
	SetAPen(rp, rimPen);
	RectFill(rp, x0 + 2, y0,     x1 - 2, y0);
	RectFill(rp, x0 + 2, y1,     x1 - 2, y1);
	RectFill(rp, x0 + 1, y0 + 1, x1 - 1, y0 + 1);
	RectFill(rp, x0 + 1, y1 - 1, x1 - 1, y1 - 1);
	RectFill(rp, x0,     y0 + 2, x1,     y1 - 2);

	/* Interior fill (1 px inside rounded rim) */
	SetAPen(rp, fillPen);
	RectFill(rp, x0 + 2, y0 + 1, x1 - 2, y1 - 1);
	RectFill(rp, x0 + 1, y0 + 2, x1 - 1, y1 - 2);

	/* 3D directional inner highlight (top + left) */
	SetAPen(rp, hiPen);
	Move(rp, x0 + 3, y0 + 1);
	Draw(rp, x1 - 3, y0 + 1);
	Move(rp, x0 + 1, y0 + 3);
	Draw(rp, x0 + 1, y1 - 3);
	WritePixel(rp, x0 + 2, y0 + 2);

	/* 3D directional inner shadow (bottom + right) */
	SetAPen(rp, loPen);
	Move(rp, x0 + 3, y1 - 1);
	Draw(rp, x1 - 3, y1 - 1);
	Move(rp, x1 - 1, y0 + 3);
	Draw(rp, x1 - 1, y1 - 3);
	WritePixel(rp, x1 - 2, y1 - 2);

	/* Flanking focus arrowheads (3x5 px on left and right, erased when unfocused) */
	WORD cy = (y0 + y1) / 2;
	if (state == BOX_FOCUSED) {
		SetAPen(rp, OPT_PEN_GOLD);
		Move(rp, x0 - 5, cy - 2); Draw(rp, x0 - 5, cy + 2);
		Move(rp, x1 + 5, cy - 2); Draw(rp, x1 + 5, cy + 2);

		SetAPen(rp, OPT_PEN_IVORY);
		Move(rp, x0 - 4, cy - 1); Draw(rp, x0 - 4, cy + 1);
		WritePixel(rp, x0 - 3, cy);
		Move(rp, x1 + 4, cy - 1); Draw(rp, x1 + 4, cy + 1);
		WritePixel(rp, x1 + 3, cy);
	} else {
		SetAPen(rp, OPT_PEN_BLACK);
		RectFill(rp, x0 - 5, cy - 2, x0 - 3, cy + 2);
		RectFill(rp, x1 + 3, cy - 2, x1 + 5, cy + 2);
	}
}

static void drawIcon32(struct RastPort *rp, const UWORD *planarData, const UWORD *maskData, WORD startX, WORD startY) {
	if (!rp || !rp->BitMap || !planarData || !maskData) return;
	struct BitMap *bm = rp->BitMap;
	WORD bytesPerRow = bm->BytesPerRow;
	WORD startByte = startX >> 3;
	WORD shift = startX & 7;

	for (WORD y = 0; y < 32; y++) {
		WORD rowY = startY + y;
		if (rowY < 0 || rowY >= resolutionY) continue;

		ULONG m = ((ULONG)maskData[y * 2] << 16) | (ULONG)maskData[y * 2 + 1];
		if (m == 0) continue;

		ULONG m_hi = m >> shift;
		UBYTE m_lo = (shift > 0) ? (UBYTE)(m << (8 - shift)) : 0;

		UBYTE m0 = (UBYTE)(m_hi >> 24);
		UBYTE m1 = (UBYTE)(m_hi >> 16);
		UBYTE m2 = (UBYTE)(m_hi >> 8);
		UBYTE m3 = (UBYTE)m_hi;

		LONG rowOffset = (LONG)rowY * bytesPerRow + startByte;

		for (WORD p = 0; p < bm->Depth && p < 5; p++) {
			PLANEPTR plane = bm->Planes[p];
			if (!plane) continue;

			const UWORD *src = planarData + (p * ICON_HELM_PLANE_WORDS);
			ULONG rowData = ((ULONG)src[y * 2] << 16) | (ULONG)src[y * 2 + 1];
			ULONG p_hi = rowData >> shift;
			UBYTE p_lo = (shift > 0) ? (UBYTE)(rowData << (8 - shift)) : 0;

			UBYTE *dest = plane + rowOffset;
			dest[0] = (dest[0] & ~m0) | (UBYTE)(p_hi >> 24);
			dest[1] = (dest[1] & ~m1) | (UBYTE)(p_hi >> 16);
			dest[2] = (dest[2] & ~m2) | (UBYTE)(p_hi >> 8);
			dest[3] = (dest[3] & ~m3) | (UBYTE)p_hi;
			if (shift > 0 && (startByte + 4) < bytesPerRow) {
				dest[4] = (dest[4] & ~m_lo) | p_lo;
			}
		}
	}
}

static void drawKnightIcon(struct RastPort *rp, WORD startX, WORD startY, BOOL disabled) {
	if (!rp || !rp->BitMap) return;
	struct BitMap *bm = rp->BitMap;
	WORD bytesPerRow = bm->BytesPerRow;
	WORD startByte = startX >> 3;
	WORD shift = startX & 7;

	for (WORD y = 0; y < ICON_KNIGHT_HEIGHT; y++) {
		WORD rowY = startY + y;
		if (rowY < 0 || rowY >= resolutionY) continue;

		UWORD m = knightImageMask[y];
		if (m == 0) continue;

		ULONG m_shifted = (ULONG)m << (16 - shift);
		UBYTE m0 = (UBYTE)(m_shifted >> 24);
		UBYTE m1 = (UBYTE)(m_shifted >> 16);
		UBYTE m2 = (UBYTE)(m_shifted >> 8);

		LONG rowOffset = (LONG)rowY * bytesPerRow + startByte;

		for (WORD p = 0; p < bm->Depth && p < 5; p++) {
			PLANEPTR plane = bm->Planes[p];
			if (!plane) continue;

			UBYTE p0, p1, p2;
			if (disabled) {
				UBYTE penBit = (OPT_PEN_SLATE >> p) & 1;
				p0 = penBit ? m0 : 0;
				p1 = penBit ? m1 : 0;
				p2 = penBit ? m2 : 0;
			} else {
				const UWORD *src = knightImageData + (p * ICON_KNIGHT_PLANE_WORDS);
				UWORD rowData = src[y];
				ULONG row_shifted = (ULONG)rowData << (16 - shift);
				p0 = (UBYTE)(row_shifted >> 24);
				p1 = (UBYTE)(row_shifted >> 16);
				p2 = (UBYTE)(row_shifted >> 8);
			}

			UBYTE *dest = plane + rowOffset;
			dest[0] = (dest[0] & ~m0) | p0;
			dest[1] = (dest[1] & ~m1) | p1;
			if (startByte + 2 < bytesPerRow) {
				dest[2] = (dest[2] & ~m2) | p2;
			}
		}
	}
}

static void drawKnightsForPlayerBox(struct RastPort *rp, WORD pIndex, WORD cx, WORD cy, BOOL disabled) {
	if (pIndex == 0) {
		drawKnightIcon(rp, cx - 5, cy - 9, disabled);
	} else if (pIndex == 1) {
		drawKnightIcon(rp, cx - 13, cy - 9, disabled);
		drawKnightIcon(rp, cx + 2, cy - 9, disabled);
	} else if (pIndex == 2) {
		drawKnightIcon(rp, cx - 20, cy - 9, disabled);
		drawKnightIcon(rp, cx - 6, cy - 9, disabled);
		drawKnightIcon(rp, cx + 8, cy - 9, disabled);
	} else if (pIndex == 3) {
		drawKnightIcon(rp, cx - 25, cy - 9, disabled);
		drawKnightIcon(rp, cx - 12, cy - 9, disabled);
		drawKnightIcon(rp, cx + 1, cy - 9, disabled);
		drawKnightIcon(rp, cx + 14, cy - 9, disabled);
	}
}

typedef struct {
	WORD yTitle;
	WORD yTitleLine;
	WORD yRamInfo;
	WORD ySec1Label;
	WORD ySec1Box0, ySec1Box1;
	WORD ySec1Icon;
	WORD yDiv1;
	WORD ySec2Header;
	WORD ySec2Box0, ySec2Box1;
	WORD yDiv2;
	WORD ySec3Header;
	WORD ySec3Box0, ySec3Box1;
	WORD ySec3Text;
	WORD yDiv3;
	WORD ySec4Header;
	WORD ySec4Box0, ySec4Box1;
	WORD ySec4Text;
	WORD ySec5Box0, ySec5Box1;
	WORD ySec5Text;
} OptionLayout;

/* PAL Layout (256 lines): Proposal B with header RAM strip & 3D rounded plaques */
static const OptionLayout layoutPAL = {
	6,       /* yTitle */
	16,      /* yTitleLine */
	21,      /* yRamInfo */
	33,      /* ySec1Label */
	42, 81,  /* ySec1Box0, ySec1Box1 (height 39, 2px inner padding around 32px icons) */
	46,      /* ySec1Icon */
	86,      /* yDiv1 */
	92,      /* ySec2Header */
	101, 127,/* ySec2Box0, ySec2Box1 (height 26) */
	133,     /* yDiv2 */
	139,     /* ySec3Header */
	149, 169,/* ySec3Box0, ySec3Box1 (height 20) */
	157,     /* ySec3Text */
	175,     /* yDiv3 */
	181,     /* ySec4Header */
	191, 211,/* ySec4Box0, ySec4Box1 (height 20) */
	199,     /* ySec4Text */
	224, 246,/* ySec5Box0, ySec5Box1 (height 22) */
	233      /* ySec5Text */
};

/* NTSC Layout (200 lines): compact proportional layout with header RAM strip */
static const OptionLayout layoutNTSC = {
	2,       /* yTitle */
	10,      /* yTitleLine */
	13,      /* yRamInfo */
	22,      /* ySec1Label */
	30, 67,  /* ySec1Box0, ySec1Box1 (height 37, 1px inner padding around 32px icons) */
	33,      /* ySec1Icon */
	70,      /* yDiv1 */
	74,      /* ySec2Header */
	83, 107, /* ySec2Box0, ySec2Box1 (height 24) */
	110,     /* yDiv2 */
	114,     /* ySec3Header */
	123, 141,/* ySec3Box0, ySec3Box1 (height 18) */
	130,     /* ySec3Text */
	144,     /* yDiv3 */
	148,     /* ySec4Header */
	157, 175,/* ySec4Box0, ySec4Box1 (height 18) */
	164,     /* ySec4Text */
	180, 197,/* ySec5Box0, ySec5Box1 (height 17) */
	186      /* ySec5Text */
};

static void drawDividerRule(struct RastPort *rp, WORD y) {
	if (y <= 0) return;
	/* Subtle recessed 3D groove across the width */
	SetAPen(rp, OPT_PEN_DARK_NAVY);
	Move(rp, 32, y);
	Draw(rp, 288, y);
	SetAPen(rp, OPT_PEN_DARK_WOOD);
	Move(rp, 48, y + 1);
	Draw(rp, 272, y + 1);
}

static void renderStaticDecorations(struct RastPort *rp, const OptionLayout *lay) {
	drawGothicCentered(rp, lay->yTitle, "CHOOSE  OPTIONS", OPT_PEN_GOLD, OPT_PEN_BLACK);

	SetAPen(rp, OPT_PEN_BRASS);
	Move(rp, 24, lay->yTitleLine);
	Draw(rp, 296, lay->yTitleLine);

	SetAPen(rp, OPT_PEN_DARK_WOOD);
	Move(rp, 44, lay->yTitleLine + 1);
	Draw(rp, 276, lay->yTitleLine + 1);

	/* Detected total installed Chip / Fast RAM readout */
	renderRamInfoLine(rp, lay->yRamInfo);

	/* Subtle etched category divider rules */
	drawDividerRule(rp, lay->yDiv1);
	drawDividerRule(rp, lay->yDiv2);
	drawDividerRule(rp, lay->yDiv3);

	drawGothicCentered(rp, lay->ySec2Header, "CRUSADERS", OPT_PEN_BRASS, OPT_PEN_BLACK);
	drawGothicCentered(rp, lay->ySec3Header, "COLLISION  DETECTION", OPT_PEN_BRASS, OPT_PEN_BLACK);
	drawGothicCentered(rp, lay->ySec4Header, "IN-GAME  MUSIC", OPT_PEN_BRASS, OPT_PEN_BLACK);
}

static void renderControlRow(struct RastPort *rp, short row, short input, const OptionLayout *lay) {
	BoxState statePad = (row == 1 && input == 1) ? BOX_FOCUSED : ((input == 1) ? BOX_SELECTED : BOX_NORMAL);
	BoxState stateJoy = (row == 1 && input == 2) ? BOX_FOCUSED : ((input == 2) ? BOX_SELECTED : BOX_NORMAL);

	drawGothicLine(rp, 96 - (7 * GOTHIC_FONT_WIDTH) / 2, lay->ySec1Label, "PADDLES", (input == 1) ? OPT_PEN_PARCHMENT : OPT_PEN_SLATE, OPT_PEN_BLACK);
	drawGothicLine(rp, 224 - (8 * GOTHIC_FONT_WIDTH) / 2, lay->ySec1Label, "JOYSTICK", (input == 2) ? OPT_PEN_PARCHMENT : OPT_PEN_SLATE, OPT_PEN_BLACK);

	drawRoundedBox(rp, 48, lay->ySec1Box0, 144, lay->ySec1Box1, statePad);
	drawIcon32(rp, helmImageData, helmImageMask, 80, lay->ySec1Icon);

	drawRoundedBox(rp, 176, lay->ySec1Box0, 272, lay->ySec1Box1, stateJoy);
	drawIcon32(rp, joyImageData, joyImageMask, 208, lay->ySec1Icon);
}

static void renderPlayersRow(struct RastPort *rp, short row, short input, short players, const OptionLayout *lay) {
	const WORD pBoxes[4][4] = {
		{ 14,  lay->ySec2Box0, 76,  lay->ySec2Box1 },
		{ 92,  lay->ySec2Box0, 154, lay->ySec2Box1 },
		{ 166, lay->ySec2Box0, 228, lay->ySec2Box1 },
		{ 244, lay->ySec2Box0, 306, lay->ySec2Box1 }
	};

	for (WORD p = 0; p < 4; p++) {
		WORD pNum = p + 1;
		BOOL disabled = (input == 2 && pNum > 2);
		BoxState state;

		if (disabled) {
			state = BOX_DISABLED;
		} else if (row == 2 && pNum == players) {
			state = BOX_FOCUSED;
		} else if (pNum == players) {
			state = BOX_SELECTED;
		} else {
			state = BOX_NORMAL;
		}

		WORD bx0 = pBoxes[p][0];
		WORD by0 = pBoxes[p][1];
		WORD bx1 = pBoxes[p][2];
		WORD by1 = pBoxes[p][3];

		drawRoundedBox(rp, bx0, by0, bx1, by1, state);

		WORD cx = (bx0 + bx1) / 2;
		WORD cy = (by0 + by1) / 2;
		drawKnightsForPlayerBox(rp, p, cx, cy, disabled);
	}
}

static void renderCollisionRow(struct RastPort *rp, short row, short collision, const OptionLayout *lay) {
	BoxState stateBox   = (row == 3 && collision == 0) ? BOX_FOCUSED : ((collision == 0) ? BOX_SELECTED : BOX_NORMAL);
	BoxState statePixel = (row == 3 && collision == 1) ? BOX_FOCUSED : ((collision == 1) ? BOX_SELECTED : BOX_NORMAL);

	UBYTE bgBox   = (stateBox == BOX_FOCUSED) ? OPT_PEN_DARK_SLATE : ((stateBox == BOX_SELECTED) ? OPT_PEN_DARK_NAVY : OPT_PEN_CHARCOAL);
	UBYTE fgBox   = (stateBox == BOX_FOCUSED) ? OPT_PEN_GOLD : ((stateBox == BOX_SELECTED) ? OPT_PEN_PARCHMENT : OPT_PEN_SLATE);

	UBYTE bgPixel = (statePixel == BOX_FOCUSED) ? OPT_PEN_DARK_SLATE : ((statePixel == BOX_SELECTED) ? OPT_PEN_DARK_NAVY : OPT_PEN_CHARCOAL);
	UBYTE fgPixel = (statePixel == BOX_FOCUSED) ? OPT_PEN_GOLD : ((statePixel == BOX_SELECTED) ? OPT_PEN_PARCHMENT : OPT_PEN_SLATE);

	drawRoundedBox(rp, 20, lay->ySec3Box0, 148, lay->ySec3Box1, stateBox);
	drawGothicLine(rp, 84 - (12 * GOTHIC_FONT_WIDTH) / 2, lay->ySec3Text, "BOUNDING BOX", fgBox, bgBox);

	drawRoundedBox(rp, 172, lay->ySec3Box0, 300, lay->ySec3Box1, statePixel);
	drawGothicLine(rp, 236 - (13 * GOTHIC_FONT_WIDTH) / 2, lay->ySec3Text, "PIXEL PERFECT", fgPixel, bgPixel);
}

static void renderMusicRow(struct RastPort *rp, short row, short music, const OptionLayout *lay) {
	BoxState stateOn  = (row == 4 && music == 1) ? BOX_FOCUSED : ((music == 1) ? BOX_SELECTED : BOX_NORMAL);
	BoxState stateOff = (row == 4 && music == 0) ? BOX_FOCUSED : ((music == 0) ? BOX_SELECTED : BOX_NORMAL);

	UBYTE bgOn  = (stateOn == BOX_FOCUSED) ? OPT_PEN_DARK_SLATE : ((stateOn == BOX_SELECTED) ? OPT_PEN_DARK_NAVY : OPT_PEN_CHARCOAL);
	UBYTE fgOn  = (stateOn == BOX_FOCUSED) ? OPT_PEN_GOLD : ((stateOn == BOX_SELECTED) ? OPT_PEN_PARCHMENT : OPT_PEN_SLATE);

	UBYTE bgOff = (stateOff == BOX_FOCUSED) ? OPT_PEN_DARK_SLATE : ((stateOff == BOX_SELECTED) ? OPT_PEN_DARK_NAVY : OPT_PEN_CHARCOAL);
	UBYTE fgOff = (stateOff == BOX_FOCUSED) ? OPT_PEN_GOLD : ((stateOff == BOX_SELECTED) ? OPT_PEN_PARCHMENT : OPT_PEN_SLATE);

	drawRoundedBox(rp, 20, lay->ySec4Box0, 148, lay->ySec4Box1, stateOn);
	drawGothicLine(rp, 84 - (8 * GOTHIC_FONT_WIDTH) / 2, lay->ySec4Text, "MUSIC ON", fgOn, bgOn);

	drawRoundedBox(rp, 172, lay->ySec4Box0, 300, lay->ySec4Box1, stateOff);
	drawGothicLine(rp, 236 - (9 * GOTHIC_FONT_WIDTH) / 2, lay->ySec4Text, "MUSIC OFF", fgOff, bgOff);
}

static void renderStartRow(struct RastPort *rp, short row, const OptionLayout *lay) {
	BoxState stateStart = (row == 5) ? BOX_FOCUSED : BOX_NORMAL;
	UBYTE startPen = (row == 5) ? OPT_PEN_GOLD : OPT_PEN_BRASS;

	drawRoundedBox(rp, 95, lay->ySec5Box0, 225, lay->ySec5Box1, stateStart);
	drawGothicCentered(rp, lay->ySec5Text, "START", startPen, (row == 5) ? OPT_PEN_DARK_SLATE : OPT_PEN_CHARCOAL);
}

/* 16x13 gold-filled, dark-outlined arrow pointer in Chip RAM (Sprite 0: pens 17/18/19) */
static __chip UWORD optionPointerData[] = {
	0x0000, 0x0000,
	0x8000, 0x8000,
	0xC000, 0xC000,
	0xE000, 0xA000,
	0xF000, 0x9000,
	0xF800, 0x8800,
	0xFC00, 0x8400,
	0xFE00, 0x8200,
	0xFF00, 0x8100,
	0xFF00, 0x8700,
	0xFC00, 0x9400,
	0xEE00, 0xAA00,
	0xC700, 0xC500,
	0x0300, 0x0300,
	0x0000, 0x0000
};

static BOOL pointInRect(WORD x, WORD y, WORD x0, WORD y0, WORD x1, WORD y1) {
	return (x >= x0 && x <= x1 && y >= y0 && y <= y1);
}

static void renderOptionRowByIndex(struct RastPort *rp, short targetRow, short activeRow,
                                   short input, short players, short collision, short music,
                                   const OptionLayout *lay) {
	if (targetRow == 1) {
		renderControlRow(rp, activeRow, input, lay);
	} else if (targetRow == 2) {
		renderPlayersRow(rp, activeRow, input, players, lay);
	} else if (targetRow == 3) {
		renderCollisionRow(rp, activeRow, collision, lay);
	} else if (targetRow == 4) {
		renderMusicRow(rp, activeRow, music, lay);
	} else if (targetRow == 5) {
		renderStartRow(rp, activeRow, lay);
	}
}

static void applyOptionsAndStart(short input, short players, short collision, short music) {
	pixelPerfectCollision = (collision == 1);
	inGameMusic = (music == 1);
	if (input == 1) {
		if (players == 1) {
			castles[CASTLE_LOWER_LEFT].inputType = Paddle1;
			castles[CASTLE_LOWER_RIGHT].inputType = Computer2;
			castles[CASTLE_UPPER_LEFT].inputType = Computer3;
			castles[CASTLE_UPPER_RIGHT].inputType = Computer4;
		} else if (players == 2) {
			castles[CASTLE_LOWER_LEFT].inputType = Paddle1;
			castles[CASTLE_LOWER_RIGHT].inputType = Paddle2;
			castles[CASTLE_UPPER_LEFT].inputType = Computer3;
			castles[CASTLE_UPPER_RIGHT].inputType = Computer4;
		} else if (players == 3) {
			castles[CASTLE_LOWER_LEFT].inputType = Paddle1;
			castles[CASTLE_LOWER_RIGHT].inputType = Paddle2;
			castles[CASTLE_UPPER_LEFT].inputType = Paddle3;
			castles[CASTLE_UPPER_RIGHT].inputType = Computer4;
		} else if (players == 4) {
			castles[CASTLE_LOWER_LEFT].inputType = Paddle1;
			castles[CASTLE_LOWER_RIGHT].inputType = Paddle2;
			castles[CASTLE_UPPER_LEFT].inputType = Paddle3;
			castles[CASTLE_UPPER_RIGHT].inputType = Paddle4;
		}
	} else if (input == 2) {
		if (players == 1) {
			castles[CASTLE_LOWER_LEFT].inputType = Joystick1;
			castles[CASTLE_LOWER_RIGHT].inputType = Computer2;
			castles[CASTLE_UPPER_LEFT].inputType = Computer3;
			castles[CASTLE_UPPER_RIGHT].inputType = Computer4;
		} else if (players == 2) {
			castles[CASTLE_LOWER_LEFT].inputType = Joystick1;
			castles[CASTLE_LOWER_RIGHT].inputType = Joystick2;
			castles[CASTLE_UPPER_LEFT].inputType = Computer3;
			castles[CASTLE_UPPER_RIGHT].inputType = Computer4;
		}
	}
	if (backdrop) {
		hideIntuiPointer(backdrop);
	}
	resetMousePlayer1();
	playBell();
}

/**
 * Shows the medieval option selection screen.
 */
void optionScreen() {
	short row = 5;     /* 1: Input, 2: Crusaders, 3: Collision, 4: In Game Music, 5: Start */
	short input = 2;     /* 1: Paddles, 2: Joystick */
	short players = 1;   /* Default 1 player */
	short collision = pixelPerfectCollision ? 1 : 0;
	short music = inGameMusic ? 1 : 0;

	const OptionLayout *lay = (resolutionY > 220) ? &layoutPAL : &layoutNTSC;

	/* Clear entire display to pen 0 */
	SetAPen(&screen->RastPort, OPT_PEN_BLACK);
	RectFill(&screen->RastPort, 0, 0, resolutionX - 1, resolutionY - 1);
	WaitBlit();

	/* Render initial medieval options screen */
	renderStaticDecorations(&screen->RastPort, lay);
	renderControlRow(&screen->RastPort, row, input, lay);
	renderPlayersRow(&screen->RastPort, row, input, players, lay);
	renderCollisionRow(&screen->RastPort, row, collision, lay);
	renderMusicRow(&screen->RastPort, row, music, lay);
	renderStartRow(&screen->RastPort, row, lay);

	/* Show medieval gold arrow pointer for mouse selection */
	if (backdrop) {
		SetPointer(backdrop, optionPointerData, 13L, 16L, 0L, 0L);
	}

	/* Debounce initial click/fire held from the title screen */
	BOOL prevLmb = ((*(volatile UBYTE *)CIAAPRA_ADDR & FIR0_MASK) == 0);
	WORD navCooldown = 8;

	for (;;) {
		WaitTOF();

		BYTE joyState = readjoystick1();
		AmigaKey keyPressed = keyboardAbortCheck(&exitGame);

		if (debugMode) {
			if (keyPressed == F1) {
				if (backdrop) hideIntuiPointer(backdrop);
				roundWon();
				return;
			}
			if (keyPressed == F2) {
				if (backdrop) hideIntuiPointer(backdrop);
				gameOver();
				return;
			}
		}

		/* Mouse left-button click handling (rising edge) */
		BOOL lmbDown = ((*(volatile UBYTE *)CIAAPRA_ADDR & FIR0_MASK) == 0);
		BOOL lmbClicked = (lmbDown && !prevLmb);
		prevLmb = lmbDown;

		if (lmbClicked) {
			WORD mx = screen->MouseX;
			WORD my = screen->MouseY;
			short oldRow = row;

			if (pointInRect(mx, my, 48, lay->ySec1Label, 144, lay->ySec1Box1)) {
				input = 1;
				row = 1;
				if (oldRow != row) renderOptionRowByIndex(&screen->RastPort, oldRow, row, input, players, collision, music, lay);
				renderControlRow(&screen->RastPort, row, input, lay);
				renderPlayersRow(&screen->RastPort, row, input, players, lay);
				continue;
			} else if (pointInRect(mx, my, 176, lay->ySec1Label, 272, lay->ySec1Box1)) {
				input = 2;
				if (players > 2) players = 2;
				row = 1;
				if (oldRow != row) renderOptionRowByIndex(&screen->RastPort, oldRow, row, input, players, collision, music, lay);
				renderControlRow(&screen->RastPort, row, input, lay);
				renderPlayersRow(&screen->RastPort, row, input, players, lay);
				continue;
			} else if (my >= lay->ySec2Box0 && my <= lay->ySec2Box1) {
				static const WORD pX[4][2] = { { 14, 76 }, { 92, 154 }, { 166, 228 }, { 244, 306 } };
				short maxPlayers = (input == 2) ? 2 : 4;
				for (WORD p = 0; p < maxPlayers; p++) {
					if (mx >= pX[p][0] && mx <= pX[p][1]) {
						players = (short)(p + 1);
						row = 2;
						if (oldRow != row) renderOptionRowByIndex(&screen->RastPort, oldRow, row, input, players, collision, music, lay);
						renderPlayersRow(&screen->RastPort, row, input, players, lay);
						break;
					}
				}
				continue;
			} else if (pointInRect(mx, my, 20, lay->ySec3Box0, 148, lay->ySec3Box1)) {
				collision = 0;
				row = 3;
				if (oldRow != row) renderOptionRowByIndex(&screen->RastPort, oldRow, row, input, players, collision, music, lay);
				renderCollisionRow(&screen->RastPort, row, collision, lay);
				continue;
			} else if (pointInRect(mx, my, 172, lay->ySec3Box0, 300, lay->ySec3Box1)) {
				collision = 1;
				row = 3;
				if (oldRow != row) renderOptionRowByIndex(&screen->RastPort, oldRow, row, input, players, collision, music, lay);
				renderCollisionRow(&screen->RastPort, row, collision, lay);
				continue;
			} else if (pointInRect(mx, my, 20, lay->ySec4Box0, 148, lay->ySec4Box1)) {
				music = 1;
				row = 4;
				if (oldRow != row) renderOptionRowByIndex(&screen->RastPort, oldRow, row, input, players, collision, music, lay);
				renderMusicRow(&screen->RastPort, row, music, lay);
				continue;
			} else if (pointInRect(mx, my, 172, lay->ySec4Box0, 300, lay->ySec4Box1)) {
				music = 0;
				row = 4;
				if (oldRow != row) renderOptionRowByIndex(&screen->RastPort, oldRow, row, input, players, collision, music, lay);
				renderMusicRow(&screen->RastPort, row, music, lay);
				continue;
			} else if (pointInRect(mx, my, 95, lay->ySec5Box0, 225, lay->ySec5Box1)) {
				applyOptionsAndStart(input, players, collision, music);
				return;
			}
		}

		/* Keyboard and Joystick navigation with repeat cooldown */
		BOOL actLeft  = leftPressed(joyState)  || (keyPressed == ARROW_LEFT);
		BOOL actRight = rightPressed(joyState) || (keyPressed == ARROW_RIGHT);
		BOOL actUp    = upPressed(joyState)    || (keyPressed == ARROW_UP);
		BOOL actDown  = downPressed(joyState)  || (keyPressed == ARROW_DOWN);
		BOOL actFire  = firePressed(joyState)  || (keyPressed == SPACE);

		if (!actLeft && !actRight && !actUp && !actDown && !actFire) {
			navCooldown = 0;
			continue;
		}
		if (navCooldown > 0) {
			navCooldown--;
			continue;
		}
		navCooldown = 7;

		if (row == 1) {
			if (actRight && input == 1) {
				input = 2;
				if (players > 2) players = 2;
				renderControlRow(&screen->RastPort, row, input, lay);
				renderPlayersRow(&screen->RastPort, row, input, players, lay);
			} else if (actLeft && input == 2) {
				input = 1;
				renderControlRow(&screen->RastPort, row, input, lay);
				renderPlayersRow(&screen->RastPort, row, input, players, lay);
			} else if (actDown || actFire) {
				row = 2;
				renderControlRow(&screen->RastPort, row, input, lay);
				renderPlayersRow(&screen->RastPort, row, input, players, lay);
			}
		} else if (row == 2) {
			short maxPlayers = (input == 2) ? 2 : 4;
			if (actRight && players < maxPlayers) {
				players++;
				renderPlayersRow(&screen->RastPort, row, input, players, lay);
			} else if (actLeft && players > 1) {
				players--;
				renderPlayersRow(&screen->RastPort, row, input, players, lay);
			} else if (actUp) {
				row = 1;
				renderControlRow(&screen->RastPort, row, input, lay);
				renderPlayersRow(&screen->RastPort, row, input, players, lay);
			} else if (actDown || actFire) {
				row = 3;
				renderPlayersRow(&screen->RastPort, row, input, players, lay);
				renderCollisionRow(&screen->RastPort, row, collision, lay);
			}
		} else if (row == 3) {
			if (actRight && collision == 0) {
				collision = 1;
				renderCollisionRow(&screen->RastPort, row, collision, lay);
			} else if (actLeft && collision == 1) {
				collision = 0;
				renderCollisionRow(&screen->RastPort, row, collision, lay);
			} else if (actUp) {
				row = 2;
				renderPlayersRow(&screen->RastPort, row, input, players, lay);
				renderCollisionRow(&screen->RastPort, row, collision, lay);
			} else if (actDown || actFire) {
				row = 4;
				renderCollisionRow(&screen->RastPort, row, collision, lay);
				renderMusicRow(&screen->RastPort, row, music, lay);
			}
		} else if (row == 4) {
			if (actRight && music == 1) {
				music = 0;
				renderMusicRow(&screen->RastPort, row, music, lay);
			} else if (actLeft && music == 0) {
				music = 1;
				renderMusicRow(&screen->RastPort, row, music, lay);
			} else if (actUp) {
				row = 3;
				renderCollisionRow(&screen->RastPort, row, collision, lay);
				renderMusicRow(&screen->RastPort, row, music, lay);
			} else if (actDown || actFire) {
				row = 5;
				renderMusicRow(&screen->RastPort, row, music, lay);
				renderStartRow(&screen->RastPort, row, lay);
			}
		} else if (row == 5) {
			if (actUp) {
				row = 4;
				renderMusicRow(&screen->RastPort, row, music, lay);
				renderStartRow(&screen->RastPort, row, lay);
			} else if (actFire) {
				applyOptionsAndStart(input, players, collision, music);
				return;
			}
		}
	}
}
