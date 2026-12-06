/*
 * Crusader - On-demand Welcome Kitty (Round Won) & Evil Kitty (Game Over) renderer
 * Base masks are computed on the fly (OR of 5 bitplanes); overlay masks are stored in
 * assets/welcome_kitty.dat (26 KB RAM) and assets/evil_kitty.dat (38 KB RAM).
 */

#ifndef _KITTY_IMAGES_H
#define _KITTY_IMAGES_H

#include <exec/types.h>
#include <graphics/rastport.h>
#include <graphics/gfx.h>
#include <proto/graphics.h>
#include "system.h"
#include "asset_loader.h"

#define KITTY_WIDTH 160
#define KITTY_HEIGHT 160
#define KITTY_DEPTH 5
#define KITTY_WORDS_PER_ROW 10
#define KITTY_BASE_PLANE_WORDS (KITTY_WORDS_PER_ROW * KITTY_HEIGHT) /* 1600 words */
#define KITTY_BASE_FRAME_WORDS (KITTY_BASE_PLANE_WORDS * KITTY_DEPTH) /* 8000 words */
#define KITTY_NUM_FRAMES 4

#define WELCOME_PAW_X 96
#define WELCOME_PAW_Y 18
#define WELCOME_PAW_W 48
#define WELCOME_PAW_H 70
#define WELCOME_PAW_WORDS 3
#define WELCOME_PAW_PLANE_WORDS (WELCOME_PAW_WORDS * WELCOME_PAW_H)
#define WELCOME_PAW_FRAME_WORDS (WELCOME_PAW_PLANE_WORDS * KITTY_DEPTH)

#define EVIL_OVER_X 48
#define EVIL_OVER_Y 10
#define EVIL_OVER_W 96
#define EVIL_OVER_H 78
#define EVIL_OVER_WORDS 6
#define EVIL_OVER_PLANE_WORDS (EVIL_OVER_WORDS * EVIL_OVER_H)
#define EVIL_OVER_FRAME_WORDS (EVIL_OVER_PLANE_WORDS * KITTY_DEPTH)

#define WELCOME_KITTY_ASSET_BYTES ((KITTY_BASE_FRAME_WORDS + KITTY_NUM_FRAMES * (WELCOME_PAW_FRAME_WORDS + WELCOME_PAW_PLANE_WORDS)) * sizeof(UWORD))
#define EVIL_KITTY_ASSET_BYTES    ((KITTY_BASE_FRAME_WORDS + KITTY_NUM_FRAMES * (EVIL_OVER_FRAME_WORDS + EVIL_OVER_PLANE_WORDS)) * sizeof(UWORD))

static UBYTE *welcomeKittyBuf = NULL;
static ULONG  welcomeKittySize = 0;
static UBYTE *evilKittyBuf = NULL;
static ULONG  evilKittySize = 0;

static BOOL loadWelcomeKittyAssets(void) {
    if (welcomeKittyBuf) return TRUE;
    welcomeKittyBuf = loadCompressedAsset("assets/welcome_kitty.dat", &welcomeKittySize);
    if (!welcomeKittyBuf || welcomeKittySize < WELCOME_KITTY_ASSET_BYTES) {
        freeCompressedAsset(welcomeKittyBuf, welcomeKittySize);
        welcomeKittyBuf = NULL;
        welcomeKittySize = 0;
        return FALSE;
    }
    return TRUE;
}

static void unloadWelcomeKittyAssets(void) {
    if (welcomeKittyBuf) {
        freeCompressedAsset(welcomeKittyBuf, welcomeKittySize);
        welcomeKittyBuf = NULL;
        welcomeKittySize = 0;
    }
}

static BOOL loadEvilKittyAssets(void) {
    if (evilKittyBuf) return TRUE;
    evilKittyBuf = loadCompressedAsset("assets/evil_kitty.dat", &evilKittySize);
    if (!evilKittyBuf || evilKittySize < EVIL_KITTY_ASSET_BYTES) {
        freeCompressedAsset(evilKittyBuf, evilKittySize);
        evilKittyBuf = NULL;
        evilKittySize = 0;
        return FALSE;
    }
    return TRUE;
}

static void unloadEvilKittyAssets(void) {
    if (evilKittyBuf) {
        freeCompressedAsset(evilKittyBuf, evilKittySize);
        evilKittyBuf = NULL;
        evilKittySize = 0;
    }
}

/**
 * Generic fast cookie-cut blitter for word-aligned or shifted blocks.
 * If maskData is NULL, computes the row mask on the fly as OR of all 5 bitplanes.
 */
static void blitPatch(struct BitMap *bm, const UWORD *planarData, const UWORD *maskData,
                      WORD wordsPerRow, WORD height, WORD startX, WORD startY) {
    if (!bm || !planarData) return;
    WORD bytesPerRow = bm->BytesPerRow;
    WORD startByte = startX >> 3;
    WORD shift = startX & 7;
    WORD planeWords = wordsPerRow * height;
    WORD maxDepth = (bm->Depth < KITTY_DEPTH) ? bm->Depth : KITTY_DEPTH;

    WaitBlit();
    for (WORD y = 0; y < height; y++) {
        WORD rowY = startY + y;
        if (rowY < 0 || rowY >= bm->Rows) continue;

        UWORD computedMask[10];
        const UWORD *msk;
        WORD rowOff = y * wordsPerRow;
        if (maskData) {
            msk = maskData + rowOff;
        } else {
            for (WORD w = 0; w < wordsPerRow; w++) {
                computedMask[w] = planarData[rowOff + w]
                                | planarData[planeWords + rowOff + w]
                                | planarData[2 * planeWords + rowOff + w]
                                | planarData[3 * planeWords + rowOff + w]
                                | planarData[4 * planeWords + rowOff + w];
            }
            msk = computedMask;
        }

        LONG rowOffset = (LONG)rowY * bytesPerRow + startByte;

        for (WORD p = 0; p < maxDepth; p++) {
            PLANEPTR plane = bm->Planes[p];
            if (!plane) continue;

            const UWORD *src = planarData + (p * planeWords) + rowOff;
            UBYTE *dest = plane + rowOffset;

            if (shift == 0) {
                for (WORD w = 0; w < wordsPerRow; w++) {
                    UWORD m = msk[w];
                    UWORD d = src[w];
                    UBYTE m_hi = (UBYTE)(m >> 8);
                    UBYTE m_lo = (UBYTE)m;
                    UBYTE d_hi = (UBYTE)(d >> 8);
                    UBYTE d_lo = (UBYTE)d;
                    WORD byteIdx = w * 2;
                    if (startByte + byteIdx < bytesPerRow) {
                        dest[byteIdx] = (dest[byteIdx] & ~m_hi) | d_hi;
                    }
                    if (startByte + byteIdx + 1 < bytesPerRow) {
                        dest[byteIdx + 1] = (dest[byteIdx + 1] & ~m_lo) | d_lo;
                    }
                }
            } else {
                for (WORD b = 0; b < wordsPerRow * 2; b++) {
                    WORD wordIdx = b >> 1;
                    BOOL isHighByte = (b & 1) == 0;
                    UWORD m = msk[wordIdx];
                    UWORD d = src[wordIdx];
                    UBYTE cur_m = isHighByte ? (UBYTE)(m >> 8) : (UBYTE)m;
                    UBYTE cur_d = isHighByte ? (UBYTE)(d >> 8) : (UBYTE)d;
                    UBYTE out_m = cur_m >> shift;
                    UBYTE out_d = cur_d >> shift;
                    if (startByte + b < bytesPerRow) {
                        dest[b] = (dest[b] & ~out_m) | out_d;
                    }
                }
            }
        }
    }
    WaitBlit();
}

/**
 * Draws the complete Giant 160x160 Welcome Kitty base body.
 */
static void drawWelcomeKittyBase(struct RastPort *rp, WORD startX, WORD startY) {
    if (!welcomeKittyBuf || !rp || !rp->BitMap) return;
    const UWORD *base = (const UWORD *)welcomeKittyBuf;
    blitPatch(rp->BitMap, base, NULL, KITTY_WORDS_PER_ROW, KITTY_HEIGHT, startX, startY);
}

/**
 * Updates the animated waving left paw of the Giant Welcome Kitty.
 */
static void drawWelcomeKittyPaw(struct RastPort *rp, WORD frame, WORD startX, WORD startY) {
    if (!welcomeKittyBuf || !rp || !rp->BitMap || frame < 0 || frame >= KITTY_NUM_FRAMES) return;
    const UWORD *base = (const UWORD *)welcomeKittyBuf;
    const UWORD *pawBase = base + KITTY_BASE_FRAME_WORDS;
    const UWORD *pawMaskBase = pawBase + KITTY_NUM_FRAMES * WELCOME_PAW_FRAME_WORDS;
    blitPatch(rp->BitMap,
              pawBase + (ULONG)frame * WELCOME_PAW_FRAME_WORDS,
              pawMaskBase + (ULONG)frame * WELCOME_PAW_PLANE_WORDS,
              WELCOME_PAW_WORDS, WELCOME_PAW_H, startX + WELCOME_PAW_X, startY + WELCOME_PAW_Y);
}

/**
 * Draws the complete Giant 160x160 Evil Kitty base body.
 */
static void drawEvilKittyBase(struct RastPort *rp, WORD startX, WORD startY) {
    if (!evilKittyBuf || !rp || !rp->BitMap) return;
    const UWORD *base = (const UWORD *)evilKittyBuf;
    blitPatch(rp->BitMap, base, NULL, KITTY_WORDS_PER_ROW, KITTY_HEIGHT, startX, startY);
}

/**
 * Updates the animated glowing eyes and menacing claw of the Giant Evil Kitty.
 */
static void drawEvilKittyOverlay(struct RastPort *rp, WORD frame, WORD startX, WORD startY) {
    if (!evilKittyBuf || !rp || !rp->BitMap || frame < 0 || frame >= KITTY_NUM_FRAMES) return;
    const UWORD *base = (const UWORD *)evilKittyBuf;
    const UWORD *overBase = base + KITTY_BASE_FRAME_WORDS;
    const UWORD *overMaskBase = overBase + KITTY_NUM_FRAMES * EVIL_OVER_FRAME_WORDS;
    blitPatch(rp->BitMap,
              overBase + (ULONG)frame * EVIL_OVER_FRAME_WORDS,
              overMaskBase + (ULONG)frame * EVIL_OVER_PLANE_WORDS,
              EVIL_OVER_WORDS, EVIL_OVER_H, startX + EVIL_OVER_X, startY + EVIL_OVER_Y);
}

/**
 * Backward compatibility functions.
 */
static void drawWelcomeKitty(struct RastPort *rp, WORD frame, WORD startX, WORD startY) {
    if (frame == 0) {
        drawWelcomeKittyBase(rp, startX, startY);
    }
    drawWelcomeKittyPaw(rp, frame, startX, startY);
}

static void drawEvilKitty(struct RastPort *rp, WORD frame, WORD startX, WORD startY) {
    if (frame == 0) {
        drawEvilKittyBase(rp, startX, startY);
    }
    drawEvilKittyOverlay(rp, frame, startX, startY);
}

#endif /* _KITTY_IMAGES_H */
