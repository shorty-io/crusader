#include <stdio.h>
#include <stdlib.h>
#include <exec/exec.h>
#include <proto/exec.h>
#include <proto/alib.h>
#include <proto/dos.h>
#include "sfx.h"
#include "game.h"
#include "modplayer.h"
#include "asset_loader.h"
#include "debug.h"

extern struct Custom custom;

#define MAX_SFX 20
#define BOING 0
#define HIT 1
#define BELL 2
#define EXPLOSION 3
#define THUNDER 4
#define FASTTHROW 5
#define RICOCHET 6
SfxStructure sfx[MAX_SFX];

BOOL inGameMusic = TRUE;

BOOL initSoundFX() {

	for(int i=0;i<MAX_SFX;i++) {
		sfx[i].sfx_ptr = NULL;
	}

	/**
	 * Standard SFX loaded directly
	 */
	loadSample("assets/boing.raw", &sfx[BOING], 0, 0, 12000, 1);
	loadSample("assets/ricochet.raw", &sfx[RICOCHET], 0, 0, 12000, 1);
	loadSample("assets/hit.raw", &sfx[HIT], 0, 0, 12000, 2);
	loadSample("assets/bell.raw", &sfx[BELL], 0, 0, 12000, 3);
	/* 2:1 anti-aliased downsampling: 19620 B @ 12 kHz -> 9812 B @ 6 kHz (saves ~9.8 KB Chip RAM) */
	loadSampleDecimated("assets/explosion.raw", &sfx[EXPLOSION], 0, 0, 12000, 10, 2);
	/* 2:1 anti-aliased downsampling: 25600 B @ 8 kHz -> 12802 B @ 4 kHz (saves ~12.8 KB Chip RAM) */
	if (!loadSampleDecimated("assets/thunder.raw", &sfx[THUNDER], 0, 0, 8000, 10, 2)) {
		/* Fallback if thunder.raw is not present: deep rumble from explosion sample */
		loadSampleDecimated("assets/explosion.raw", &sfx[THUNDER], 0, 0, 6000, 10, 2);
	}
	if (sfx[THUNDER].sfx_ptr != NULL) {
		sfx[THUNDER].sfx_vol = 64; /* Maximum volume for thunder crash */
	}
	/* Fiery catapult-snap + flame-jet whoosh for double-speed throws (prio 1 so HIT/BOING/EXPLOSION always cut in) */
	if (loadSample("assets/fastthrow.raw", &sfx[FASTTHROW], 0, 0, 10000, 1)) {
		sfx[FASTTHROW].sfx_vol = 54;
	}
	return TRUE;
}

BOOL loadSampleDecimated(STRPTR filename, SfxStructure* sn, long offset, long length, long hertz, short prio, int decimateFactor) {

	sn->sfx_ptr = NULL;

	UBYTE *packedBuf = NULL;
	ULONG packedSize = 0;
	LONG packedStatus = loadPackedFileIfCompressed((const char *)filename, &packedBuf, &packedSize);
	if (packedStatus < 0) {
		dprintf("Unable to open '%s'!\n", filename);
		return FALSE;
	}
	if (packedStatus > 0) {
		LONG fileSize = (LONG)packedSize;
		LONG sampleSize = length ? length : fileSize;
		if (fileSize <= 0 || offset + sampleSize > fileSize) {
			freeCompressedAsset(packedBuf, packedSize);
			return FALSE;
		}
		BYTE *srcData = (BYTE *)(packedBuf + offset);
		LONG actualcount = sampleSize;

		if (decimateFactor <= 1) {
			LONG paddedSize = (sampleSize & 1) ? (sampleSize + 1) : sampleSize;
			ULONG allocSize = (ULONG)paddedSize + 2;
			BYTE *rawPtr = (BYTE *)AllocMem(allocSize, MEMF_CHIP | MEMF_CLEAR);
			if (!rawPtr) {
				freeCompressedAsset(packedBuf, packedSize);
				return FALSE;
			}
			sn->sfx_ptr = rawPtr;
			CopyMem(srcData, rawPtr + 2, actualcount);
			freeCompressedAsset(packedBuf, packedSize);

			BYTE *sfxEnd = rawPtr + 2 + actualcount;
			for (int i = 0; i < 16 && i < actualcount; i++) {
				BYTE *sampleByte = sfxEnd - 1 - i;
				*sampleByte = (BYTE)((*sampleByte * i) / 16);
			}

			sn->sfx_len = allocSize / 2;
			sn->sfx_per = hardwarePeriod(hertz);
			sn->sfx_vol = 50;
			sn->sfx_cha = -1;
			sn->sfx_pri = prio;
			return TRUE;
		} else {
			LONG outSamples = actualcount / 2;
			if (outSamples & 1) {
				outSamples++;
			}
			ULONG allocSize = (ULONG)outSamples + 2;
			BYTE *rawPtr = (BYTE *)AllocMem(allocSize, MEMF_CHIP | MEMF_CLEAR);
			if (!rawPtr) {
				freeCompressedAsset(packedBuf, packedSize);
				return FALSE;
			}
			sn->sfx_ptr = rawPtr;

			BYTE *dest = rawPtr + 2;
			LONG pairs = actualcount / 2;
			for (LONG i = 0; i < pairs; i++) {
				WORD s1 = (WORD)srcData[i * 2];
				WORD s2 = (WORD)srcData[i * 2 + 1];
				dest[i] = (BYTE)((s1 + s2) >> 1);
			}
			freeCompressedAsset(packedBuf, packedSize);

			BYTE *sfxEnd = rawPtr + 2 + pairs;
			for (int i = 0; i < 16 && i < pairs; i++) {
				BYTE *sampleByte = sfxEnd - 1 - i;
				*sampleByte = (BYTE)((*sampleByte * i) / 16);
			}

			sn->sfx_len = allocSize / 2;
			sn->sfx_per = hardwarePeriod(hertz / 2);
			sn->sfx_vol = 50;
			sn->sfx_cha = -1;
			sn->sfx_pri = prio;
			return TRUE;
		}
	}

	BPTR file = Open(filename, MODE_OLDFILE);
	if(!file) {
		dprintf("Unable to open '%s'!\n", filename);
		return FALSE;
	}
	Seek(file, 0, OFFSET_END);
	LONG fileSize = Seek(file, 0, OFFSET_BEGINNING);
	if(fileSize <= 0) {
		dprintf("Unable to open '%s', file size insufficient!\n", filename);
		Close(file);
		return FALSE;
	}
	LONG sampleSize = length;
	if(sampleSize == 0) {
		sampleSize = fileSize;
	}
	if(offset + sampleSize > fileSize) {
		dprintf("Sample size of %ld is too small for offset=%ld, length=%ld\n", fileSize, offset, length);
		Close(file);
		return FALSE;
	}

	if (decimateFactor <= 1) {
		if(sampleSize & 1) {
			sampleSize++;
		}
		ULONG allocSize = sampleSize + 2;
		BYTE *rawPtr = (BYTE *) AllocMem(allocSize, MEMF_CHIP|MEMF_CLEAR);
		if (rawPtr == NULL) {
			dprintf("Not enough chip memory (%ld bytes needed)!\n", allocSize);
			Close(file);
			return FALSE;
		}
		sn->sfx_ptr = rawPtr;
		Seek(file, offset, OFFSET_BEGINNING);
		LONG actualcount = Read(file, rawPtr + 2, length ? length : fileSize);
		if(actualcount <= 0) {
			dprintf("Unable to read sample bytes!\n");
			FreeMem(sn->sfx_ptr, allocSize);
			sn->sfx_ptr = NULL;
			Close(file);
			return FALSE;
		}
		Close(file);

		/* Ramp down the last 16 samples to 0 to prevent DC clicks/pops when Paula transitions to idle loop */
		BYTE *sfxEnd = rawPtr + 2 + actualcount;
		for(int i = 0; i < 16 && i < actualcount; i++) {
			BYTE *sampleByte = sfxEnd - 1 - i;
			*sampleByte = (BYTE)((*sampleByte * i) / 16);
		}

		sn->sfx_len = allocSize / 2;
		sn->sfx_per = hardwarePeriod(hertz);
		sn->sfx_vol = 50;
		sn->sfx_cha = -1; /* Dynamic channel selection: ptplayer chooses the most idle channel */
		sn->sfx_pri = prio;
		dprintf("Sample %s loaded\n", filename);
		return TRUE;
	}

	/* 2:1 anti-aliased decimation path: reduces Chip RAM by 50% while preserving exact pitch and duration */
	BYTE *tempBuf = (BYTE *) AllocMem(sampleSize, MEMF_PUBLIC);
	if (!tempBuf) {
		tempBuf = (BYTE *) AllocMem(sampleSize, MEMF_CHIP);
		if (!tempBuf) {
			dprintf("Unable to allocate temporary buffer for %s\n", filename);
			Close(file);
			return FALSE;
		}
	}

	Seek(file, offset, OFFSET_BEGINNING);
	LONG actualcount = Read(file, tempBuf, length ? length : fileSize);
	Close(file);
	if (actualcount <= 0) {
		dprintf("Unable to read sample bytes!\n");
		FreeMem(tempBuf, sampleSize);
		return FALSE;
	}

	LONG outSamples = actualcount / 2;
	if (outSamples & 1) {
		outSamples++;
	}
	ULONG allocSize = outSamples + 2;

	BYTE *rawPtr = (BYTE *) AllocMem(allocSize, MEMF_CHIP | MEMF_CLEAR);
	if (rawPtr == NULL) {
		dprintf("Not enough chip memory (%ld bytes needed)!\n", allocSize);
		FreeMem(tempBuf, sampleSize);
		return FALSE;
	}
	sn->sfx_ptr = rawPtr;

	/* 2-tap averaging filter to decimate 2:1 and remove Nyquist aliases */
	BYTE *dest = rawPtr + 2;
	LONG pairs = actualcount / 2;
	for (LONG i = 0; i < pairs; i++) {
		WORD s1 = (WORD)tempBuf[i * 2];
		WORD s2 = (WORD)tempBuf[i * 2 + 1];
		dest[i] = (BYTE)((s1 + s2) >> 1);
	}
	FreeMem(tempBuf, sampleSize);

	/* Ramp down the last 16 output samples to prevent DC clicks/pops */
	BYTE *sfxEnd = rawPtr + 2 + pairs;
	for (int i = 0; i < 16 && i < pairs; i++) {
		BYTE *sampleByte = sfxEnd - 1 - i;
		*sampleByte = (BYTE)((*sampleByte * i) / 16);
	}

	sn->sfx_len = allocSize / 2;
	sn->sfx_per = hardwarePeriod(hertz / 2);
	sn->sfx_vol = 50;
	sn->sfx_cha = -1; /* Dynamic channel selection: ptplayer chooses the most idle channel */
	sn->sfx_pri = prio;
	dprintf("Sample %s loaded with 2:1 decimation (%ld -> %ld bytes in Chip RAM, %ld Hz)\n",
	        filename, actualcount, allocSize, hertz / 2);
	return TRUE;
}

BOOL loadSample(STRPTR filename, SfxStructure* sn, long offset, long length, long hertz, short prio) {
	return loadSampleDecimated(filename, sn, offset, length, hertz, prio, 1);
}

void playBoing() {
	if(sfx[BOING].sfx_ptr != NULL) {
		mt_playfx(&custom, &sfx[BOING]);
	}
}

void playRicochet() {
	if(sfx[RICOCHET].sfx_ptr != NULL) {
		mt_playfx(&custom, &sfx[RICOCHET]);
	}
}

void playHit() {
	if(sfx[HIT].sfx_ptr != NULL) {
		mt_playfx(&custom, &sfx[HIT]);
	}
}

void playExplosion() {
	if(sfx[EXPLOSION].sfx_ptr != NULL) {
		mt_playfx(&custom, &sfx[EXPLOSION]);
	}
}

void playThunder() {
	if(sfx[THUNDER].sfx_ptr != NULL) {
		mt_playfx(&custom, &sfx[THUNDER]);
	}
}

void playFastThrow() {
	if(sfx[FASTTHROW].sfx_ptr != NULL) {
		mt_playfx(&custom, &sfx[FASTTHROW]);
	}
}

void playBell() {
	if(sfx[BELL].sfx_ptr != NULL) {
		mt_playfx(&custom, &sfx[BELL]);
	}
}

void startTitleMusic() {
	if(loadModFromDisk("assets/together_we_rise.mod", 1)) {
		dprintf("Playing title music\n");
		playMod(1);
		mt_musicmask(&custom, 0x00);
	} else {
		dprintf("Failed to start title music!\n");
	}
}

void stopTitleMusic() {
	dprintf("Stopping title music\n");
	stopMod();
	unloadMod(1);
}

void startVictoryMusic() {
	if(loadModFromDisk("assets/victory.mod", 1)) {
		dprintf("Playing victory music\n");
		playMod(1);
		mt_musicmask(&custom, 0x00);
	} else {
		dprintf("Failed to start victory music!\n");
	}
}

void stopVictoryMusic() {
	dprintf("Stopping victory music\n");
	stopMod();
	unloadMod(1);
}

void startGameOverMusic() {
	if(loadModFromDisk("assets/gameover.mod", 1)) {
		playMod(1);
		mt_musicmask(&custom, 0x00);
	}
}

void stopGameOverMusic() {
	stopMod();
	unloadMod(1);
}

static const char *inGameTracks[] = {
	"assets/crusader_quest.mod",
	"assets/medieval_techno.mod",
	"assets/riverside_tavern.mod",
	"assets/steam_city.mod",
	"assets/winter_market.mod",
	"assets/town_wheatwind.mod",
	"assets/town_elder_canopy.mod",
	"assets/town_bellmarket.mod",
	"assets/town_great_forge.mod",
	"assets/town_harbor_quays.mod",
	"assets/town_iceflowers.mod",
	"assets/town_turning_stars.mod",
	"assets/town_royal_capital.mod",
	"assets/nordic_snowfields.mod",
	"assets/bardcore_rave.mod",
	"assets/be_the_gal.mod",
	"assets/osaki_ni.mod",
	"assets/metal.mod",
	"assets/tokyo.mod",
	"assets/pirate_code.mod",
	"assets/dreamcatcher.mod",
	"assets/pirates_bells.mod",
	"assets/little_flower.mod",
	"assets/toccata_techno.mod",
	"assets/alpha_cosmos.mod"
};
#define NUM_IN_GAME_TRACKS ((int)(sizeof(inGameTracks) / sizeof(inGameTracks[0])))
static int lastGameTrack = -1;

void startGameMusic() {
	if (!inGameMusic && !demoModeActive) {
		stopMod();
		unloadMod(1);
		mt_musicmask(&custom, 0x00);
		return;
	}
	int pick = rand() % NUM_IN_GAME_TRACKS;
	if (NUM_IN_GAME_TRACKS > 1 && pick == lastGameTrack) {
		pick = (pick + 1 + (rand() % (NUM_IN_GAME_TRACKS - 1))) % NUM_IN_GAME_TRACKS;
	}
	lastGameTrack = pick;

	if(loadModFromDisk((STRPTR)inGameTracks[pick], 1) ||
	   loadModFromDisk("assets/crusader_quest.mod", 1)) {
		dprintf("Playing game music: %s\n", inGameTracks[pick]);
		playMod(1);
		mt_musicmask(&custom, 0x07); /* Channels 0, 1, 2 reserved for music; channel 3 free for SFX */
	} else {
		dprintf("Failed to start game music!\n");
	}
}

void startValkyrieMusic() {
	if (!inGameMusic && !demoModeActive) {
		stopMod();
		unloadMod(1);
		mt_musicmask(&custom, 0x00);
		return;
	}
	if(loadModFromDisk("assets/valkyrie.mod", 1)) {
		dprintf("Playing Valkyrie game music\n");
		playMod(1);
		mt_musicmask(&custom, 0x07); /* Channels 0, 1, 2 reserved for music; channel 3 free for SFX */
	} else {
		dprintf("Failed to start Valkyrie music!\n");
	}
}

void startMedievalTechnoMusic() {
	if (!inGameMusic && !demoModeActive) {
		stopMod();
		unloadMod(1);
		mt_musicmask(&custom, 0x00);
		return;
	}
	if(loadModFromDisk("assets/medieval_techno.mod", 1)) {
		dprintf("Playing Medieval Techno game music\n");
		playMod(1);
		mt_musicmask(&custom, 0x07); /* Channels 0, 1, 2 reserved for music; channel 3 free for SFX */
	} else {
		dprintf("Failed to start Medieval Techno music!\n");
	}
}

void startRiversideTavernMusic() {
	if (!inGameMusic && !demoModeActive) {
		stopMod();
		unloadMod(1);
		mt_musicmask(&custom, 0x00);
		return;
	}
	if(loadModFromDisk("assets/riverside_tavern.mod", 1)) {
		dprintf("Playing Riverside Tavern game music\n");
		playMod(1);
		mt_musicmask(&custom, 0x07); /* Channels 0, 1, 2 reserved for music; channel 3 free for SFX */
	} else {
		dprintf("Failed to start Riverside Tavern music!\n");
	}
}

void startSteamCityMusic() {
	if (!inGameMusic && !demoModeActive) {
		stopMod();
		unloadMod(1);
		mt_musicmask(&custom, 0x00);
		return;
	}
	if(loadModFromDisk("assets/steam_city.mod", 1)) {
		dprintf("Playing Steam City game music\n");
		playMod(1);
		mt_musicmask(&custom, 0x07); /* Channels 0, 1, 2 reserved for music; channel 3 free for SFX */
	} else {
		dprintf("Failed to start Steam City music!\n");
	}
}

void startWinterMarketMusic() {
	if (!inGameMusic && !demoModeActive) {
		stopMod();
		unloadMod(1);
		mt_musicmask(&custom, 0x00);
		return;
	}
	if(loadModFromDisk("assets/winter_market.mod", 1)) {
		dprintf("Playing Winter Market game music\n");
		playMod(1);
		mt_musicmask(&custom, 0x07); /* Channels 0, 1, 2 reserved for music; channel 3 free for SFX */
	} else {
		dprintf("Failed to start Winter Market music!\n");
	}
}

void startNordicSnowfieldsMusic() {
	if (!inGameMusic && !demoModeActive) {
		stopMod();
		unloadMod(1);
		mt_musicmask(&custom, 0x00);
		return;
	}
	if(loadModFromDisk("assets/nordic_snowfields.mod", 1)) {
		dprintf("Playing Nordic Snowfields game music\n");
		playMod(1);
		mt_musicmask(&custom, 0x07); /* Channels 0, 1, 2 reserved for music; channel 3 free for SFX */
	} else {
		dprintf("Failed to start Nordic Snowfields music!\n");
	}
}

void startBardcoreRaveMusic() {
	if (!inGameMusic && !demoModeActive) {
		stopMod();
		unloadMod(1);
		mt_musicmask(&custom, 0x00);
		return;
	}
	if(loadModFromDisk("assets/bardcore_rave.mod", 1)) {
		dprintf("Playing Bardcore Rave game music\n");
		playMod(1);
		mt_musicmask(&custom, 0x07); /* Channels 0, 1, 2 reserved for music; channel 3 free for SFX */
	} else {
		dprintf("Failed to start Bardcore Rave music!\n");
	}
}

void startBeTheGalMusic() {
	if (!inGameMusic && !demoModeActive) {
		stopMod();
		unloadMod(1);
		mt_musicmask(&custom, 0x00);
		return;
	}
	if(loadModFromDisk("assets/be_the_gal.mod", 1)) {
		dprintf("Playing Be the GAL game music\n");
		playMod(1);
		mt_musicmask(&custom, 0x07); /* Channels 0, 1, 2 reserved for music; channel 3 free for SFX */
	} else {
		dprintf("Failed to start Be the GAL music!\n");
	}
}

void startOsakiNiMusic() {
	if (!inGameMusic && !demoModeActive) {
		stopMod();
		unloadMod(1);
		mt_musicmask(&custom, 0x00);
		return;
	}
	if(loadModFromDisk("assets/osaki_ni.mod", 1)) {
		dprintf("Playing Osaki Ni game music\n");
		playMod(1);
		mt_musicmask(&custom, 0x07); /* Channels 0, 1, 2 reserved for music; channel 3 free for SFX */
	} else {
		dprintf("Failed to start Osaki Ni music!\n");
	}
}

void startRatatataMusic() {
	if (!inGameMusic && !demoModeActive) {
		stopMod();
		unloadMod(1);
		mt_musicmask(&custom, 0x00);
		return;
	}
	if(loadModFromDisk("assets/ratatata.mod", 1)) {
		dprintf("Playing RATATATA game music\n");
		playMod(1);
		mt_musicmask(&custom, 0x07); /* Channels 0, 1, 2 reserved for music; channel 3 free for SFX */
	} else {
		dprintf("Failed to start RATATATA music!\n");
	}
}

void startOneNightInTokyoMusic() {
	if (!inGameMusic && !demoModeActive) {
		stopMod();
		unloadMod(1);
		mt_musicmask(&custom, 0x00);
		return;
	}
	if(loadModFromDisk("assets/one_night_in_tokyo.mod", 1)) {
		dprintf("Playing One Night In Tokyo game music\n");
		playMod(1);
		mt_musicmask(&custom, 0x07); /* Channels 0, 1, 2 reserved for music; channel 3 free for SFX */
	} else {
		dprintf("Failed to start One Night In Tokyo music!\n");
	}
}

void startPirateCodeMusic() {
	if (!inGameMusic && !demoModeActive) {
		stopMod();
		unloadMod(1);
		mt_musicmask(&custom, 0x00);
		return;
	}
	if(loadModFromDisk("assets/pirate_code.mod", 1)) {
		dprintf("Playing Le Code des Pirates game music\n");
		playMod(1);
		mt_musicmask(&custom, 0x07); /* Channels 0, 1, 2 reserved for music; channel 3 free for SFX */
	} else {
		dprintf("Failed to start Le Code des Pirates music!\n");
	}
}

void startDreamcatcherMusic() {
	if (!inGameMusic && !demoModeActive) {
		stopMod();
		unloadMod(1);
		mt_musicmask(&custom, 0x00);
		return;
	}
	if(loadModFromDisk("assets/dreamcatcher.mod", 1)) {
		dprintf("Playing Dreamcatcher game music\n");
		playMod(1);
		mt_musicmask(&custom, 0x07); /* Channels 0, 1, 2 reserved for music; channel 3 free for SFX */
	} else {
		dprintf("Failed to start Dreamcatcher music!\n");
	}
}

void startPiratesBellsMusic() {
	if (!inGameMusic && !demoModeActive) {
		stopMod();
		unloadMod(1);
		mt_musicmask(&custom, 0x00);
		return;
	}
	if(loadModFromDisk("assets/pirates_bells.mod", 1)) {
		dprintf("Playing Pirate's Bells game music\n");
		playMod(1);
		mt_musicmask(&custom, 0x07); /* Channels 0, 1, 2 reserved for music; channel 3 free for SFX */
	} else {
		dprintf("Failed to start Pirate's Bells music!\n");
	}
}

void startLittleFlowerMusic() {
	if (!inGameMusic && !demoModeActive) {
		stopMod();
		unloadMod(1);
		mt_musicmask(&custom, 0x00);
		return;
	}
	if(loadModFromDisk("assets/little_flower.mod", 1)) {
		dprintf("Playing Little Flower game music\n");
		playMod(1);
		mt_musicmask(&custom, 0x07); /* Channels 0, 1, 2 reserved for music; channel 3 free for SFX */
	} else {
		dprintf("Failed to start Little Flower music!\n");
	}
}

void startToccataTechnoMusic() {
	if (!inGameMusic && !demoModeActive) {
		stopMod();
		unloadMod(1);
		mt_musicmask(&custom, 0x00);
		return;
	}
	if(loadModFromDisk("assets/toccata_techno.mod", 1)) {
		dprintf("Playing Toccata Techno game music\n");
		playMod(1);
		mt_musicmask(&custom, 0x07); /* Channels 0, 1, 2 reserved for music; channel 3 free for SFX */
	} else {
		dprintf("Failed to start Toccata Techno music!\n");
	}
}

void startAlphaCosmosMusic() {
	if (!inGameMusic && !demoModeActive) {
		stopMod();
		unloadMod(1);
		mt_musicmask(&custom, 0x00);
		return;
	}
	if(loadModFromDisk("assets/alpha_cosmos.mod", 1)) {
		dprintf("Playing Alpha Cosmos game music\n");
		playMod(1);
		mt_musicmask(&custom, 0x07); /* Channels 0, 1, 2 reserved for music; channel 3 free for SFX */
	} else {
		dprintf("Failed to start Alpha Cosmos music!\n");
	}
}

void stopGameMusic() {
	dprintf("Stopping game music\n");
	stopMod();
	unloadMod(1);
}

void closeSoundFX() {
	for(int i=0;i<MAX_SFX;i++) {
		if(sfx[i].sfx_ptr != NULL) {
			FreeMem(sfx[i].sfx_ptr, sfx[i].sfx_len * 2);
			sfx[i].sfx_ptr = NULL;
		}
	}
}

UWORD hardwarePeriod(long hertz) {
	long clockConstant = SysBase->PowerSupplyFrequency < 59 ? 3546895 : 3579456;
	long result = clockConstant / hertz;
	return (UWORD)result;
}

