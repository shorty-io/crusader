#ifndef ILBMR_H_
#define ILBMR_H_

#include <exec/types.h>
#include <dos/dos.h>
#include <graphics/gfx.h>
#include <graphics/gfxbase.h>
#include <graphics/rastport.h>
#include <intuition/intuition.h>
#include <proto/intuition.h>

typedef struct {
	UWORD width, height;    /* Raster width & height. */
	UWORD x, y;             /* Pixel position. */
	UBYTE nPlanes;          /* Number of source bitplanes. */
	UBYTE masking;          /* Masking */
	UBYTE compression;      /* Compressed or not? */
	UBYTE pad1;             /* Alignment pad */
	UWORD transparentColor;
	UBYTE xAspect, yAspect;
	WORD pageWidth, pageHeight;
} BitMapHeader;

ULONG makeID(const char *IDString);
LONG  findChunk(const char *ChunkName, BPTR FileHandle);
LONG  loadHeader(const char *FileName, BitMapHeader *BMHeader);
LONG  loadColorMap(const char *FileName, UWORD *ColourMap, LONG MaxCol, BitMapHeader *BMHeader);
UBYTE loadRaster(const char *FileName, PLANEPTR *BitPlanes, BitMapHeader *BMHeader);
UBYTE loadImageIntoPlanes(const char *FileName, PLANEPTR *BitPlanes, BitMapHeader *outHeader);
BitMapHeader loadImage(const char *FileName, struct BitMap *bitMap);
BitMapHeader loadImageWithPalette(const char *FileName, struct BitMap *bitMap, UWORD *outColors, WORD maxColors);

#endif /* ILBMR_H_ */
