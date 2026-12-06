#ifndef _GOTHIC_FONT_H
#define _GOTHIC_FONT_H

#include <exec/types.h>
#include <graphics/rastport.h>
#include <graphics/gfx.h>
#include <string.h>
#include "system.h"

#define GOTHIC_FONT_WIDTH  6
#define GOTHIC_FONT_HEIGHT 7
#define GOTHIC_TRANSPARENT 255

/* 6x7 Slim Medieval pixel font (5x7 glyph + 1px spacing) for ASCII 32 to 127 */
extern const UBYTE gothicFont[96][GOTHIC_FONT_HEIGHT];

/**
 * Draws a single 6x7 glyph directly into the RastPort.
 * Optimized for Amiga 5-bitplane planar screen memory.
 */
void drawGothicChar(struct RastPort *rp, WORD x, WORD y, char ch, UBYTE fgPen, UBYTE bgPen);

/**
 * Draws a string of text at (x, y) into the RastPort.
 */
void drawGothicLine(struct RastPort *rp, WORD x, WORD y, const char *str, UBYTE fgPen, UBYTE bgPen);

#endif /* _GOTHIC_FONT_H */
