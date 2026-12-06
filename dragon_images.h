/*
 * Crusader - On-demand Dragon & Animated Fire Stream renderer
 * Stores 5 directions (0..4) without masks in assets/dragon.dat (87 KB RAM, ~44 KB disk);
 * directions 5..7 are horizontally mirrored on the fly and masks are computed via OR of 5 planes.
 */

#ifndef _DRAGON_IMAGES_H
#define _DRAGON_IMAGES_H

#include <exec/types.h>
#include <exec/memory.h>
#include <proto/exec.h>
#include <graphics/rastport.h>
#include <graphics/gfxmacros.h>
#include <hardware/custom.h>
#include "tiles.h"
#include "asset_loader.h"

#define DRAGON_WIDTH 64
#define DRAGON_HEIGHT 64
#define DRAGON_DEPTH 5
#define DRAGON_WORDS_PER_ROW 4
#define DRAGON_PLANE_WORDS (DRAGON_WORDS_PER_ROW * DRAGON_HEIGHT) /* 256 words */
#define DRAGON_FRAME_WORDS (DRAGON_PLANE_WORDS * DRAGON_DEPTH)    /* 1280 words */
#define DRAGON_NUM_DIRECTIONS 8
#define DRAGON_STORED_DIRECTIONS 5
#define DRAGON_NUM_FLAP_FRAMES 4

#define DRAGON_FLAME_WIDTH 48
#define DRAGON_FLAME_HEIGHT 48
#define DRAGON_FLAME_WORDS_PER_ROW 3
#define DRAGON_FLAME_PLANE_WORDS (DRAGON_FLAME_WORDS_PER_ROW * DRAGON_FLAME_HEIGHT) /* 144 words */
#define DRAGON_FLAME_FRAME_WORDS (DRAGON_FLAME_PLANE_WORDS * DRAGON_DEPTH)          /* 720 words */
#define DRAGON_NUM_FLAME_FRAMES 5

#define DRAGON_FLAP_IMAGES_WORDS  (DRAGON_STORED_DIRECTIONS * DRAGON_NUM_FLAP_FRAMES * DRAGON_FRAME_WORDS)
#define DRAGON_FLAME_IMAGES_WORDS (DRAGON_STORED_DIRECTIONS * DRAGON_NUM_FLAME_FRAMES * DRAGON_FLAME_FRAME_WORDS)
#define DRAGON_ASSET_BYTES        ((DRAGON_FLAP_IMAGES_WORDS + DRAGON_FLAME_IMAGES_WORDS) * sizeof(UWORD))

/* Anchor offset from dragon top-left (64x64) to flame plume top-left (48x48) per direction */
static const WORD dragonFlameOffsetX[DRAGON_NUM_DIRECTIONS] = { 8, 38, 50, 38, 8, -22, -34, -22 };
static const WORD dragonFlameOffsetY[DRAGON_NUM_DIRECTIONS] = { -34, -22, 8, 38, 50, 38, 8, -22 };

static const UBYTE dragonRev4[16] = {
    0x0, 0x8, 0x4, 0xC, 0x2, 0xA, 0x6, 0xE,
    0x1, 0x9, 0x5, 0xD, 0x3, 0xB, 0x7, 0xF
};

static UBYTE *dragonAssetBuf = NULL;
static ULONG  dragonAssetSize = 0;

static BOOL loadDragonAssets(void) {
    if (dragonAssetBuf) return TRUE;
    dragonAssetBuf = loadCompressedAsset("assets/dragon.dat", &dragonAssetSize);
    if (!dragonAssetBuf || dragonAssetSize < DRAGON_ASSET_BYTES) {
        freeCompressedAsset(dragonAssetBuf, dragonAssetSize);
        dragonAssetBuf = NULL;
        dragonAssetSize = 0;
        return FALSE;
    }
    return TRUE;
}

static void unloadDragonAssets(void) {
    if (dragonAssetBuf) {
        freeCompressedAsset(dragonAssetBuf, dragonAssetSize);
        dragonAssetBuf = NULL;
        dragonAssetSize = 0;
    }
}

/**
 * Keeps the 87 KB dragon asset cached in Fast/Slow RAM across rounds whenever
 * >= 100 KB of Fast/Slow RAM remains free, avoiding floppy reloads & decompression
 * on every new level.
 */
static void unloadDragonAssetsIfLowMem(void) {
    if (dragonAssetBuf && AvailMem(MEMF_FAST | MEMF_LARGEST) < 100000UL) {
        unloadDragonAssets();
    }
}

static inline UWORD dragonReverseWord(UWORD v) {
    UBYTE hi = (UBYTE)(v >> 8);
    UBYTE lo = (UBYTE)v;
    UBYTE rLo = (UBYTE)((dragonRev4[hi & 0x0F] << 4) | dragonRev4[hi >> 4]);
    UBYTE rHi = (UBYTE)((dragonRev4[lo & 0x0F] << 4) | dragonRev4[lo >> 4]);
    return (UWORD)(((UWORD)rHi << 8) | rLo);
}

/**
 * Internal fast masked cookie-cut blitter supporting both 64x64 dragon and 48x48 flame sprites.
 * Computes the transparency mask on the fly (OR of all 5 bitplanes) and optionally mirrors X.
 */
static void blitPlanarSprite(struct RastPort *rp, const UWORD *planarData,
                             WORD widthWords, WORD height, WORD startX, WORD startY, BOOL mirrorX) {
    if (!rp || !rp->BitMap || !planarData) return;
    struct BitMap *bm = rp->BitMap;
    WORD bytesPerRow = bm->BytesPerRow;
    WORD startByte = startX >> 3;
    WORD shift = startX & 7;
    WORD planeWords = widthWords * height;
    WORD numBytes = widthWords * 2;
    WORD maxDepth = (bm->Depth < DRAGON_DEPTH) ? bm->Depth : DRAGON_DEPTH;
    BOOL fullyInside = (startByte >= 0 && (startByte + numBytes + (shift ? 1 : 0)) <= bytesPerRow);
    WORD rshift = 8 - shift;
    WORD hiShift = 8 + shift;

    WaitBlit();
    for (WORD y = 0; y < height; y++) {
        WORD rowY = startY + y;
        if (rowY < 0 || rowY >= bm->Rows) continue;

        /* Compute 1-row mask by OR-ing all 5 bitplanes (and mirror if requested) */
        UWORD rowMask[4];
        UWORD anyMask = 0;
        WORD rowOff = y * widthWords;
        for (WORD w = 0; w < widthWords; w++) {
            WORD sw = mirrorX ? (widthWords - 1 - w) : w;
            UWORD m = planarData[rowOff + sw]
                    | planarData[planeWords + rowOff + sw]
                    | planarData[2 * planeWords + rowOff + sw]
                    | planarData[3 * planeWords + rowOff + sw]
                    | planarData[4 * planeWords + rowOff + sw];
            if (mirrorX && m) m = dragonReverseWord(m);
            rowMask[w] = m;
            anyMask |= m;
        }
        if (!anyMask) continue;

        LONG rowOffset = (LONG)rowY * bytesPerRow + startByte;

        for (WORD p = 0; p < maxDepth; p++) {
            PLANEPTR plane = bm->Planes[p];
            if (!plane) continue;

            const UWORD *src = planarData + (p * planeWords) + rowOff;
            UBYTE *dest = plane + rowOffset;

            if (shift == 0) {
                if (fullyInside && ((startByte & 1) == 0)) {
                    UWORD *destW = (UWORD *)dest;
                    for (WORD w = 0; w < widthWords; w++) {
                        UWORD m = rowMask[w];
                        if (!m) continue;
                        UWORD d = mirrorX ? dragonReverseWord(src[widthWords - 1 - w]) : src[w];
                        destW[w] = (destW[w] & ~m) | d;
                    }
                } else {
                    for (WORD w = 0; w < widthWords; w++) {
                        UWORD m = rowMask[w];
                        if (!m) continue;
                        UWORD d = mirrorX ? dragonReverseWord(src[widthWords - 1 - w]) : src[w];
                        WORD byteIdx = w << 1;
                        if (fullyInside || (startByte + byteIdx >= 0 && startByte + byteIdx < bytesPerRow)) {
                            dest[byteIdx] = (dest[byteIdx] & ~(UBYTE)(m >> 8)) | (UBYTE)(d >> 8);
                        }
                        if (fullyInside || (startByte + byteIdx + 1 >= 0 && startByte + byteIdx + 1 < bytesPerRow)) {
                            dest[byteIdx + 1] = (dest[byteIdx + 1] & ~(UBYTE)m) | (UBYTE)d;
                        }
                    }
                }
            } else if (fullyInside) {
                for (WORD w = 0; w < widthWords; w++) {
                    UWORD m = rowMask[w];
                    if (!m) continue;
                    UWORD d = mirrorX ? dragonReverseWord(src[widthWords - 1 - w]) : src[w];
                    WORD bi = w << 1;
                    UBYTE m0 = (UBYTE)(m >> hiShift);
                    UBYTE m1 = (UBYTE)(m >> shift);
                    UBYTE m2 = (UBYTE)(m << rshift);
                    if (m0) dest[bi]     = (dest[bi]     & ~m0) | (UBYTE)(d >> hiShift);
                    if (m1) dest[bi + 1] = (dest[bi + 1] & ~m1) | (UBYTE)(d >> shift);
                    if (m2) dest[bi + 2] = (dest[bi + 2] & ~m2) | (UBYTE)(d << rshift);
                }
            } else {
                for (WORD w = 0; w < widthWords; w++) {
                    UWORD m = rowMask[w];
                    if (!m) continue;
                    UWORD d = mirrorX ? dragonReverseWord(src[widthWords - 1 - w]) : src[w];
                    WORD bi = w << 1;
                    UBYTE m0 = (UBYTE)(m >> hiShift);
                    UBYTE m1 = (UBYTE)(m >> shift);
                    UBYTE m2 = (UBYTE)(m << rshift);
                    if (m0 && startByte + bi >= 0 && startByte + bi < bytesPerRow) {
                        dest[bi] = (dest[bi] & ~m0) | (UBYTE)(d >> hiShift);
                    }
                    if (m1 && startByte + bi + 1 >= 0 && startByte + bi + 1 < bytesPerRow) {
                        dest[bi + 1] = (dest[bi + 1] & ~m1) | (UBYTE)(d >> shift);
                    }
                    if (m2 && startByte + bi + 2 >= 0 && startByte + bi + 2 < bytesPerRow) {
                        dest[bi + 2] = (dest[bi + 2] & ~m2) | (UBYTE)(d << rshift);
                    }
                }
            }
        }
    }
}

/**
 * Draws the dragon with 4-frame full-arc wing-flapping animation.
 * flapPhase: 0=upstroke folded, 1=full spread, 2=power downstroke, 3=recovery
 */
static void drawDragon(struct RastPort *rp, WORD direction, WORD flapPhase, WORD startX, WORD startY) {
    if (!dragonAssetBuf || !rp || !rp->BitMap || direction < 0 || direction >= DRAGON_NUM_DIRECTIONS) return;
    WORD phase = flapPhase & (DRAGON_NUM_FLAP_FRAMES - 1);
    BOOL mirrorX = (direction >= DRAGON_STORED_DIRECTIONS);
    WORD srcDir = mirrorX ? (DRAGON_NUM_DIRECTIONS - direction) : direction;
    const UWORD *base = (const UWORD *)dragonAssetBuf;
    ULONG idx = (ULONG)srcDir * DRAGON_NUM_FLAP_FRAMES + (ULONG)phase;
    const UWORD *img = base + idx * DRAGON_FRAME_WORDS;
    blitPlanarSprite(rp, img, DRAGON_WORDS_PER_ROW, DRAGON_HEIGHT, startX, startY, mirrorX);
}

/**
 * Draws one stage of the directional 48x48 fire-breath plume anchored to the dragon's snout.
 * flameStage: 0=charge, 1=ignite, 2=roar A, 3=roar B, 4=embers
 */
static void drawDragonFlamePlume(struct RastPort *rp, WORD direction, WORD flameStage,
                                 WORD dragonX, WORD dragonY, WORD *outFlameX, WORD *outFlameY) {
    if (!dragonAssetBuf || !rp || !rp->BitMap || direction < 0 || direction >= DRAGON_NUM_DIRECTIONS) return;
    if (flameStage < 0 || flameStage >= DRAGON_NUM_FLAME_FRAMES) return;
    WORD fx = dragonX + dragonFlameOffsetX[direction];
    WORD fy = dragonY + dragonFlameOffsetY[direction];
    if (outFlameX) *outFlameX = fx;
    if (outFlameY) *outFlameY = fy;
    BOOL mirrorX = (direction >= DRAGON_STORED_DIRECTIONS);
    WORD srcDir = mirrorX ? (DRAGON_NUM_DIRECTIONS - direction) : direction;
    const UWORD *base = (const UWORD *)dragonAssetBuf;
    ULONG idx = (ULONG)srcDir * DRAGON_NUM_FLAME_FRAMES + (ULONG)flameStage;
    const UWORD *img = base + DRAGON_FLAP_IMAGES_WORDS + idx * DRAGON_FLAME_FRAME_WORDS;
    blitPlanarSprite(rp, img, DRAGON_FLAME_WORDS_PER_ROW, DRAGON_FLAME_HEIGHT, fx, fy, mirrorX);
}

/**
 * Cleanly restores background grass/corridor tiles under the dragon on both double buffers.
 */
static void eraseDragon(WORD startX, WORD startY) {
    if (hiddenRastPorts[0]) {
        restoreTilesArea(startX, startY, DRAGON_WIDTH, DRAGON_HEIGHT, hiddenRastPorts[0]);
    }
    if (hiddenRastPorts[1]) {
        restoreTilesArea(startX, startY, DRAGON_WIDTH, DRAGON_HEIGHT, hiddenRastPorts[1]);
    }
}

/**
 * Cleanly restores background tiles under the 48x48 fire-breath plume on both double buffers.
 */
static void eraseDragonFlame(WORD flameX, WORD flameY) {
    if (hiddenRastPorts[0]) {
        restoreTilesArea(flameX, flameY, DRAGON_FLAME_WIDTH, DRAGON_FLAME_HEIGHT, hiddenRastPorts[0]);
    }
    if (hiddenRastPorts[1]) {
        restoreTilesArea(flameX, flameY, DRAGON_FLAME_WIDTH, DRAGON_FLAME_HEIGHT, hiddenRastPorts[1]);
    }
}

#endif /* _DRAGON_IMAGES_H */
