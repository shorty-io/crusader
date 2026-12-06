#include <stdlib.h>
#include <exec/types.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <exec/execbase.h>
#include "modplayer.h"
#include "ptplayer.h"
#include "debug.h"

extern struct Custom custom;
extern struct ExecBase *SysBase;

#define MAX_MODS 5
BOOL modPlayerInitialized = FALSE;
Module currentMods[MAX_MODS];


static void *getvbr(void) {
	void *vbr = NULL;
	UWORD getvbr[] = {0x4e7a, 0x0801, 0x4e73}; // MOVEC.L VBR,D0 RTE

	if (SysBase->AttnFlags & AFF_68010) {
		vbr = (APTR)Supervisor((void *)getvbr);
	}
	return vbr;
}

void initModPlayer() {

	/**
	 * Reset the mods stack.
	 */
	for(int i=0;i<MAX_MODS;i++) {
		currentMods[i].file_path[0] = '\0';
		currentMods[i].nonchip = NULL;
		currentMods[i].samples = NULL;
	}

	void *vbr = getvbr();
	/* CIA clock is PAL or NTSC? */
	UBYTE palflag = SysBase->PowerSupplyFrequency < 59;
	/**
	 *  Initialize player and install Level-6 interrupt handler for CIA-B
	 */
	dprintf("mt_install\n");
#ifdef __OSCOMPAT
	mt_install();
#else
	mt_install(&custom, vbr, palflag);
#endif

	dprintf("mt_install done!\n");
	modPlayerInitialized = TRUE;

}

void closeModPlayer() {
	if(modPlayerInitialized) {
		mt_end(&custom);
#ifdef __OSCOMPAT
		mt_remove();
#else
		mt_remove(&custom);
#endif
		modPlayerInitialized = FALSE;
	}
	for(int i=0;i<MAX_MODS;i++) {
		if(strlen(currentMods[i].file_path) > 0) {
			moduleClose(&currentMods[i]);
		}
	}
}

BOOL playMod(int modNumber) {
	mt_end(&custom);
	int mn = modNumber - 1;
	if(modNumber < 1 || modNumber > MAX_MODS || strlen(currentMods[mn].file_path) == 0) {
		return FALSE;
	}
	mt_init(&custom, currentMods[mn].nonchip, currentMods[mn].samples, 0);
	mt_Enable = 1;
	return TRUE;
}

void stopMod() {
	mt_end(&custom);
}

BOOL unloadMod(int modNumber) {
	if(modNumber < 1 || modNumber > MAX_MODS) {
		dprintf("modNumber must be between 1 and 5!\n");
		return FALSE;
	}
	int mn = modNumber - 1;
	if(strlen(currentMods[mn].file_path) > 0) {
		moduleClose(&currentMods[mn]);
	}
	return TRUE;
}

/**
 * Loads a mod from disk and returns the internal number, which can be used
 * to play it or drop it.
 */
BOOL loadModFromDisk(STRPTR filename, short modNumber) {
	if(modNumber < 1 || modNumber > MAX_MODS) {
		dprintf("modNumber must be between 1 and 5!\n");
		return FALSE;
	}
	int mn = modNumber - 1;
	if(strlen(currentMods[mn].file_path) > 0) {
		mt_end(&custom);
		moduleClose(&currentMods[mn]);
	}

	currentMods[mn] = moduleOpen("", filename);
	if(moduleLoadHeader(&currentMods[mn]) == StatusOK) {
		if(moduleLoadAll(&currentMods[mn]) == StatusOK) {
			return TRUE;
		} else {
			moduleClose(&currentMods[mn]);
			return FALSE;
		}
	} else {
		moduleClose(&currentMods[mn]);
		return FALSE;
	}
}
