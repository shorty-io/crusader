#ifndef _SYSTEM_H
#define _SYSTEM_H

#include <stdio.h>
#include <exec/types.h>
#include <graphics/gfx.h>
#include <graphics/gfxbase.h>
#include <graphics/rastport.h>
#include <intuition/intuition.h>
#include <proto/intuition.h>

typedef struct Box {
	short minX;
	short minY;
	short maxX;
	short maxY;
} Box;

extern struct ViewPort *vp;
extern struct Window *backdrop;
extern struct Screen *screen;
extern long resolutionX;
extern long resolutionY;
extern BOOL palSystem;
extern BOOL useDoubleBuffer;
extern WORD toggleFrame;
extern BOOL doubleBufferSync;
extern struct BitMap *playBitMap[];
extern struct RastPort *hiddenRastPorts[2];  // Two structurally sound RastPorts
extern struct RastPort *currentHiddenRP;     // Global pointer games rules will use
extern USHORT initcolortable[];


BOOL openScreen();
void closeScreen();
void toggleDoubleBuffer(BOOL saveBuffer);
void syncDoubleBufferFromPrimary(void);
BOOL isCopperFastSwapActive(void);
void hideIntuiPointer(struct Window *window);
BOOL loadPlayField(const char *image, BOOL toRastPort);
void drawPlayfield();
void clearRP(struct RastPort *rp);
void printShadedText(short color, short posX, short posY, char *str, short length);
void drawBox(short xmin, short ymin, short xmax, short ymax, ULONG color);
int rnd(UWORD max);
BOOL insideBox(struct Box *box, int x, int y);
void initBitMap(struct BitMap *bitMap);
void freeBitMap(struct BitMap *bitMap);
BOOL isPAL();
struct Screen* getScreen();
struct ViewPort * getViewPort();

#endif
