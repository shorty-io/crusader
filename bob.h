#ifndef _BOB_H
#define _BOB_H

#include <exec/types.h>
#include <graphics/rastport.h>
#include <graphics/gfx.h>

struct NativeBob {
    WORD x, y;                     // Current position on the playfield
    WORD oldX[2], oldY[2];         // Position history for Frame 0 and Frame 1
    WORD width, height;            // Dimensions in pixels (e.g., 32x32)
    WORD wordWidth;                // Width calculated in words: ((width + 15) / 16) + 1
    WORD depth;                    // Number of bitplanes (matching your screen depth)
    ULONG planeSize;               // Pre-calculated plane size in bytes
    
    struct BitMap *sourceBitMap;   // Tracks initialized OS planes context securely
    struct BitMap *maskBitMap;     // Pre-initialized OS mask bitmap for fast blitting
    
    UBYTE *sourceImage;            // Pointer to raw planar image bytes
    UBYTE *sourceMask;             // Pointer to the automatically generated 1-bit mask
    WORD srcX, srcY;               // Source coordinates on the texture strip (usually 0,0)
    
    // Isolated background tracking caches for alternating double-buffer screens
    WORD *saveBuffer[2]; 
    BOOL firstFrame[2];            // Safety flags to prevent erasing on initialization loops
    BOOL hasOwnedMask;
};

// Core Engine Prototypes
struct NativeBob *createNativeBob(UBYTE *sourceImage, WORD srcX, WORD srcY, WORD width, WORD height, WORD depth);
struct NativeBob *createNativeBobWithMask(UBYTE *sourceImage, UBYTE *sourceMask, WORD srcX, WORD srcY, WORD width, WORD height, WORD depth);
void deleteNativeBob(struct NativeBob *nb);
void eraseNativeBob(struct NativeBob *nb, struct RastPort *rp);
void drawNativeBob(struct NativeBob *nb, struct RastPort *rp);
void changeImage(struct NativeBob *nb, UBYTE *newImage);
void generateInterleavedMask(const UWORD *src, UWORD *dst, WORD wordWidth, WORD height, WORD depth);
UBYTE * getBobImage(struct BitMap *bobsImage, int width, int height, int depth, int offsetX);
UBYTE * getBobImageFlags(struct BitMap *bobsImage, int width, int height, int depth, int offsetX, ULONG memFlags);
ULONG getBobImageSize(int width, int height, int depth);
void resetNativeBob(struct NativeBob *nb);
void convertPlanarToInterleaved(const UWORD *src, UWORD *dst, WORD wordWidth, WORD height, WORD depth);
void closeBobs();

#endif
