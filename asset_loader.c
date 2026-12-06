#include <exec/exec.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include "asset_loader.h"
#include "debug.h"

#define ASSET_STREAM_BUF_SIZE 1024
#define CRLZ_FLAG_DELTA 0x01

typedef struct {
	BPTR fh;
	UBYTE buf[ASSET_STREAM_BUF_SIZE];
	LONG pos;
	LONG len;
} AssetStream;

/**
 * Fast 68000-friendly LZSS decompressor for "CRLZ" packed assets.
 * The 4-byte magic ("CRLZ") has already been read from fh.
 * Remaining header (9 bytes):
 *   [0]    flags (bit 0 = byte-delta encoded)
 *   [1..4] big-endian uncompressedSize
 *   [5..8] big-endian compressedSize
 * Reads the compressed stream in a single DOS Read() call and decompresses
 * directly in memory at ~300 KB/s on a 7 MHz 68000.
 */
static UBYTE *decompressCrlzFromHandle(BPTR fh, ULONG *outSize) {
	UBYTE meta[9];
	if (Read(fh, meta, 9) != 9) {
		return NULL;
	}
	UBYTE flags = meta[0];
	ULONG uncompressedSize = ((ULONG)meta[1] << 24) |
	                         ((ULONG)meta[2] << 16) |
	                         ((ULONG)meta[3] << 8)  |
	                         ((ULONG)meta[4]);
	ULONG compressedSize   = ((ULONG)meta[5] << 24) |
	                         ((ULONG)meta[6] << 16) |
	                         ((ULONG)meta[7] << 8)  |
	                         ((ULONG)meta[8]);
	if (uncompressedSize == 0 || compressedSize == 0) {
		return NULL;
	}

	UBYTE *dest = (UBYTE *)AllocMem(uncompressedSize, MEMF_FAST);
	if (!dest) {
		dest = (UBYTE *)AllocMem(uncompressedSize, MEMF_PUBLIC);
	}
	if (!dest) {
		dprintf("decompressCrlz: out of memory (%lu bytes)\n", uncompressedSize);
		return NULL;
	}

	UBYTE *srcBuf = (UBYTE *)AllocMem(compressedSize, MEMF_FAST);
	if (!srcBuf) {
		srcBuf = (UBYTE *)AllocMem(compressedSize, MEMF_PUBLIC);
	}
	if (!srcBuf) {
		FreeMem(dest, uncompressedSize);
		return NULL;
	}

	if ((ULONG)Read(fh, srcBuf, (LONG)compressedSize) != compressedSize) {
		FreeMem(srcBuf, compressedSize);
		FreeMem(dest, uncompressedSize);
		return NULL;
	}

	register const UBYTE *src = srcBuf;
	const UBYTE *srcEnd = srcBuf + compressedSize;
	const UBYTE *srcSafeEnd = (compressedSize > 17) ? (srcEnd - 17) : srcBuf;
	register UBYTE *dst = dest;
	UBYTE *dstEnd = dest + uncompressedSize;
	UBYTE *dstSafeEnd = (uncompressedSize > 144) ? (dstEnd - 144) : dest;

	/* Fast unchecked bulk loop (8 items <= 144 output bytes, <= 17 input bytes) */
	while (dst < dstSafeEnd && src < srcSafeEnd) {
		UBYTE f = *src++;
		if (f == 0) {
			/* 8 consecutive literals */
			*dst++ = *src++; *dst++ = *src++; *dst++ = *src++; *dst++ = *src++;
			*dst++ = *src++; *dst++ = *src++; *dst++ = *src++; *dst++ = *src++;
			continue;
		}
		for (int bit = 8; bit > 0; bit--) {
			if (f & 1) {
				UWORD tok = ((UWORD)src[0] << 8) | (UWORD)src[1];
				src += 2;
				UWORD dist = (tok >> 4) + 1;
				UWORD len  = (tok & 0x0F) + 3;
				register UBYTE *ref = dst - dist;
				do {
					*dst++ = *ref++;
				} while (--len);
			} else {
				*dst++ = *src++;
			}
			f >>= 1;
		}
	}

	/* Bounds-checked tail loop for the final bytes */
	while (dst < dstEnd && src < srcEnd) {
		UBYTE f = *src++;
		for (int bit = 8; bit > 0 && dst < dstEnd; bit--) {
			if (f & 1) {
				if (src + 2 > srcEnd) {
					FreeMem(srcBuf, compressedSize);
					FreeMem(dest, uncompressedSize);
					return NULL;
				}
				UWORD tok = ((UWORD)src[0] << 8) | (UWORD)src[1];
				src += 2;
				UWORD dist = (tok >> 4) + 1;
				UWORD len  = (tok & 0x0F) + 3;
				if ((ULONG)dist > (ULONG)(dst - dest) || dst + len > dstEnd) {
					FreeMem(srcBuf, compressedSize);
					FreeMem(dest, uncompressedSize);
					return NULL;
				}
				register UBYTE *ref = dst - dist;
				do {
					*dst++ = *ref++;
				} while (--len);
			} else {
				if (src >= srcEnd) {
					FreeMem(srcBuf, compressedSize);
					FreeMem(dest, uncompressedSize);
					return NULL;
				}
				*dst++ = *src++;
			}
			f >>= 1;
		}
	}

	FreeMem(srcBuf, compressedSize);

	if (dst != dstEnd) {
		FreeMem(dest, uncompressedSize);
		return NULL;
	}

	if (flags & CRLZ_FLAG_DELTA) {
		register UBYTE acc = 0;
		register UBYTE *p = dest;
		ULONG rem = uncompressedSize;
		while (rem--) {
			acc = (UBYTE)(acc + *p);
			*p++ = acc;
		}
	}

	if (outSize) {
		*outSize = uncompressedSize;
	}
	return dest;
}

LONG loadPackedFileIfCompressed(const char *filename, UBYTE **outBuf, ULONG *outSize) {
	if (outBuf) *outBuf = NULL;
	if (outSize) *outSize = 0;

	BPTR fh = Open((CONST_STRPTR)filename, MODE_OLDFILE);
	if (!fh) {
		return -1;
	}

	UBYTE magic[4];
	LONG got = Read(fh, magic, 4);
	if (got != 4 || magic[0] != 'C' || magic[1] != 'R' || magic[2] != 'L' || magic[3] != 'Z') {
		Close(fh);
		return 0;
	}

	ULONG sz = 0;
	UBYTE *buf = decompressCrlzFromHandle(fh, &sz);
	Close(fh);
	if (!buf) {
		return -1;
	}

	if (outBuf) *outBuf = buf;
	if (outSize) *outSize = sz;
	return 1;
}

static int streamNextByte(AssetStream *st) {
	if (st->pos >= st->len) {
		st->len = Read(st->fh, st->buf, ASSET_STREAM_BUF_SIZE);
		st->pos = 0;
		if (st->len <= 0) {
			return -1;
		}
	}
	return (int)st->buf[st->pos++];
}

UBYTE *loadCompressedAsset(const char *filename, ULONG *outSize) {
	if (outSize) {
		*outSize = 0;
	}

	BPTR fh = Open((CONST_STRPTR)filename, MODE_OLDFILE);
	if (!fh) {
		dprintf("loadCompressedAsset: failed to open %s\n", filename);
		return NULL;
	}

	UBYTE magic[4];
	if (Read(fh, magic, 4) != 4) {
		dprintf("loadCompressedAsset: short header in %s\n", filename);
		Close(fh);
		return NULL;
	}

	if (magic[0] == 'C' && magic[1] == 'R' && magic[2] == 'L' && magic[3] == 'Z') {
		UBYTE *dest = decompressCrlzFromHandle(fh, outSize);
		Close(fh);
		return dest;
	}

	UBYTE sizeHdr[4];
	if (magic[0] != 'C' || magic[1] != 'R' || magic[2] != 'A' || magic[3] != 'S' ||
	    Read(fh, sizeHdr, 4) != 4) {
		dprintf("loadCompressedAsset: invalid header in %s\n", filename);
		Close(fh);
		return NULL;
	}

	ULONG uncompressedSize = ((ULONG)sizeHdr[0] << 24) |
	                         ((ULONG)sizeHdr[1] << 16) |
	                         ((ULONG)sizeHdr[2] << 8)  |
	                         ((ULONG)sizeHdr[3]);
	if (uncompressedSize == 0) {
		Close(fh);
		return NULL;
	}

	UBYTE *dest = (UBYTE *)AllocMem(uncompressedSize, MEMF_FAST);
	if (!dest) {
		dest = (UBYTE *)AllocMem(uncompressedSize, MEMF_PUBLIC);
	}
	if (!dest) {
		dprintf("loadCompressedAsset: out of memory (%lu bytes) for %s\n", uncompressedSize, filename);
		Close(fh);
		return NULL;
	}

	AssetStream *st = (AssetStream *)AllocMem(sizeof(AssetStream), MEMF_PUBLIC | MEMF_CLEAR);
	if (!st) {
		FreeMem(dest, uncompressedSize);
		Close(fh);
		return NULL;
	}
	st->fh = fh;
	st->pos = 0;
	st->len = 0;

	ULONG written = 0;
	while (written < uncompressedSize) {
		int ctrl = streamNextByte(st);
		if (ctrl < 0) {
			break;
		}
		BYTE n = (BYTE)ctrl;
		if (n >= 0) {
			/* Literal run of (n + 1) bytes */
			ULONG count = (ULONG)n + 1;
			if (written + count > uncompressedSize) {
				count = uncompressedSize - written;
			}
			while (count--) {
				int b = streamNextByte(st);
				if (b < 0) {
					FreeMem(st, sizeof(AssetStream));
					FreeMem(dest, uncompressedSize);
					Close(fh);
					return NULL;
				}
				dest[written++] = (UBYTE)b;
			}
		} else if (n != -128) {
			/* Repeat run of (1 - n) copies of next byte */
			ULONG count = (ULONG)(1 - (LONG)n);
			int b = streamNextByte(st);
			if (b < 0) {
				FreeMem(st, sizeof(AssetStream));
				FreeMem(dest, uncompressedSize);
				Close(fh);
				return NULL;
			}
			if (written + count > uncompressedSize) {
				count = uncompressedSize - written;
			}
			UBYTE val = (UBYTE)b;
			while (count--) {
				dest[written++] = val;
			}
		}
	}

	FreeMem(st, sizeof(AssetStream));
	Close(fh);

	if (written != uncompressedSize) {
		dprintf("loadCompressedAsset: truncated stream in %s (%lu/%lu)\n",
		        filename, written, uncompressedSize);
		FreeMem(dest, uncompressedSize);
		return NULL;
	}

	if (outSize) {
		*outSize = uncompressedSize;
	}
	return dest;
}

void freeCompressedAsset(UBYTE *buf, ULONG size) {
	if (buf && size > 0) {
		FreeMem(buf, size);
	}
}

void fmtPrefixIntSuffix(char *dst, const char *prefix, LONG val, WORD minWidth, const char *suffix) {
	char digits[12];
	WORD len = 0;
	BOOL neg = FALSE;

	if (prefix) {
		while (*prefix) *dst++ = *prefix++;
	}
	if (val < 0) {
		neg = TRUE;
		val = -val;
	}
	do {
		digits[len++] = (char)('0' + (val % 10));
		val /= 10;
	} while (val > 0);
	if (neg) {
		digits[len++] = '-';
	}
	while (len < minWidth) {
		*dst++ = ' ';
		minWidth--;
	}
	while (len > 0) {
		*dst++ = digits[--len];
	}
	if (suffix) {
		while (*suffix) *dst++ = *suffix++;
	}
	*dst = '\0';
}

void fmtPrefixStr(char *dst, const char *prefix, const char *s) {
	if (prefix) {
		while (*prefix) *dst++ = *prefix++;
	}
	if (s) {
		while (*s) *dst++ = *s++;
	}
	*dst = '\0';
}
