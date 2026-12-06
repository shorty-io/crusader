#include "scores.h"
#include "asset_loader.h"

#include <stdio.h>
#include <string.h>
#include <exec/types.h>
#include <proto/dos.h>
#include <proto/graphics.h>
#include "system.h"
#include "gothic_font.h"
#include "helmet_images.h"
#include "castle.h"

char score[20];

#define SCORES_MAGIC_0   0xCA
#define SCORES_MAGIC_1   0x54
#define SCORES_MAGIC_2   0x8D
#define SCORES_MAGIC_3   0x3F
#define SCORES_VERSION   0x01
#define SCORES_FILE_SIZE 30

static const UBYTE secretKey[16] = {
	0x9B, 0x27, 0x6E, 0xC3, 0x51, 0x8A, 0xF4, 0x0D,
	0x72, 0x3E, 0xA9, 0x15, 0xD8, 0x46, 0x2C, 0xB7
};

static const char defaultScores[20] = {
	'R', 'A', 'T', 4,
	'C', 'A', 'M', 3,
	'S', 'I', 'R', 3,
	'C', 'A', 'T', 2,
	'W', 'I', 'N', 1
};

static inline UBYTE rotl8(UBYTE val, int shift) {
	return (UBYTE)(((UBYTE)(val << shift)) | (val >> (8 - shift)));
}

static inline UBYTE rotr8(UBYTE val, int shift) {
	return (UBYTE)((val >> shift) | ((UBYTE)(val << (8 - shift))));
}

static void resetDefaultScores(void) {
	for (int i = 0; i < 20; i++) {
		score[i] = defaultScores[i];
	}
}

static BOOL validateScorePlausibility(const char *data) {
	int prevStage = 255;
	for (int i = 0; i < 5; i++) {
		char c0 = data[i * 4 + 0];
		char c1 = data[i * 4 + 1];
		char c2 = data[i * 4 + 2];
		int stage = (UBYTE)data[i * 4 + 3];

		/* Printable ASCII characters for initials */
		if (c0 < 32 || c0 > 126 || c1 < 32 || c1 > 126 || c2 < 32 || c2 > 126) {
			return FALSE;
		}
		/* Valid stage number and non-increasing order */
		if (stage < 0 || stage > 99 || stage > prevStage) {
			return FALSE;
		}
		prevStage = stage;
	}
	return TRUE;
}

static ULONG computeScoreHash(const char *data, UBYTE seed) {
	ULONG hash = 0x811C9DC5U ^ (ULONG)seed;
	for (int i = 0; i < 20; i++) {
		hash ^= (UBYTE)data[i];
		hash *= 16777619U;
		hash = (hash << 5) | (hash >> 27);
		hash += ((UBYTE)data[i] + (UBYTE)i) * 0x5BD1E995U;
	}
	return hash;
}

/**
 * Load the high scores from disk.
 * De-obfuscates the binary payload, verifies the tamper-detection checksum,
 * and automatically migrates any legacy 20-byte plaintext scores file.
 */
void loadScores() {
	BPTR file = Open("Scores", MODE_OLDFILE);
	if (file) {
		UBYTE buffer[36];
		LONG bytesRead = Read(file, buffer, sizeof(buffer));
		Close(file);

		/* 1. New obfuscated format */
		if (bytesRead == SCORES_FILE_SIZE &&
		    buffer[0] == SCORES_MAGIC_0 &&
		    buffer[1] == SCORES_MAGIC_1 &&
		    buffer[2] == SCORES_MAGIC_2 &&
		    buffer[3] == SCORES_MAGIC_3 &&
		    buffer[4] == SCORES_VERSION) {

			UBYTE seed = buffer[5];
			char tempScore[20];

			for (int i = 0; i < 20; i++) {
				UBYTE enc = buffer[6 + i];
				enc = enc ^ (UBYTE)(seed + (i * 0x1F));
				enc = rotr8(enc, 3);
				UBYTE k = secretKey[(i + seed) & 15] ^ (UBYTE)((i * 0x6D) + seed);
				tempScore[i] = (char)(enc ^ k);
			}

			ULONG expectedHash = computeScoreHash(tempScore, seed);
			UBYTE mask = seed ^ 0x5A;
			ULONG storedHash = (((ULONG)(buffer[26] ^ mask)) << 24) |
			                   (((ULONG)(buffer[27] ^ mask)) << 16) |
			                   (((ULONG)(buffer[28] ^ mask)) << 8)  |
			                   ((ULONG)(buffer[29] ^ mask));

			if (storedHash == expectedHash && validateScorePlausibility(tempScore)) {
				for (int i = 0; i < 20; i++) {
					score[i] = tempScore[i];
				}
				return;
			}
			/* Tampered or corrupted file! Fall through to reset to defaults. */
		} else if (bytesRead == 20) {
			/* 2. Legacy 20-byte plaintext format */
			char tempScore[20];
			for (int i = 0; i < 20; i++) {
				tempScore[i] = (char)buffer[i];
			}
			if (validateScorePlausibility(tempScore)) {
				for (int i = 0; i < 20; i++) {
					score[i] = tempScore[i];
				}
				writeScores(); /* Upgrade to obfuscated format immediately */
				return;
			}
		}
	}

	/* File missing, tampered, or invalid: restore defaults and save */
	resetDefaultScores();
	writeScores();
}

/**
 * Write the high scores to disk using dynamic seeded obfuscation and tamper-check.
 */
void writeScores() {
	UBYTE buffer[SCORES_FILE_SIZE];
	UBYTE seed = (UBYTE)rnd(255);
	if (seed == 0) seed = 0x5A;

	buffer[0] = SCORES_MAGIC_0;
	buffer[1] = SCORES_MAGIC_1;
	buffer[2] = SCORES_MAGIC_2;
	buffer[3] = SCORES_MAGIC_3;
	buffer[4] = SCORES_VERSION;
	buffer[5] = seed;

	for (int i = 0; i < 20; i++) {
		UBYTE k = secretKey[(i + seed) & 15] ^ (UBYTE)((i * 0x6D) + seed);
		UBYTE enc = (UBYTE)score[i] ^ k;
		enc = rotl8(enc, 3);
		enc = enc ^ (UBYTE)(seed + (i * 0x1F));
		buffer[6 + i] = enc;
	}

	ULONG hash = computeScoreHash(score, seed);
	UBYTE mask = seed ^ 0x5A;
	buffer[26] = (UBYTE)((hash >> 24) ^ mask);
	buffer[27] = (UBYTE)((hash >> 16) ^ mask);
	buffer[28] = (UBYTE)((hash >> 8)  ^ mask);
	buffer[29] = (UBYTE)(hash         ^ mask);

	BPTR file = Open("Scores", MODE_NEWFILE);
	if (file) {
		Write(file, buffer, SCORES_FILE_SIZE);
		Close(file);
	}
}

/**
 * Shift scores down to make room for a new entry at 'entry'.
 */
void sortScore(short entry) {
	for (int i = 3; i >= (0 + entry); i--) {
		for (int k = 0; k < 4; k++) {
			score[(i + 1) * 4 + k] = score[i * 4 + k];
		}
	}
}

static void drawGothicCentered(struct RastPort *rp, WORD y, const char *str, UBYTE fgPen, UBYTE bgPen) {
	if (!rp || !str) return;
	WORD len = strlen(str);
	WORD textWidth = len * GOTHIC_FONT_WIDTH;
	WORD startX = (resolutionX - textWidth) / 2;
	drawGothicLine(rp, startX, y, str, fgPen, bgPen);
}

/**
 * Draw double Gothic medieval frame with corner cross pips.
 */
static void drawScoresGothicFrame(struct RastPort *rp) {
	if (!rp) return;
	WORD w = resolutionX;
	WORD h = resolutionY;

	/* Outer border in Bright Gold (pen 18) */
	SetAPen(rp, 18);
	Move(rp, 4, 3);
	Draw(rp, w - 5, 3);
	Draw(rp, w - 5, h - 4);
	Draw(rp, 4, h - 4);
	Draw(rp, 4, 3);

	/* Inner border in Stone Slate (pen 1) */
	SetAPen(rp, 1);
	Move(rp, 6, 5);
	Draw(rp, w - 7, 5);
	Draw(rp, w - 7, h - 6);
	Draw(rp, 6, h - 6);
	Draw(rp, 6, 5);

	/* Corner cross pips in Ivory Bone (pen 17) */
	SetAPen(rp, 17);
	/* Top-Left */
	WritePixel(rp, 5, 4); WritePixel(rp, 5, 3); WritePixel(rp, 5, 5);
	WritePixel(rp, 4, 4); WritePixel(rp, 6, 4);
	/* Top-Right */
	WritePixel(rp, w - 6, 4); WritePixel(rp, w - 6, 3); WritePixel(rp, w - 6, 5);
	WritePixel(rp, w - 7, 4); WritePixel(rp, w - 5, 4);
	/* Bottom-Left */
	WritePixel(rp, 5, h - 5); WritePixel(rp, 5, h - 6); WritePixel(rp, 5, h - 4);
	WritePixel(rp, 4, h - 5); WritePixel(rp, 6, h - 5);
	/* Bottom-Right */
	WritePixel(rp, w - 6, h - 5); WritePixel(rp, w - 6, h - 6); WritePixel(rp, w - 6, h - 4);
	WritePixel(rp, w - 7, h - 5); WritePixel(rp, w - 5, h - 5);

	/* Corner center in Amber Gold (pen 19) */
	SetAPen(rp, 19);
	WritePixel(rp, 5, 4);
	WritePixel(rp, w - 6, 4);
	WritePixel(rp, 5, h - 5);
	WritePixel(rp, w - 6, h - 5);
}

/**
 * Display the medieval Chronicles of Valor highscore table.
 */
void showScores() {
	struct RastPort *rp = &screen->RastPort;
	WORD w = resolutionX;
	BOOL isTall = (resolutionY > 200);

	/* 1. Clear screen and draw medieval Gothic frame */
	clearRP(rp);
	drawScoresGothicFrame(rp);

	/* 2. Title & Subtitle */
	WORD yTitle = isTall ? 14 : 10;
	WORD ySub   = isTall ? 28 : 22;
	drawGothicCentered(rp, yTitle, "+ +   CHRONICLES  OF  VALOR   + +", 18, 0);
	drawGothicCentered(rp, ySub,   "H O N O R   T O   T H E   F A L L E N", 19, 0);

	/* 3. Crusader Great Helm crest (if tall screen mode) */
	WORD yDivider;
	if (isTall) {
		drawHelmetToRastPort(rp, helmetImage0, (w - HELMET_WIDTH) / 2, 42);
		yDivider = 68;
	} else {
		yDivider = 34;
	}

	/* Decorative horizontal separator with center diamond */
	SetAPen(rp, 1);
	Move(rp, 24, yDivider);
	Draw(rp, w - 25, yDivider);
	SetAPen(rp, 19);
	WritePixel(rp, (w / 2), yDivider);
	WritePixel(rp, (w / 2) - 1, yDivider);
	WritePixel(rp, (w / 2) + 1, yDivider);

	/* 4. Column headers */
	WORD yHeaders = isTall ? 80 : 44;
	drawGothicLine(rp, 48,  yHeaders, "RANK",   19, 0);
	drawGothicLine(rp, 138, yHeaders, "KNIGHT", 19, 0);
	drawGothicLine(rp, 230, yHeaders, "STAGE",  19, 0);

	/* 5. High Score Entries */
	static const char *romanRanks[5] = { "  I.", " II.", "III.", " IV.", "  V." };
	WORD yRows  = isTall ? 98 : 58;
	WORD rowGap = isTall ? 22 : 19;

	for (int i = 0; i < 5; i++) {
		WORD y = yRows + i * rowGap;
		UBYTE rankPen = (i == 0) ? 18 : 17;
		UBYTE namePen = (i == 0) ? 18 : 17;
		UBYTE stagePen = (i == 0) ? 18 : 15;

		/* Rank column */
		drawGothicLine(rp, 48, y, romanRanks[i], rankPen, 0);

		/* Name plaque (width 54, height 16 gives generous padding around 40px text) */
		WORD plaqueX = 135;
		WORD plaqueW = 54;
		WORD plaqueH = 16;
		SetAPen(rp, 3); /* Pure Black interior */
		RectFill(rp, plaqueX + 1, y - 4, plaqueX + plaqueW - 2, y + plaqueH - 5);
		SetAPen(rp, (i == 0) ? 19 : 1); /* Amber Gold or Slate border */
		Move(rp, plaqueX + 2, y - 4);
		Draw(rp, plaqueX + plaqueW - 3, y - 4);
		Draw(rp, plaqueX + plaqueW - 1, y - 2);
		Draw(rp, plaqueX + plaqueW - 1, y + plaqueH - 5);
		Draw(rp, plaqueX + plaqueW - 3, y + plaqueH - 3);
		Draw(rp, plaqueX + 2, y + plaqueH - 3);
		Draw(rp, plaqueX, y + plaqueH - 5);
		Draw(rp, plaqueX, y - 2);
		Draw(rp, plaqueX + 2, y - 4);

		/* Corner rivet studs */
		SetAPen(rp, (i == 0) ? 17 : 2);
		WritePixel(rp, plaqueX + 2, y - 4);
		WritePixel(rp, plaqueX + plaqueW - 3, y - 4);
		WritePixel(rp, plaqueX + 2, y + plaqueH - 3);
		WritePixel(rp, plaqueX + plaqueW - 3, y + plaqueH - 3);

		char initialsStr[8];
		initialsStr[0] = score[i * 4 + 0];
		initialsStr[1] = ' ';
		initialsStr[2] = score[i * 4 + 1];
		initialsStr[3] = ' ';
		initialsStr[4] = score[i * 4 + 2];
		initialsStr[5] = '\0';
		WORD textX = plaqueX + (plaqueW - 40) / 2; /* Centered with 7px margin on both sides */
		drawGothicLine(rp, textX, y, initialsStr, namePen, 3);

		/* Stage column */
		char stageBuf[16];
		fmtPrefixIntSuffix(stageBuf, "STAGE  ", (LONG)score[i * 4 + 3], 2, NULL);
		drawGothicLine(rp, 218, y, stageBuf, stagePen, 0);
	}

	/* 6. Footer prompt */
	WORD yPrompt = isTall ? 222 : 174;
	drawGothicCentered(rp, yPrompt, "PRESS  FIRE  TO  CONTINUE", 19, 0);
}

void showIntAsScore(short px, short py, short intValue) {
	/* Retained for backward header compatibility */
}
