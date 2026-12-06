#include <stdio.h>
#include <string.h>
#include <proto/graphics.h>
#include <proto/exec.h>
#include <hardware/custom.h>
#include "bob.h"
#include "debug.h"
#include "system.h"
#include "tiles.h"

extern struct Custom custom;

/**
 * Converts standard planar frame data to an interleaved scanline layout in memory:
 * Line 0 Pl 0, Line 0 Pl 1 ... Line 0 Pl (D-1), Line 1 Pl 0 ...
 */
void convertPlanarToInterleaved(const UWORD *src, UWORD *dst, WORD wordWidth, WORD height, WORD depth) {
	if (!src || !dst) return;
	for (WORD y = 0; y < height; y++) {
		for (WORD p = 0; p < depth; p++) {
			const UWORD *srcLine = src + (p * height + y) * wordWidth;
			for (WORD w = 0; w < wordWidth; w++) {
				*dst++ = srcLine[w];
			}
		}
	}
}

/**
 * Creates a fast NativeBob structure and allocates safe, static Amiga OS
 * BitMap structures and isolated double-buffered background save arrays.
 */
struct NativeBob *createNativeBob(UBYTE *sourceImage, 
                                 WORD srcX, WORD srcY, 
                                 WORD width, WORD height, 
                                 WORD depth) 
{
	dprintf("Bob with depth=%d\n", depth);
	struct NativeBob *nb;
	
	// Add +1 extra word padding to provide an overflow safety buffer 
	// for the hardware Blitter when shifting on non-16-pixel-aligned X coordinates
	WORD wordWidth = ((width + 15) / 16) + 1; 
	ULONG frameSize = (ULONG)wordWidth * 2 * height * depth;

	nb = (struct NativeBob *)AllocMem(sizeof(struct NativeBob), MEMF_PUBLIC | MEMF_CLEAR);
	if (!nb) {
		return NULL;
	}

	nb->width = width;
	nb->height = height;
	nb->wordWidth = wordWidth;
	nb->depth = depth;
	nb->planeSize = frameSize;
	nb->sourceImage = NULL;
	nb->srcX = srcX;
	nb->srcY = srcY;
	nb->hasOwnedMask = TRUE;

	// 1. Allocate expanded 5-plane interleaved transparency mask in Chip RAM
	nb->sourceMask = (UBYTE *)AllocMem(frameSize, MEMF_CHIP | MEMF_CLEAR);
	if (!nb->sourceMask) {
		deleteNativeBob(nb);
		return NULL;
	}

	// 2. Double-buffer tracking state (backgrounds are cleanly restored via restoreTilesArea)
	for (int i = 0; i < 2; i++) {
		nb->saveBuffer[i] = NULL;
		nb->firstFrame[i] = TRUE;
		nb->oldX[i] = 0;
		nb->oldY[i] = 0;
	}

	// 3. Generate initial mask if source image is provided
	if (sourceImage) {
		changeImage(nb, sourceImage);
	}

	return nb;
}

/**
 * Creates a native BOB using an externally managed/pre-computed transparency mask.
 */
struct NativeBob *createNativeBobWithMask(UBYTE *sourceImage, UBYTE *sourceMask, WORD srcX, WORD srcY, WORD width, WORD height, WORD depth) {
	WORD wordWidth = ((width + 15) / 16) + 1;
	ULONG frameSize = (ULONG)wordWidth * 2 * height * depth;

	struct NativeBob *nb = (struct NativeBob *)AllocMem(sizeof(struct NativeBob), MEMF_PUBLIC | MEMF_CLEAR);
	if (!nb) {
		return NULL;
	}

	nb->width = width;
	nb->height = height;
	nb->wordWidth = wordWidth;
	nb->depth = depth;
	nb->planeSize = frameSize;
	nb->sourceImage = sourceImage;
	nb->sourceMask = sourceMask;
	nb->srcX = srcX;
	nb->srcY = srcY;
	nb->hasOwnedMask = FALSE;

	for (int i = 0; i < 2; i++) {
		nb->saveBuffer[i] = NULL;
		nb->firstFrame[i] = TRUE;
		nb->oldX[i] = 0;
		nb->oldY[i] = 0;
	}

	return nb;
}

/**
 * Frees all localized structural components, OS structures, and Chip RAM arrays cleanly.
 */
void deleteNativeBob(struct NativeBob *nb) {
	if (nb) {
		ULONG frameSize = (ULONG)nb->wordWidth * 2 * nb->height * nb->depth;
		
		if (nb->hasOwnedMask && nb->sourceMask) {
			FreeMem(nb->sourceMask, frameSize);
			nb->sourceMask = NULL;
		}

		for (int i = 0; i < 2; i++) {
			if (nb->saveBuffer[i]) {
				FreeMem(nb->saveBuffer[i], frameSize);
				nb->saveBuffer[i] = NULL;
			}
		}

		if (nb->sourceBitMap) {
			FreeMem(nb->sourceBitMap, sizeof(struct BitMap));
			nb->sourceBitMap = NULL;
		}
		if (nb->maskBitMap) {
			FreeMem(nb->maskBitMap, sizeof(struct BitMap));
			nb->maskBitMap = NULL;
		}

		FreeMem(nb, sizeof(struct NativeBob));
	}
}

/**
 * Changes the active raw frame data source image pointer and regenerates its expanded interleaved transparency mask.
 */
void generateInterleavedMask(const UWORD *src, UWORD *dst, WORD wordWidth, WORD height, WORD depth) {
	if (!src || !dst) return;

	if (depth == 5 && wordWidth == 3) {
		/* 32-pixel wide bobs (balls): 2 data words (1 ULONG) + 1 zero pad word per plane row.
		 * Using 32-bit ULONG OR/writes is ~3x faster on 68000 (stride 6 bytes is 16-bit even-aligned). */
		for (WORD y = 0; y < height; y++) {
			ULONG m01 = *(const ULONG *)(src + 0)
			          | *(const ULONG *)(src + 3)
			          | *(const ULONG *)(src + 6)
			          | *(const ULONG *)(src + 9)
			          | *(const ULONG *)(src + 12);
			src += 15;

			*(ULONG *)(dst + 0)  = m01; dst[2]  = 0;
			*(ULONG *)(dst + 3)  = m01; dst[5]  = 0;
			*(ULONG *)(dst + 6)  = m01; dst[8]  = 0;
			*(ULONG *)(dst + 9)  = m01; dst[11] = 0;
			*(ULONG *)(dst + 12) = m01; dst[14] = 0;
			dst += 15;
		}
	} else if (depth == 5 && wordWidth == 2) {
		/* 16-pixel wide bobs (paddles): 1 data word + 1 zero pad word per plane row. */
		for (WORD y = 0; y < height; y++) {
			UWORD m0 = src[0] | src[2] | src[4] | src[6] | src[8];
			src += 10;

			dst[0] = m0; dst[1] = 0;
			dst[2] = m0; dst[3] = 0;
			dst[4] = m0; dst[5] = 0;
			dst[6] = m0; dst[7] = 0;
			dst[8] = m0; dst[9] = 0;
			dst += 10;
		}
	} else if (depth == 5 && wordWidth == 5) {
		/* 64-pixel wide bobs (e.g. big explosion): 4 data words + 1 zero pad word per plane row */
		for (WORD y = 0; y < height; y++) {
			UWORD m0 = src[0] | src[5] | src[10] | src[15] | src[20];
			UWORD m1 = src[1] | src[6] | src[11] | src[16] | src[21];
			UWORD m2 = src[2] | src[7] | src[12] | src[17] | src[22];
			UWORD m3 = src[3] | src[8] | src[13] | src[18] | src[23];
			src += 25;

			for (WORD p = 0; p < 5; p++) {
				dst[0] = m0; dst[1] = m1; dst[2] = m2; dst[3] = m3; dst[4] = 0;
				dst += 5;
			}
		}
	} else if (depth == 5) {
		for (WORD y = 0; y < height; y++) {
			const UWORD *p0 = src + (y * 5 + 0) * wordWidth;
			const UWORD *p1 = src + (y * 5 + 1) * wordWidth;
			const UWORD *p2 = src + (y * 5 + 2) * wordWidth;
			const UWORD *p3 = src + (y * 5 + 3) * wordWidth;
			const UWORD *p4 = src + (y * 5 + 4) * wordWidth;

			UWORD m0 = p0[0] | p1[0] | p2[0] | p3[0] | p4[0];
			UWORD m1 = (wordWidth > 1) ? (p0[1] | p1[1] | p2[1] | p3[1] | p4[1]) : 0;
			UWORD m2 = (wordWidth > 2) ? (p0[2] | p1[2] | p2[2] | p3[2] | p4[2]) : 0;
			UWORD m3 = (wordWidth > 3) ? (p0[3] | p1[3] | p2[3] | p3[3] | p4[3]) : 0;
			UWORD m4 = 0;

			for (WORD p = 0; p < 5; p++) {
				*dst++ = m0;
				if (wordWidth > 1) *dst++ = m1;
				if (wordWidth > 2) *dst++ = m2;
				if (wordWidth > 3) *dst++ = m3;
				if (wordWidth > 4) *dst++ = m4;
			}
		}
	} else {
		for (WORD y = 0; y < height; y++) {
			UWORD m[8];
			for (WORD w = 0; w < wordWidth && w < 8; w++) {
				UWORD combined = 0;
				for (WORD p = 0; p < depth; p++) {
					combined |= src[(y * depth + p) * wordWidth + w];
				}
				m[w] = combined;
			}
			for (WORD p = 0; p < depth; p++) {
				for (WORD w = 0; w < wordWidth && w < 8; w++) {
					*dst++ = m[w];
				}
			}
		}
	}
}

void changeImage(struct NativeBob *nb, UBYTE *newImage) {
	if (!nb || !newImage) return;
	if (nb->sourceImage == newImage) return; // Skip if image is already active
	WaitBlit(); // never change mask while the blitter may still read it
	nb->sourceImage = newImage;

	if (nb->sourceMask) {
		generateInterleavedMask((const UWORD *)newImage, (UWORD *)nb->sourceMask, nb->wordWidth, nb->height, nb->depth);
	}
}

/**
 * Restores background tiles onto the currently active Hidden Frame.
 * Always renders from the live tile map so newly damaged/destroyed bricks stay 100% in sync without flickering.
 */
void eraseNativeBob(struct NativeBob *nb, struct RastPort *rp) {
	if (!nb || !rp) return;

	int hiddenFrame = (rp == hiddenRastPorts[1]) ? 1 : 0;

	// Nothing has been drawn into this buffer yet -> nothing to restore
	if (nb->firstFrame[hiddenFrame]) {
		return;
	}

	restoreTilesArea(nb->oldX[hiddenFrame], nb->oldY[hiddenFrame], nb->width, nb->height, rp);
	nb->firstFrame[hiddenFrame] = TRUE;
}

/**
 * Draws the object using single-pass interleaved cookie-cut directly onto the active hidden plane:
 *   1 single hardware blit: D = (A & B) | (~A & C) with minterm 0xCA.
 */
void drawNativeBob(struct NativeBob *nb, struct RastPort *rp) {
	if (!nb || !nb->sourceImage || !nb->sourceMask || !rp || !rp->BitMap) return;

	int hiddenFrame = (rp == hiddenRastPorts[1]) ? 1 : 0;

	WORD bmWidth  = resolutionX;
	WORD bmHeight = resolutionY;
	WORD wordWidth = nb->wordWidth;
	WORD screenWords = bmWidth >> 4;
	WORD planeBytes  = bmWidth >> 3;

	// Screen boundary check with full 4-edge clipping (top, bottom, left, right)
	if (nb->x + nb->width <= 0 || nb->x >= bmWidth || nb->y + nb->height <= 0 || nb->y >= bmHeight) {
		nb->firstFrame[hiddenFrame] = TRUE;
		return;
	}

	WORD topSkip = 0;
	if (nb->y < 0) {
		topSkip = -nb->y;
		if (topSkip >= nb->height) {
			nb->firstFrame[hiddenFrame] = TRUE;
			return;
		}
	}

	WORD screenY = (nb->y < 0) ? 0 : nb->y;
	WORD drawHeight = nb->height - topSkip;
	if (screenY + drawHeight > bmHeight) {
		drawHeight = bmHeight - screenY;
	}
	if (drawHeight <= 0) {
		nb->firstFrame[hiddenFrame] = TRUE;
		return;
	}
	WORD blitLines = drawHeight * nb->depth;

	UBYTE *screenBase = (UBYTE *)rp->BitMap->Planes[0];

	nb->oldX[hiddenFrame] = nb->x;
	nb->oldY[hiddenFrame] = nb->y;

	// =================================================================
	// COOKIE-CUT: 1 single hardware blit renders masked BOB to screen
	// D = (A & B) | (~A & C) -> minterm 0xCA
	// =================================================================
	if (nb->x < 0) {
		WORD negX = -nb->x;
		WORD srcWordSkip = negX >> 4;
		WORD shiftLeft   = negX & 15;
		WORD visibleW    = nb->x + nb->width;
		WORD blitWords   = (visibleW + 15) >> 4;
		if (blitWords > screenWords) {
			blitWords = screenWords;
		}
		if (srcWordSkip + blitWords > wordWidth) {
			blitWords = wordWidth - srcWordSkip;
		}
		if (blitWords <= 0) {
			nb->firstFrame[hiddenFrame] = TRUE;
			return;
		}

		WORD srcMod = (wordWidth - blitWords) * 2;
		WORD dstMod = planeBytes - (blitWords * 2);

		if (shiftLeft == 0) {
			ULONG sourceOffset = ((ULONG)topSkip * nb->depth * wordWidth + srcWordSkip) << 1;
			APTR maskPtr  = (APTR)((UBYTE *)nb->sourceMask  + sourceOffset);
			APTR imagePtr = (APTR)((UBYTE *)nb->sourceImage + sourceOffset);
			UBYTE *destAddr = screenBase + (screenY * rp->BitMap->BytesPerRow);

			WaitBlit();
			custom.bltcon0 = 0x0FCA;
			custom.bltcon1 = 0x0000;
			custom.bltafwm = 0xFFFF;
			custom.bltalwm = 0xFFFF;
			custom.bltamod = srcMod;
			custom.bltbmod = srcMod;
			custom.bltcmod = dstMod;
			custom.bltdmod = dstMod;
			custom.bltapt  = maskPtr;
			custom.bltbpt  = imagePtr;
			custom.bltcpt  = (APTR)destAddr;
			custom.bltdpt  = (APTR)destAddr;
			custom.bltsize = (blitLines << 6) | blitWords;
		} else {
			// Descending mode shifts left by shiftLeft; BLTALWM masks the top shiftLeft
			// off-screen bits of the leftmost source word before shifting so they cannot
			// leak into the rightmost word of the next scanline/bitplane.
			WORD srcEndWord = srcWordSkip + blitWords - 1;
			WORD dstEndWord = blitWords - 1;
			ULONG lastSrcByteOff = ((ULONG)((topSkip + drawHeight) * nb->depth - 1) * wordWidth + srcEndWord) << 1;
			ULONG lastDstByteOff = (ULONG)(screenY + drawHeight - 1) * rp->BitMap->BytesPerRow
			                     + (ULONG)(nb->depth - 1) * planeBytes
			                     + (ULONG)(dstEndWord << 1);

			APTR maskPtr  = (APTR)((UBYTE *)nb->sourceMask  + lastSrcByteOff);
			APTR imagePtr = (APTR)((UBYTE *)nb->sourceImage + lastSrcByteOff);
			APTR destPtr  = (APTR)(screenBase + lastDstByteOff);

			WaitBlit();
			custom.bltcon0 = ((UWORD)shiftLeft << 12) | 0x0FCA;
			custom.bltcon1 = ((UWORD)shiftLeft << 12) | 0x0002; /* DESC */
			custom.bltafwm = 0xFFFF;
			custom.bltalwm = (UWORD)(0xFFFFU >> shiftLeft);
			custom.bltamod = srcMod;
			custom.bltbmod = srcMod;
			custom.bltcmod = dstMod;
			custom.bltdmod = dstMod;
			custom.bltapt  = maskPtr;
			custom.bltbpt  = imagePtr;
			custom.bltcpt  = destPtr;
			custom.bltdpt  = destPtr;
			custom.bltsize = (blitLines << 6) | blitWords;
		}
	} else {
		WORD wordOffset = nb->x >> 4;
		WORD shift      = nb->x & 15;
		WORD blitWords  = wordWidth;
		UWORD alwm      = 0xFFFF;
		if (wordOffset + blitWords > screenWords) {
			blitWords = screenWords - wordOffset;
			if (shift > 0) {
				// Mask off the lowest shift bits of the clipped last word before shifting
				// so Channel A carries zeros into the next interleaved scanline/bitplane.
				alwm = (UWORD)(0xFFFFU << shift);
			}
		}
		if (blitWords <= 0) {
			nb->firstFrame[hiddenFrame] = TRUE;
			return;
		}

		WORD srcMod = (wordWidth - blitWords) * 2;
		WORD dstMod = planeBytes - (blitWords * 2);
		WORD byteOffset = wordOffset << 1;

		ULONG sourceOffset = (ULONG)topSkip * nb->depth * wordWidth * 2;
		APTR maskPtr  = (APTR)((UBYTE *)nb->sourceMask  + sourceOffset);
		APTR imagePtr = (APTR)((UBYTE *)nb->sourceImage + sourceOffset);

		UBYTE *destAddr = screenBase + (screenY * rp->BitMap->BytesPerRow) + byteOffset;

		WaitBlit();
		custom.bltcon0 = (shift << 12) | 0x0FCA;
		custom.bltcon1 = (shift << 12);
		custom.bltafwm = 0xFFFF;
		custom.bltalwm = alwm;
		custom.bltamod = srcMod;
		custom.bltbmod = srcMod;
		custom.bltcmod = dstMod;
		custom.bltdmod = dstMod;
		custom.bltapt  = maskPtr;
		custom.bltbpt  = imagePtr;
		custom.bltcpt  = (APTR)destAddr;
		custom.bltdpt  = (APTR)destAddr;
		custom.bltsize = (blitLines << 6) | blitWords;
	}

	nb->firstFrame[hiddenFrame] = FALSE;
}

/**
 * Size in bytes of a padded bob image as allocated by getBobImage().
 * Use this for allocating empty images and for FreeMem().
 */
ULONG getBobImageSize(int width, int height, int depth) {
	WORD paddedWordWidth = ((width + 15) / 16) + 1;
	return (ULONG)paddedWordWidth * height * depth * sizeof(WORD);
}

/**
 * Extracts a unified Bob planar buffer chunk safely from a master sheet into interleaved format with specified memory flags.
 */
UBYTE * getBobImageFlags(struct BitMap *bobsImage, int width, int height, int depth, int offsetX, ULONG memFlags) {
	if (!bobsImage) return NULL;

	WORD paddedWordWidth = ((width + 15) / 16) + 1;
	ULONG paddedBufferSize = getBobImageSize(width, height, depth);

	UBYTE *bobImage = AllocMem(paddedBufferSize, memFlags | MEMF_CLEAR);
	if (bobImage != NULL) {
		int alignedOffsetX = offsetX & ~15; // Enforce word alignment
		int byteSourceOffset = alignedOffsetX / 8;
		int bytesToCopy = width / 8;

		for (int j = 0; j < height; j++) {
			for (int i = 0; i < depth; i++) {
				UBYTE *destAddr = &bobImage[(j * depth + i) * (paddedWordWidth * 2)];
				UBYTE *srcAddr  = &bobsImage->Planes[i][(j * bobsImage->BytesPerRow) + byteSourceOffset];

				if (bytesToCopy > 0) {
					memcpy(destAddr, srcAddr, bytesToCopy);
				}
			}
		}
	}
	return bobImage;
}

UBYTE * getBobImage(struct BitMap *bobsImage, int width, int height, int depth, int offsetX) {
	return getBobImageFlags(bobsImage, width, height, depth, offsetX, MEMF_CHIP);
}

void resetNativeBob(struct NativeBob *nb) {
	if (!nb) return;
	for (int i = 0; i < 2; i++) {
		nb->firstFrame[i] = TRUE;
		nb->oldX[i] = 0;
		nb->oldY[i] = 0;
	}
}

void closeBobs() {}
