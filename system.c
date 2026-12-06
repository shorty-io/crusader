#include <stdlib.h>
#include "system.h"
#include <proto/exec.h>
#include <proto/graphics.h>
#include <proto/dos.h>
#include "ilbmr.h"
#include "tiles.h"
#include "debug.h"
#include "ball.h"
#include "castle.h"
#include "game.h"
#include "sprite.h"
#include "copper.h"

struct BitMap *playBitMap[2] = { NULL, NULL };
static PLANEPTR playBuffer[2] = { NULL, NULL };
static ULONG playBufferSize = 0;
BOOL useDoubleBuffer = TRUE;
WORD toggleFrame = 0;
BOOL doubleBufferSync = FALSE;
struct Screen *screen = NULL;
struct Window *backdrop = NULL;
struct ViewPort *vp = NULL;
struct IntuiMessage *message = NULL;
struct GfxBase *gfxBase = NULL;
struct RastPort *hiddenRastPorts[2] = {NULL, NULL};  // Two structurally sound RastPorts
struct RastPort *currentHiddenRP = NULL;             // Global pointer games rules will use


struct NewScreen ns = 		{ 0, 0, 		// Start position
							  320, 200, 5,	// Width, height, depth
							  0, 0, 		// Default detail pen, block pen
							  SPRITES, 		// Viewing mode
							  CUSTOMSCREEN | CUSTOMBITMAP | SCREENQUIET,
							  NULL,
							  NULL,
							  NULL,
							  NULL };

struct NewWindow nw = 		{ 	0, 0, 		// Start position
							    320, 200, 	// Width and height
								0, 0,		// Detail pen, block pen
								RAWKEY, 	// IDCMPFlags (ensures reliable keyboard input on Kickstart 1.3+)
								BORDERLESS|SIMPLE_REFRESH|BACKDROP|ACTIVATE|NOCAREREFRESH|WFLG_RMBTRAP,	// Flags
								NULL,
								NULL,
								NULL,
								NULL,
								NULL,
								0, 0, 	// MinWidth, MinHeight
								0, 0, 	// MaxWidth, MaxHeight
								CUSTOMSCREEN };


__chip USHORT initcolortable[] = { 0x111, 0x432, 0x654, 0x000, 0x221, 0x111, 0x242, 0x131,
		                           0x875, 0x322, 0x543, 0x986, 0x121, 0x232, 0x553, 0xbba,
								   0xbff, 0xfff, 0xff3, 0xfd3, 0xfa1, 0x6cf, 0x27e, 0xfa1,
								   0xe21, 0x6cf, 0x27e, 0xfa1, 0xa22, 0xa44, 0xf88, 0xfa1 };



__chip UWORD pointerImage[] = { 0,0,0,0,0,0 };

long resolutionX;
long resolutionY;
BOOL palSystem;

BOOL openScreen() {
	if (!(IntuitionBase = (struct IntuitionBase *) OpenLibrary("intuition.library", 0))) {
		dprintf("%s: Unable to open intuition.library\n", __FUNCTION__);
		return FALSE;
	}

	if (!(gfxBase = (struct GfxBase *) OpenLibrary("graphics.library", 0))) {
		dprintf("%s: Unable to open graphics.library\n", __FUNCTION__);
		return FALSE;
	}

	resolutionX = 320;
	if (gfxBase->DisplayFlags & NTSC) {
		palSystem = FALSE;
		resolutionY = 200;
	}
	if (gfxBase->DisplayFlags & PAL) {
		palSystem = TRUE;
		resolutionY = 256;
	}
	
	ns.Height = resolutionY;
	nw.Height = resolutionY;
	nw.MaxHeight = resolutionY;



	ULONG planeRowBytes = resolutionX / 8;
	ULONG interleavedRowBytes = planeRowBytes * 5;
	playBufferSize = interleavedRowBytes * (resolutionY + 8);

	// Safely clear array tracking layers out entirely before beginning allocation sequences
	for(int db = 0; db < 2; db++) {
		playBitMap[db] = NULL;
		playBuffer[db] = NULL;
	}

	for(int db = 0; db < 2; db++) {
		if((playBitMap[db] = (struct BitMap*) AllocMem(sizeof(struct BitMap), MEMF_CHIP | MEMF_CLEAR)) == NULL) {
			dprintf("%s: Unable to allocate chip memory for BitMap structure!\n", __FUNCTION__);
			closeScreen(); // Safely clear out what WAS successfully allocated up to this point
			return FALSE;
		}
		InitBitMap(playBitMap[db], 5, resolutionX, resolutionY);
		playBitMap[db]->BytesPerRow = interleavedRowBytes;

		if((playBuffer[db] = (PLANEPTR) AllocMem(playBufferSize, MEMF_CHIP | MEMF_CLEAR)) == NULL) {
			dprintf("%s: Unable to allocate chip memory for interleaved bit planes!\n", __FUNCTION__);
			closeScreen();
			return FALSE;
		}

		for (int i = 0; i < 5; i++) {
			playBitMap[db]->Planes[i] = playBuffer[db] + (i * planeRowBytes);
		}

		hiddenRastPorts[db] = (struct RastPort *) AllocMem(sizeof(struct RastPort), MEMF_PUBLIC | MEMF_CLEAR);
		if (hiddenRastPorts[db] == NULL) {
			closeScreen();
			return FALSE;
		}

		InitRastPort(hiddenRastPorts[db]);
		hiddenRastPorts[db]->BitMap = playBitMap[db];
		SetBPen(hiddenRastPorts[db], 0); 
		SetDrMd(hiddenRastPorts[db], JAM1);
		hiddenRastPorts[db]->Flags = DBUFFER;
	}

	currentHiddenRP = hiddenRastPorts[toggleFrame ^ 1];
	dprintf("OpenScreen currentHiddenRP=%d, bitMap=%d, depth=%d\n", currentHiddenRP, currentHiddenRP->BitMap, currentHiddenRP->BitMap->Depth);
	ns.CustomBitMap = playBitMap[0];

	if ((screen = (struct Screen *) OpenScreen(&ns)) == NULL) {
		dprintf("%s: Unable to do OpenScreen()!\n", __FUNCTION__);
		closeScreen();
		return FALSE;
	}
	screen->RastPort.Flags = DBUFFER;
	nw.Screen = screen;
	ShowTitle(screen, FALSE);

	if ((backdrop = (struct Window *) OpenWindow(&nw)) == NULL) {
		dprintf("%s: Unable to do OpenWindow()!\n", __FUNCTION__);
		closeScreen();
		return FALSE;
	}
	vp = &screen->ViewPort;
	SetBPen(&screen->RastPort, 0);
	hideIntuiPointer(backdrop);
#ifdef _ROM13
	ReportMouse(backdrop, FALSE);
#else
	ReportMouse(FALSE, backdrop);
#endif

	screen->BitMap.BytesPerRow = playBitMap[toggleFrame]->BytesPerRow;
	screen->RastPort.BitMap = playBitMap[toggleFrame];
	screen->ViewPort.RasInfo->BitMap = playBitMap[toggleFrame];

	return TRUE;
}

void closeScreen() {
	removeBiomeCopperGradient();
	stopScreenQuake();
	WaitBlit(); // Block out active blits safely before altering handles

	if (backdrop) {
		if (backdrop->UserPort) {
			struct Message *msg;
			while ((msg = GetMsg(backdrop->UserPort)) != NULL) {
				ReplyMsg(msg);
			}
		}
		CloseWindow(backdrop);
		backdrop = NULL;
	}

	// Dynamic Tracking Flag: Did Intuition deallocate playBitMap[0] on CloseScreen()?
	BOOL intuitionFreedFirstBM = FALSE;
	if (screen) {
		CloseScreen(screen);
		screen = NULL;
		intuitionFreedFirstBM = TRUE; // Intuition has taken care of playBitMap[0] shell!
	}

	for(int db = 0; db < 2; db++) {
		if(playBuffer[db] != NULL) {
			FreeMem(playBuffer[db], playBufferSize);
			playBuffer[db] = NULL;
		}

		if(playBitMap[db] != NULL) {
			for (int i = 0; i < 5; i++) {
				playBitMap[db]->Planes[i] = NULL;
			}
			
			// FIX: Only call FreeMem on playBitMap[0] if CloseScreen didn't consume it first!
			if (db == 0 && intuitionFreedFirstBM) {
				playBitMap[0] = NULL; // Skip to clear the 0100 0009 double-free alert!
				continue;
			}
			
			FreeMem(playBitMap[db], sizeof(struct BitMap));
			playBitMap[db] = NULL;
		}
		if (hiddenRastPorts[db] != NULL) {
			FreeMem(hiddenRastPorts[db], sizeof(struct RastPort));
			hiddenRastPorts[db] = NULL;
		}
	}

	currentHiddenRP = NULL; 

	if (gfxBase) {
		CloseLibrary((struct Library*)gfxBase);
		gfxBase = NULL;
	}
	if (IntuitionBase) {
		CloseLibrary((struct Library*)IntuitionBase);
		IntuitionBase = NULL;
	}
}


static UWORD *copperBplHi[5] = { NULL, NULL, NULL, NULL, NULL };
static UWORD *copperBplLo[5] = { NULL, NULL, NULL, NULL, NULL };
static BOOL copperBplCached = FALSE;

/**
 * Scans gfxBase->LOFlist for the 5 BPLxPTH/L CMOVE pairs matching bm->Planes[0..4].
 * Caching these 10 pointers allows toggleDoubleBuffer() to flip frames in ~17 us
 * instead of calling ScrollVPort() (~5-8 ms on a 7 MHz 68000).
 */
static void cacheCopperBitplaneSlots(struct BitMap *bm) {
	copperBplCached = FALSE;
	for (int p = 0; p < 5; p++) {
		copperBplHi[p] = NULL;
		copperBplLo[p] = NULL;
	}
	if (!gfxBase || !gfxBase->LOFlist || !bm) {
		return;
	}

	/* Scan the active hardware copper list for BPL1PTH..BPL5PTL (0x0E0..0x0F2)
	 * matching bm->Planes[0..4]. Do NOT assume PTH and PTL are adjacent. */
	UWORD *cop = gfxBase->LOFlist;
	int foundHi = 0;
	int foundLo = 0;
	for (int guard = 0; guard < 2048; guard++) {
		UWORD reg = cop[0];
		UWORD val = cop[1];
		if (reg == 0xFFFF && val == 0xFFFE) {
			break;
		}
		if (reg >= 0x0E0 && reg <= 0x0F2) {
			int plane = (reg - 0x0E0) >> 2;
			BOOL isLo = ((reg & 2) != 0);
			if (plane >= 0 && plane < 5) {
				ULONG target = (ULONG)bm->Planes[plane];
				if (!isLo && !copperBplHi[plane] && val == (UWORD)(target >> 16)) {
					copperBplHi[plane] = &cop[1];
					foundHi++;
				} else if (isLo && !copperBplLo[plane] && val == (UWORD)(target & 0xFFFF)) {
					copperBplLo[plane] = &cop[1];
					foundLo++;
				}
				if (foundHi == 5 && foundLo == 5) {
					copperBplCached = TRUE;
					return;
				}
			}
		}
		cop += 2;
	}
}

BOOL isCopperFastSwapActive(void) {
	return copperBplCached;
}

/**
 * Mirrors playBuffer[0] into playBuffer[1], displays playBitMap[0], and
 * caches the hardware copper BPLxPT slots for fast tear-free buffer swaps.
 */
void syncDoubleBufferFromPrimary(void) {
	if (!screen || !playBitMap[0] || !playBitMap[1] || !playBuffer[0] || !playBuffer[1]) {
		return;
	}
	WaitBlit();
	CopyMem(playBuffer[0], playBuffer[1], playBufferSize);

	WaitTOF();
	toggleFrame = 0;
	stopScreenQuake();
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
	cacheCopperBitplaneSlots(playBitMap[0]);
}

void toggleDoubleBuffer(BOOL saveBitMap) {
	if(!useDoubleBuffer) {
		WaitTOF(); 
		return;
	}

	WORD shakeX = getScreenShakeX();
	WORD shakeY = getScreenShakeY();

	/* Fast path: patch hardware copper BPLxPTH/L BEFORE WaitTOF() so the copper
	 * switches cleanly to the newly rendered buffer at the very next VBlank (line 0).
	 * Also applies vertical screen shake directly via bitplane pointer offset (using
	 * the +8 extra rows in playBuffer), avoiding ScrollVPort() horizontal wrap artifacts
	 * on Kickstart 1.3 interleaved bitmaps and keeping explosion frames fast. */
	if (copperBplCached &&
	    screen->ViewPort.RasInfo->RxOffset == 0 && screen->ViewPort.RasInfo->RyOffset == 0) {
		WaitBlit();

		toggleFrame ^= 1;
		currentHiddenRP = hiddenRastPorts[toggleFrame ^ 1];

		WORD vy = (shakeY < 0) ? -shakeY : shakeY;
		if (vy > 6) vy = 6;
		ULONG yByteOff = (ULONG)vy * (ULONG)playBitMap[toggleFrame]->BytesPerRow;

		struct BitMap *visBM = playBitMap[toggleFrame];
		for (int p = 0; p < 5; p++) {
			ULONG addr = (ULONG)visBM->Planes[p] + yByteOff;
			*copperBplHi[p] = (UWORD)(addr >> 16);
			*copperBplLo[p] = (UWORD)(addr & 0xFFFF);
		}

		screen->ViewPort.RasInfo->BitMap = visBM;
		screen->BitMap.BytesPerRow = visBM->BytesPerRow;
		for (int p = 0; p < screen->BitMap.Depth; p++) {
			screen->BitMap.Planes[p] = visBM->Planes[p];
		}

		WaitTOF();
		return;
	}

	// 1. Synchronize to vertical blanking BEFORE altering display pointers or copper lists!
	WaitBlit();
	WaitTOF();

	// 2. Cycle frame index
	toggleFrame ^= 1;

	// 3. Swap the target to the hidden RastPort for next frame's drawing
	currentHiddenRP = hiddenRastPorts[toggleFrame ^ 1];

	// 4. Point the view layer to the visible buffer frame
	screen->ViewPort.RasInfo->BitMap = playBitMap[toggleFrame];
	screen->BitMap.BytesPerRow = playBitMap[toggleFrame]->BytesPerRow;
	screen->ViewPort.RasInfo->RxOffset = shakeX;
	screen->ViewPort.RasInfo->RyOffset = shakeY;
	for (int p = 0; p < screen->BitMap.Depth; p++) {
		screen->BitMap.Planes[p] = playBitMap[toggleFrame]->Planes[p];
	}

	// 5. Direct copper to refresh register maps during vertical blank
	ScrollVPort(&screen->ViewPort);

	// 6. Re-cache copper BPLPT slots once screen shake settles back to (0, 0)
	if (shakeX == 0 && shakeY == 0) {
		cacheCopperBitplaneSlots(playBitMap[toggleFrame]);
	} else {
		copperBplCached = FALSE;
	}

	// 7. Blit boundary sync
	WaitBlit();
}




void hideIntuiPointer(struct Window *window) {
	ClearPointer(window);
	SetPointer(window, pointerImage, 0L, 16L, 0L, 0L);
}


BOOL loadPlayField(const char *image, BOOL toRastPort) {
	struct BitMap imgBM;
	UWORD titleColors[32];
	BitMapHeader hdr = loadImageWithPalette(image, &imgBM, titleColors, 32);
	if (hdr.nPlanes == 0) {
		dprintf("%s: Image '%s' not found!\n", __FUNCTION__, image);
		return FALSE;
	}
	if (toRastPort) {
		LoadRGB4(vp, titleColors, 32);
		if (resolutionY <= 200 && imgBM.Rows >= 250) {
			/* NTSC (200-line): keep top artwork (0..139) and shift the parchment
			 * scroll + wooden rollers (182..241) cleanly into rows 140..199. */
			BltBitMapRastPort(&imgBM, 0, 0, &screen->RastPort, 0, 0, 320, 140, 0xc0);
			BltBitMapRastPort(&imgBM, 0, 182, &screen->RastPort, 0, 140, 320, 60, 0xc0);
		} else {
			int maxRows = (imgBM.Rows < resolutionY) ? imgBM.Rows : resolutionY;
			BltBitMapRastPort(&imgBM, 0, 0, &screen->RastPort, 0, 0, 320, maxRows, 0xc0);
		}
		WaitBlit();
	} else {
		LoadRGB4(vp, &initcolortable[0], 32);
		BltBitMap(&imgBM, 0, 0, screen->RastPort.BitMap, 0, 0, 320, 200, 0xc0, 0xff, 0);
	}
	freeBitMap(&imgBM);
	return TRUE;
}

void drawPlayfield() {
	int biome = 1;
	if (roundNo > 0) {
		biome = ((roundNo - 1) % 4) + 1;
	}
	loadLandscape(biome);
	setPaddleBiome(biome);
	setBiomeCopperGradient(biome);

	LoadRGB4(vp, &initcolortable[0], 32);

	// 1. Copy pristine continuous landscape & render castle layers on buffer 0
	if (landscapeBitMap.Planes[0] != NULL) {
		copyLandscapeRect(0, 0, 320, resolutionY, hiddenRastPorts[0]);
	} else {
		clearRP(hiddenRastPorts[0]);
	}
	drawTiles(hiddenRastPorts[0]);
	drawAllInnerSanctums(hiddenRastPorts[0]);
	WaitBlit();

	// 2. Copy pristine continuous landscape & render castle layers on buffer 1
	if (landscapeBitMap.Planes[0] != NULL) {
		copyLandscapeRect(0, 0, 320, resolutionY, hiddenRastPorts[1]);
	} else {
		clearRP(hiddenRastPorts[1]);
	}
	refreshPlayfieldTiles(hiddenRastPorts[1]);
	drawAllInnerSanctums(hiddenRastPorts[1]);
	WaitBlit();

	// 3. Set buffer 0 as the initial visible frame and buffer 1 as the first backbuffer
	WaitTOF();
	toggleFrame = 0;
	stopScreenQuake();
	currentHiddenRP = hiddenRastPorts[1];
	screen->RastPort.BitMap = playBitMap[0];
	screen->ViewPort.RasInfo->BitMap = playBitMap[0];
	screen->ViewPort.RasInfo->RxOffset = 0;
	screen->ViewPort.RasInfo->RyOffset = 0;
	for (int p = 0; p < screen->BitMap.Depth; p++) {
		screen->BitMap.Planes[p] = playBitMap[0]->Planes[p];
	}
	ScrollVPort(&screen->ViewPort);
	WaitBlit();
	cacheCopperBitplaneSlots(playBitMap[0]);

	// 4. Reset NativeBob save buffers and flags so no stale frames are restored
	resetBallBobs();
}


/**
 * Clear the rastport.
 */
void clearRP(struct RastPort *rp) {
	if (!rp) return;
	SetAPen(rp, 0);
	RectFill(rp, 0, 0, resolutionX - 1, resolutionY - 1);
}

/**
 * Prints shaded text.
 */
void printShadedText(short color, short posX, short posY, char *str, short length) {
	SetDrMd(&screen->RastPort, JAM1);
	SetAPen(&screen->RastPort, 1);
	Move(&screen->RastPort, posX - 2, posY + 2);
	Text(&screen->RastPort, str, length);
	SetAPen(&screen->RastPort, color);
	Move(&screen->RastPort, posX, posY);
	Text(&screen->RastPort, str, length);
}

/**
 * Draws box.
 */
void drawBox(short xmin, short ymin, short xmax, short ymax, ULONG color) {
	ULONG savedColor = (ULONG)screen->RastPort.FgPen;
	SetAPen(&screen->RastPort, color);
	Move(&screen->RastPort, xmin, ymin);
	Draw(&screen->RastPort, xmax, ymin);
	Draw(&screen->RastPort, xmax, ymax);
	Draw(&screen->RastPort, xmin, ymax);
	Draw(&screen->RastPort, xmin, ymin);
	SetAPen(&screen->RastPort, savedColor);
}

/**
 * Random number between 0 and max.
 */
int rnd(UWORD max) {
	int result = rand() % ((int)max + 1);
	return(result);
}

BOOL insideBox(struct Box *box, int x, int y) {
    if (x >= box->minX && x <= box->maxX && y >= box->minY && y <= box->maxY) {
        return TRUE;
    }
    return FALSE;
}

void initBitMap(struct BitMap *bitMap) {
	for (int i = 0; i < 8; i++) {
		bitMap->Planes[i] = NULL;
	}
}

void freeBitMap(struct BitMap *bitMap) {
	long length = bitMap->BytesPerRow * bitMap->Rows;

	for (int i = 0; i < 8; i++) {
		if (bitMap->Planes[i] != NULL) {
			dprintf("%s: Freeing %d bytes for plane %d\n", __FUNCTION__, length, i);
			FreeMem(bitMap->Planes[i], length);
			bitMap->Planes[i] = NULL;
		}
	}
}

BOOL isPAL() {
	return palSystem;
}

struct Screen* getScreen() {
	return screen;
}

struct ViewPort * getViewPort() {
	return vp;
}


