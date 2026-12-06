#include "ilbmr.h"
#include <exec/memory.h>
#include <clib/exec_protos.h>
#include <clib/graphics_protos.h>
#include <proto/dos.h>
#include <string.h>
#include "system.h"
#include "asset_loader.h"
#include "debug.h"

/* The mystical, archetypical IFF chunk... */
typedef struct {
	ULONG IFF_Type;   /* Chunk type. */
	LONG  IFF_Length; /* Chunk length. */
} IFF_Chunk;

ULONG makeID(const char *IDString) {
	return ((ULONG)(UBYTE)IDString[0] << 24) |
	       ((ULONG)(UBYTE)IDString[1] << 16) |
	       ((ULONG)(UBYTE)IDString[2] << 8)  |
	       ((ULONG)(UBYTE)IDString[3]);
}

LONG findChunk(const char *chunkName, BPTR fileHandle) {
	IFF_Chunk chunk;
	LONG oldPosition, formType, requestedId;

	requestedId = makeID(chunkName);
	oldPosition = Seek(fileHandle, 0, OFFSET_CURRENT);
	formType = 0;

	for (;;) {
		if (Read(fileHandle, &chunk, sizeof(chunk)) != sizeof(chunk)) {
			Seek(fileHandle, oldPosition, OFFSET_BEGINNING);
			return 0;
		}

		if (oldPosition == 0 && formType == 0 && chunk.IFF_Type == makeID("FORM")) {
			if (Read(fileHandle, &formType, sizeof(LONG)) != sizeof(LONG)) {
				Seek(fileHandle, oldPosition, OFFSET_BEGINNING);
				return 0;
			}
			if (formType == requestedId) {
				return chunk.IFF_Length;
			}
			continue;
		}

		if (chunk.IFF_Type == requestedId) {
			return chunk.IFF_Length;
		}

		Seek(fileHandle, (chunk.IFF_Length + 1) & ~1, OFFSET_CURRENT);
	}
}

LONG loadHeader(const char *fileName, BitMapHeader *BMHeader) {
	BPTR imageFile;
	LONG viewMode = 0;

	if (!(imageFile = Open((CONST_STRPTR)fileName, MODE_OLDFILE))) {
		return -1;
	}

	if (!findChunk("BMHD", imageFile)) {
		Close(imageFile);
		return -1;
	}

	if (Read(imageFile, BMHeader, sizeof(BitMapHeader)) != sizeof(BitMapHeader)) {
		Close(imageFile);
		return -1;
	}

	if (BMHeader->nPlanes < 1 || BMHeader->nPlanes > 8) {
		Close(imageFile);
		return -1;
	}

	if (BMHeader->pageHeight > 256)
		viewMode |= LACE;
	if (BMHeader->pageWidth >= 640)
		viewMode |= HIRES;
	if (BMHeader->nPlanes == 6)
		viewMode |= HAM;

	if (!findChunk("CAMG", imageFile)) {
		Close(imageFile);
		return viewMode;
	}

	Read(imageFile, &viewMode, sizeof(LONG));
	viewMode &= (~(SPRITES | VP_HIDE | GENLOCK_AUDIO | GENLOCK_VIDEO) | 0xFFFF);
	Close(imageFile);

	return viewMode;
}

LONG loadColorMap(const char *FileName, UWORD *ColourMap, LONG MaxCol, BitMapHeader *BMHeader) {
	BPTR colFile;
	UBYTE rgb[96];

	if (!(colFile = Open((CONST_STRPTR)FileName, MODE_OLDFILE))) {
		return 0;
	}

	if (!findChunk("CMAP", colFile)) {
		Close(colFile);
		return 0;
	}

	if (MaxCol < 2)
		MaxCol = 1 << BMHeader->nPlanes;
	if (MaxCol > 32)
		MaxCol = 32;

	LONG bytesToRead = MaxCol * 3;
	LONG got = Read(colFile, rgb, bytesToRead);
	Close(colFile);

	if (got < 3) {
		return 0;
	}
	LONG count = got / 3;
	for (LONG i = 0; i < count; i++) {
		UWORD R = rgb[i * 3] >> 4;
		UWORD G = rgb[i * 3 + 1] >> 4;
		UWORD B = rgb[i * 3 + 2] >> 4;
		ColourMap[i] = (R << 8) | (G << 4) | B;
	}

	return count;
}

extern USHORT initcolortable[];
static UBYTE colorRemap[256];
static BOOL useColorRemap = FALSE;

static void buildColorRemap(UWORD *colours, LONG colorCount) {
	useColorRemap = FALSE;
	for (int i = 0; i < 256; i++) {
		colorRemap[i] = (UBYTE)i;
	}
	for (int i = 1; i < colorCount && i < 32; i++) {
		UWORD c = colours[i];
		if (c == initcolortable[i]) {
			continue;
		}
		int best = i;
		LONG bestDist = 0x7fffffff;
		for (int j = 1; j < 32; j++) {
			UWORD g = initcolortable[j];
			LONG dr = (LONG)((c >> 8) & 0xF) - (LONG)((g >> 8) & 0xF);
			LONG dg = (LONG)((c >> 4) & 0xF) - (LONG)((g >> 4) & 0xF);
			LONG db = (LONG)(c & 0xF) - (LONG)(g & 0xF);
			LONG d = dr * dr + dg * dg + db * db;
			if (d < bestDist) {
				bestDist = d;
				best = j;
			}
		}
		colorRemap[i] = (UBYTE)best;
		if (best != i) {
			useColorRemap = TRUE;
			dprintf("%s: Remapping color %d (%03x) -> %d (%03x)\n", __FUNCTION__, i, c, best, initcolortable[best]);
		}
	}
}

/* Decode an IFF ILBM/PBM BODY buffer into the target bitplanes */
static UBYTE decodeBodyBuffer(UBYTE *bodyBuffer, BOOL isPBM, PLANEPTR *bitPlanes, BitMapHeader *BMHeader) {
	PLANEPTR planes[8];
	int numPlanes = BMHeader->nPlanes;
	LONG width = BMHeader->width;
	LONG height = BMHeader->height;
	LONG widthInBytes = ((width + 15) >> 4) << 1;

	if (numPlanes > 5) numPlanes = 5;
	for (int i = 0; i < 8; i++) planes[i] = (i < numPlanes) ? bitPlanes[i] : NULL;

	if (isPBM) {
		LONG chunkySize = width * height;
		UBYTE *chunkyBuf = (UBYTE *)AllocMem(chunkySize, MEMF_PUBLIC);
		if (!chunkyBuf) {
			return FALSE;
		}

		UBYTE *src = bodyBuffer;
		UBYTE *dst = chunkyBuf;
		if (BMHeader->compression == 1) {
			LONG decoded = 0;
			while (decoded < chunkySize) {
				BYTE rle = (BYTE)*src++;
				if (rle >= 0) {
					int count = rle + 1;
					for (int i = 0; i < count; i++) *dst++ = *src++;
					decoded += count;
				} else if (rle != -128) {
					int count = 1 - rle;
					UBYTE val = *src++;
					for (int i = 0; i < count; i++) *dst++ = val;
					decoded += count;
				}
			}
		} else {
			CopyMem(bodyBuffer, chunkyBuf, chunkySize);
		}

		if (useColorRemap) {
			for (LONG i = 0; i < chunkySize; i++) {
				chunkyBuf[i] = colorRemap[chunkyBuf[i]];
			}
		}

		UBYTE *cPtr = chunkyBuf;
		for (int y = 0; y < height; y++) {
			for (int x = 0; x < width; x += 8) {
				for (int p = 0; p < numPlanes; p++) {
					if (!planes[p]) continue;
					register UBYTE outByte = 0;
					for (int bit = 0; bit < 8; bit++) {
						if (cPtr[x + bit] & (1 << p)) outByte |= (0x80 >> bit);
					}
					planes[p][(y * widthInBytes) + (x >> 3)] = outByte;
				}
			}
			cPtr += width;
		}
		FreeMem(chunkyBuf, chunkySize);
	} else {
		UBYTE *src = bodyBuffer;
		int filePlanes = BMHeader->nPlanes;
		for (int y = 0; y < height; y++) {
			for (int p = 0; p < filePlanes; p++) {
				PLANEPTR dest = (p < numPlanes) ? planes[p] : NULL;
				if (BMHeader->compression == 1) {
					for (int soFar = 0; soFar < widthInBytes;) {
						BYTE rle = (BYTE)*src++;
						if (rle >= 0) {
							int count = rle + 1;
							if (dest) CopyMem(src, dest + (y * widthInBytes) + soFar, count);
							src += count; soFar += count;
						} else if (rle != -128) {
							int count = 1 - rle;
							UBYTE val = *src++;
							if (dest) memset(dest + (y * widthInBytes) + soFar, val, count);
							soFar += count;
						}
					}
				} else {
					if (dest) CopyMem(src, dest + (y * widthInBytes), widthInBytes);
					src += widthInBytes;
				}
			}
		}
	}

	return TRUE;
}

static const UBYTE *findChunkInMem(const UBYTE *data, ULONG size, const char *chunkName, LONG *outLen) {
	if (!data || size < 12) return NULL;
	ULONG requestedId = makeID(chunkName);
	ULONG pos = 0;

	/* Skip FORM header (12 bytes: 'FORM', len, formType) */
	if (((ULONG)data[0] << 24 | (ULONG)data[1] << 16 | (ULONG)data[2] << 8 | data[3]) == makeID("FORM")) {
		ULONG formType = ((ULONG)data[8] << 24) | ((ULONG)data[9] << 16) | ((ULONG)data[10] << 8) | data[11];
		if (formType == requestedId) {
			if (outLen) {
				*outLen = (LONG)(((ULONG)data[4] << 24) | ((ULONG)data[5] << 16) | ((ULONG)data[6] << 8) | data[7]);
			}
			return data + 12;
		}
		pos = 12;
	}

	while (pos + 8 <= size) {
		ULONG cType = ((ULONG)data[pos] << 24) | ((ULONG)data[pos + 1] << 16) |
		              ((ULONG)data[pos + 2] << 8) | data[pos + 3];
		LONG cLen   = (LONG)(((ULONG)data[pos + 4] << 24) | ((ULONG)data[pos + 5] << 16) |
		                     ((ULONG)data[pos + 6] << 8) | data[pos + 7]);
		pos += 8;
		if (cLen < 0 || pos + (ULONG)cLen > size) {
			return NULL;
		}
		if (cType == requestedId) {
			if (outLen) *outLen = cLen;
			return data + pos;
		}
		pos += (ULONG)((cLen + 1) & ~1);
	}
	return NULL;
}

/* Optimized LoadRaster for MC68000 */
UBYTE loadRaster(const char *fileName, PLANEPTR *bitPlanes, BitMapHeader *BMHeader) {
	BPTR picFile;
	UBYTE *bodyBuffer = NULL;
	LONG bodySize;

	if (BMHeader->compression > 1 || !bitPlanes) return FALSE;
	if (!(picFile = Open((CONST_STRPTR)fileName, MODE_OLDFILE))) return FALSE;

	BOOL isPBM = findChunk("PBM ", picFile) ? TRUE : FALSE;
	if (!(bodySize = findChunk("BODY", picFile))) {
		Close(picFile);
		return FALSE;
	}

	if (!(bodyBuffer = (UBYTE *)AllocMem(bodySize, MEMF_PUBLIC))) {
		Close(picFile);
		return FALSE;
	}
	Read(picFile, bodyBuffer, bodySize);
	Close(picFile);

	UBYTE ok = decodeBodyBuffer(bodyBuffer, isPBM, bitPlanes, BMHeader);
	FreeMem(bodyBuffer, bodySize);
	return ok;
}

/**
 * Loads an IFF ILBM/PBM image (either raw or CRLZ-packed) directly into
 * caller-allocated bitplanes in a single pass.
 */
UBYTE loadImageIntoPlanes(const char *fileName, PLANEPTR *bitPlanes, BitMapHeader *outHeader) {
	if (!fileName || !bitPlanes || !outHeader) return FALSE;

	UBYTE *packedBuf = NULL;
	ULONG packedSize = 0;
	LONG packedStatus = loadPackedFileIfCompressed(fileName, &packedBuf, &packedSize);
	if (packedStatus < 0) {
		return FALSE;
	}
	if (packedStatus > 0) {
		LONG bmhdLen = 0;
		const UBYTE *bmhdPtr = findChunkInMem(packedBuf, packedSize, "BMHD", &bmhdLen);
		if (!bmhdPtr || bmhdLen < (LONG)sizeof(BitMapHeader)) {
			freeCompressedAsset(packedBuf, packedSize);
			return FALSE;
		}
		CopyMem((APTR)bmhdPtr, outHeader, sizeof(BitMapHeader));
		if (outHeader->width == 0 || outHeader->height == 0 ||
		    outHeader->nPlanes < 1 || outHeader->nPlanes > 8 || outHeader->compression > 1) {
			freeCompressedAsset(packedBuf, packedSize);
			return FALSE;
		}
		BOOL isPBM = (findChunkInMem(packedBuf, packedSize, "PBM ", NULL) != NULL);
		LONG bodyLen = 0;
		const UBYTE *bodyPtr = findChunkInMem(packedBuf, packedSize, "BODY", &bodyLen);
		UBYTE ok = FALSE;
		if (bodyPtr && bodyLen > 0) {
			ok = decodeBodyBuffer((UBYTE *)bodyPtr, isPBM, bitPlanes, outHeader);
		}
		freeCompressedAsset(packedBuf, packedSize);
		return ok;
	}

	if (loadHeader(fileName, outHeader) == -1 || outHeader->width == 0 || outHeader->height == 0) {
		return FALSE;
	}
	return loadRaster(fileName, bitPlanes, outHeader);
}

BitMapHeader loadImageWithPalette(const char *fileName, struct BitMap *bitMap, UWORD *outColors, WORD maxColors) {
	dprintf("%s: Loading image '%s'...\n", __FUNCTION__, fileName);
	initBitMap(bitMap);

	BitMapHeader infoHeader;
	infoHeader.width = 0;
	infoHeader.height = 0;
	infoHeader.nPlanes = 0;

	UBYTE *packedBuf = NULL;
	ULONG packedSize = 0;
	LONG packedStatus = loadPackedFileIfCompressed(fileName, &packedBuf, &packedSize);
	if (packedStatus < 0) {
		return infoHeader;
	}
	if (packedStatus > 0) {
		LONG bmhdLen = 0;
		const UBYTE *bmhdPtr = findChunkInMem(packedBuf, packedSize, "BMHD", &bmhdLen);
		if (!bmhdPtr || bmhdLen < (LONG)sizeof(BitMapHeader)) {
			freeCompressedAsset(packedBuf, packedSize);
			return infoHeader;
		}
		CopyMem((APTR)bmhdPtr, &infoHeader, sizeof(BitMapHeader));
		if (infoHeader.nPlanes < 1 || infoHeader.nPlanes > 8 || infoHeader.compression > 1) {
			infoHeader.width = 0;
			infoHeader.height = 0;
			infoHeader.nPlanes = 0;
			freeCompressedAsset(packedBuf, packedSize);
			return infoHeader;
		}

		UWORD Colours[32];
		for (int i = 0; i < 32; i++) Colours[i] = 0;
		LONG cmapLen = 0;
		const UBYTE *cmapPtr = findChunkInMem(packedBuf, packedSize, "CMAP", &cmapLen);
		if (!cmapPtr || cmapLen < 3) {
			infoHeader.width = 0;
			infoHeader.height = 0;
			infoHeader.nPlanes = 0;
			freeCompressedAsset(packedBuf, packedSize);
			return infoHeader;
		}
		LONG colorCount = cmapLen / 3;
		if (colorCount > 32) colorCount = 32;
		for (LONG i = 0; i < colorCount; i++) {
			UWORD R = cmapPtr[i * 3] >> 4;
			UWORD G = cmapPtr[i * 3 + 1] >> 4;
			UWORD B = cmapPtr[i * 3 + 2] >> 4;
			Colours[i] = (R << 8) | (G << 4) | B;
		}

		if (outColors) {
			useColorRemap = FALSE;
			WORD copyCount = (maxColors < 32) ? maxColors : 32;
			for (WORD i = 0; i < copyCount; i++) {
				outColors[i] = Colours[i];
			}
		} else {
			buildColorRemap(Colours, colorCount);
		}

		UBYTE usingPlanes = infoHeader.nPlanes;
		if (usingPlanes > 5) usingPlanes = 5;
		InitBitMap(bitMap, usingPlanes, infoHeader.width, infoHeader.height);
		initBitMap(bitMap);
		for (int i = 0; i < usingPlanes; i++) {
			if (!(bitMap->Planes[i] = (PLANEPTR)AllocRaster(infoHeader.width, infoHeader.height))) {
				infoHeader.width = 0;
				infoHeader.height = 0;
				infoHeader.nPlanes = 0;
				freeBitMap(bitMap);
				freeCompressedAsset(packedBuf, packedSize);
				return infoHeader;
			}
		}

		BOOL isPBM = (findChunkInMem(packedBuf, packedSize, "PBM ", NULL) != NULL);
		LONG bodyLen = 0;
		const UBYTE *bodyPtr = findChunkInMem(packedBuf, packedSize, "BODY", &bodyLen);
		if (!bodyPtr || bodyLen <= 0 || !decodeBodyBuffer((UBYTE *)bodyPtr, isPBM, bitMap->Planes, &infoHeader)) {
			infoHeader.width = 0;
			infoHeader.height = 0;
			infoHeader.nPlanes = 0;
			freeBitMap(bitMap);
			freeCompressedAsset(packedBuf, packedSize);
			return infoHeader;
		}

		freeCompressedAsset(packedBuf, packedSize);
		return infoHeader;
	}

	if (loadHeader(fileName, &infoHeader) == -1) {
		infoHeader.width = 0;
		infoHeader.height = 0;
		infoHeader.nPlanes = 0;
		return infoHeader;
	}

	UWORD Colours[32];
	for (int i = 0; i < 32; i++) Colours[i] = 0;
	WORD colorCount = (WORD)loadColorMap(fileName, Colours, 32, &infoHeader);
	if (!colorCount) {
		infoHeader.width = 0;
		infoHeader.height = 0;
		infoHeader.nPlanes = 0;
		return infoHeader;
	}

	if (outColors) {
		useColorRemap = FALSE;
		WORD copyCount = (maxColors < 32) ? maxColors : 32;
		for (WORD i = 0; i < copyCount; i++) {
			outColors[i] = Colours[i];
		}
	} else {
		buildColorRemap(Colours, colorCount);
	}

	UBYTE usingPlanes = infoHeader.nPlanes;
	if (usingPlanes > 5) {
		usingPlanes = 5;
	}
	InitBitMap(bitMap, usingPlanes, infoHeader.width, infoHeader.height);
	initBitMap(bitMap);
	for (int i = 0; i < usingPlanes; i++) {
		if (!(bitMap->Planes[i] = (PLANEPTR)AllocRaster(infoHeader.width, infoHeader.height))) {
			infoHeader.width = 0;
			infoHeader.height = 0;
			infoHeader.nPlanes = 0;
			freeBitMap(bitMap);
			return infoHeader;
		}
	}

	if (!loadRaster(fileName, bitMap->Planes, &infoHeader)) {
		infoHeader.width = 0;
		infoHeader.height = 0;
		infoHeader.nPlanes = 0;
		freeBitMap(bitMap);
		return infoHeader;
	}
	return infoHeader;
}

BitMapHeader loadImage(const char *fileName, struct BitMap *bitMap) {
	return loadImageWithPalette(fileName, bitMap, NULL, 0);
}
