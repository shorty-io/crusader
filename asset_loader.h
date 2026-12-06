#ifndef _ASSET_LOADER_H
#define _ASSET_LOADER_H

#include <exec/types.h>

/**
 * Loads a ByteRun1-compressed ("CRAS") or LZSS-packed ("CRLZ") binary asset
 * from disk into Fast RAM (falling back to Public RAM). Returns NULL on failure.
 */
UBYTE *loadCompressedAsset(const char *filename, ULONG *outSize);

/**
 * Checks if a file begins with the "CRLZ" LZSS-packed header. If so,
 * decompresses it into Fast RAM (falling back to Public RAM) and returns 1.
 * Returns 0 (with *outBuf = NULL) if the file exists but is NOT CRLZ-packed.
 * Returns -1 if the file cannot be opened or decompression fails.
 */
LONG loadPackedFileIfCompressed(const char *filename, UBYTE **outBuf, ULONG *outSize);

/**
 * Frees a buffer previously returned by loadCompressedAsset() or
 * loadPackedFileIfCompressed().
 */
void freeCompressedAsset(UBYTE *buf, ULONG size);

/**
 * Loads core startup graphics (assets/core_gfx.dat) into Fast/Public RAM.
 */
BOOL loadCoreAssets(void);

/**
 * Frees core startup graphics buffer at program exit.
 */
void unloadCoreAssets(void);

/**
 * Lightweight zero-stdio string formatters (avoids linking libnix vfprintf).
 */
void fmtPrefixIntSuffix(char *dst, const char *prefix, LONG val, WORD minWidth, const char *suffix);
void fmtPrefixStr(char *dst, const char *prefix, const char *s);

#endif /* _ASSET_LOADER_H */
