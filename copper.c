#include "copper.h"
#include <proto/exec.h>
#include <proto/graphics.h>
#include <graphics/gfxmacros.h>
#include <hardware/custom.h>
#include "system.h"
#include "joystick.h"

#define NUMCOLORS 66

extern struct Custom custom;

__chip UWORD colors[NUMCOLORS] = { 0xce3, 0xae3, 0x8e3, 0x7e3, 0x5e3, 0x4e3, 0x3e4,
		0x3e5, 0x3e7, 0x3e8, 0x3ea, 0x3eb, 0x3ec, 0x3ee, 0x3de, 0x3ce, 0x3ae,
		0x39e, 0x37e, 0x34e, 0x33e, 0x43e, 0x63e, 0x73e, 0x83e, 0xa3e, 0xb3e,
		0xc3e, 0xe3e, 0xe3d, 0xe3b, 0xe3a, 0xe39, 0xe37, 0xe36, 0xe34, 0xe33,
		0xe53, 0xe63, 0xe83, 0xe93, 0xea3, 0xeb3, 0xec3, 0xee3, 0xde3, 0xbe3,
		0x8e3, 0x7e3, 0x4e3, 0x3e4, 0x3e5, 0x3e6, 0x3e8, 0x3e9, 0x3ea, 0x3ec,
		0x3ed, 0x3ee, 0x3de, 0x3be, 0x3ae, 0x38e, 0x37e, 0x36e, 0x34e };

void rainbow(int pen) {
	struct UCopList *ucop;
	void *dspins, *sprins, *clrins; /* intermediate Copper cache ptrs */

	UWORD bgpen = 0, ii, jj = 1;

	bgpen = pen;
	struct ViewPort *vvp = ViewPortAddress(backdrop);

	BYTE joyState1 = 0;
	BYTE joyState2 = 0;
	while (!firePressed(joyState1) && !firePressed(joyState2)) {
		ucop = AllocMem(sizeof(struct UCopList), MEMF_CHIP | MEMF_CLEAR);
		for (ii = 0; ii < NUMCOLORS; ii++) {
			CWAIT(ucop, ii * (resolutionY / NUMCOLORS), 0);
			CMOVE(ucop,custom.color[bgpen],colors[(ii+jj) % NUMCOLORS]);
		}
		CEND(ucop);
		jj++;

		dspins = vvp->DspIns;
		sprins = vvp->SprIns;
		clrins = vvp->ClrIns;

		Forbid(); /* don't let Intuition see our cleanup */

		vvp->DspIns = vvp->SprIns = vvp->ClrIns = 0; /* hide these from FVPCL() */
		FreeVPortCopLists(vvp); /* free UCopIns from previous pass */

		vvp->DspIns = dspins;
		vvp->SprIns = sprins;
		vvp->ClrIns = clrins;

		vvp->UCopIns = ucop; /* install new UCopIns */

		Permit();
		RethinkDisplay();
		joyState1 = readjoystick1();
		joyState2 = readjoystick2();
	}
	FreeVPortCopLists(vvp);
	RemakeDisplay();
}

/* ========================================================================= */
/* BIOME COPPER HORIZON GRADIENTS                                            */
/* ========================================================================= */

#define NUM_GRADIENT_BANDS 16

/* Canyon (Biome 1): Deep twilight forest canopy graduating to warm earthen canyon glow */
static const UWORD canyonGradient[NUM_GRADIENT_BANDS] = {
	0x011, 0x012, 0x022, 0x122,
	0x132, 0x232, 0x242, 0x342,
	0x341, 0x331, 0x231, 0x221,
	0x211, 0x111, 0x110, 0x010
};

/* Volcanic (Biome 2): Menacing smoky ash black building to fiery molten magma ember glow */
static const UWORD volcanicGradient[NUM_GRADIENT_BANDS] = {
	0x100, 0x200, 0x300, 0x400,
	0x510, 0x610, 0x720, 0x610,
	0x510, 0x400, 0x300, 0x200,
	0x200, 0x100, 0x100, 0x000
};

/* Mountain / Winter (Biome 3): Arctic winter midnight blue fading to misty pale frost */
static const UWORD winterGradient[NUM_GRADIENT_BANDS] = {
	0x002, 0x103, 0x114, 0x124,
	0x235, 0x245, 0x356, 0x356,
	0x245, 0x235, 0x124, 0x113,
	0x103, 0x002, 0x002, 0x001
};

/* Desert (Biome 4): Scorching desert sunset: dusk crimson-violet to warm golden dune haze */
static const UWORD desertGradient[NUM_GRADIENT_BANDS] = {
	0x211, 0x311, 0x421, 0x521,
	0x632, 0x742, 0x852, 0x742,
	0x632, 0x521, 0x421, 0x311,
	0x310, 0x210, 0x100, 0x100
};

static struct UCopList *biomeUCop = NULL;
static int currentBiome = 0;
static BOOL copperFlashSuspended = FALSE;

static void detachBiomeCopperList(void) {
	if (!vp || !biomeUCop) return;

	void *dspins = vp->DspIns;
	void *sprins = vp->SprIns;
	void *clrins = vp->ClrIns;

	Forbid();
	vp->DspIns = vp->SprIns = vp->ClrIns = 0;
	FreeVPortCopLists(vp);
	vp->DspIns = dspins;
	vp->SprIns = sprins;
	vp->ClrIns = clrins;
	vp->UCopIns = NULL;
	biomeUCop = NULL;
	Permit();

	RethinkDisplay();
}

void removeBiomeCopperGradient(void) {
	currentBiome = 0;
	copperFlashSuspended = FALSE;
	detachBiomeCopperList();
}

void suspendBiomeCopperGradient(void) {
	if (!vp || !biomeUCop || copperFlashSuspended) return;
	copperFlashSuspended = TRUE;
	detachBiomeCopperList();
}

void resumeBiomeCopperGradient(void) {
	if (!vp || !copperFlashSuspended || currentBiome == 0) return;
	int b = currentBiome;
	copperFlashSuspended = FALSE;
	setBiomeCopperGradient(b);
}

void setBiomeCopperGradient(int biome) {
	if (!vp) return;
	detachBiomeCopperList();
	currentBiome = biome;
	copperFlashSuspended = FALSE;

	const UWORD *palette;
	switch (biome) {
		case 2:  palette = volcanicGradient; break;
		case 3:  palette = winterGradient;   break;
		case 4:  palette = desertGradient;   break;
		case 1:
		default: palette = canyonGradient;   break;
	}

	biomeUCop = (struct UCopList *)AllocMem(sizeof(struct UCopList), MEMF_CHIP | MEMF_CLEAR);
	if (!biomeUCop) return;

	WORD bandHeight = resolutionY / NUM_GRADIENT_BANDS;
	if (bandHeight < 1) bandHeight = 1;

	for (WORD i = 0; i < NUM_GRADIENT_BANDS; i++) {
		WORD line = i * bandHeight;
		if (line >= resolutionY) line = resolutionY - 1;
		CWAIT(biomeUCop, line, 0);
		CMOVE(biomeUCop, custom.color[0], palette[i]);
	}
	CEND(biomeUCop);

	void *dspins = vp->DspIns;
	void *sprins = vp->SprIns;
	void *clrins = vp->ClrIns;

	Forbid();
	vp->DspIns = vp->SprIns = vp->ClrIns = 0;
	FreeVPortCopLists(vp);
	vp->DspIns = dspins;
	vp->SprIns = sprins;
	vp->ClrIns = clrins;

	vp->UCopIns = biomeUCop;
	Permit();

	RethinkDisplay();
}

/* ========================================================================= */
/* SCREEN QUAKE SUBSYSTEM                                                    */
/* ========================================================================= */

static const struct { BYTE x; BYTE y; } quakeTable[16] = {
	{ 4, 3 }, { 0, 0 }, { 3, 2 }, { 1, 0 },
	{ 3, 2 }, { 0, 1 }, { 2, 2 }, { 1, 0 },
	{ 2, 1 }, { 0, 0 }, { 1, 1 }, { 0, 0 },
	{ 1, 0 }, { 0, 0 }, { 1, 0 }, { 0, 0 }
};

static WORD quakeTimer = 0;
static WORD quakeMaxFrames = 0;
static WORD curShakeX = 0;
static WORD curShakeY = 0;

void startScreenQuake(WORD intensityFrames) {
	if (intensityFrames <= 0) return;
	if (intensityFrames > 16) intensityFrames = 16;
	quakeTimer = intensityFrames;
	quakeMaxFrames = intensityFrames;
}

void updateScreenQuake(void) {
	if (quakeTimer > 0) {
		WORD idx = (quakeMaxFrames - quakeTimer) & 15;
		curShakeX = quakeTable[idx].x;
		curShakeY = quakeTable[idx].y;
		quakeTimer--;
	} else {
		curShakeX = 0;
		curShakeY = 0;
	}
}

void stopScreenQuake(void) {
	quakeTimer = 0;
	curShakeX = 0;
	curShakeY = 0;
}

WORD getScreenShakeX(void) {
	return curShakeX;
}

WORD getScreenShakeY(void) {
	return curShakeY;
}

BOOL isScreenQuakeActive(void) {
	return (quakeTimer > 0);
}
