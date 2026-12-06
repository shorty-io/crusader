#include "debug.h"
#include "keyboard_input.h"
#include "joystick.h"
#include "system.h"

#include <proto/exec.h>
#include <clib/alib_protos.h>
#include <devices/keyboard.h>
#include <exec/execbase.h>
#include <exec/io.h>
#include <exec/libraries.h>
#include <exec/memory.h>
#include <exec/ports.h>
#include <intuition/intuition.h>

extern struct ExecBase *SysBase;

/* Keyboard device */
struct MsgPort  *keyMP = NULL;         /* Pointer for Message Port */
struct IOStdReq *keyIO = NULL;         /* Pointer for I/O request */
UBYTE    *keyMatrix = NULL;

static BOOL keyDeviceOpened = FALSE;
static UBYTE idcmpKeyMatrix[16];

#define KEY_MATRIX_SIZE 16
#define KEY_MATRIX_READ_LEN 13         /* Mandatory exact length for Kickstart 1.3 (covers 0x00..0x67) */

static void pollKeyboardMatrix(void) {
	if (!keyMatrix) {
		return;
	}

	/* 1. Fast path: drain Intuition RAWKEY messages from the active backdrop window.
	 *    Takes ~0.004 ms when idle (vs ~0.8 ms per DoIO(KBD_READMATRIX) on a 7 MHz 68000)
	 *    and works reliably on Kickstart 1.3 through 3.x. */
	if (backdrop && backdrop->UserPort) {
		struct IntuiMessage *imsg;
		while ((imsg = (struct IntuiMessage *)GetMsg(backdrop->UserPort)) != NULL) {
			if (imsg->Class == RAWKEY) {
				UWORD code = imsg->Code;
				UWORD key = code & 0x7F;
				if ((key >> 3) < KEY_MATRIX_SIZE) {
					if (code & 0x80) {
						idcmpKeyMatrix[key >> 3] &= (UBYTE)~(1 << (key & 7));
					} else {
						idcmpKeyMatrix[key >> 3] |= (UBYTE)(1 << (key & 7));
					}
				}
			}
			ReplyMsg((struct Message *)imsg);
		}
		for (int i = 0; i < KEY_MATRIX_SIZE; i++) {
			keyMatrix[i] = idcmpKeyMatrix[i];
		}
		return;
	}

	/* 2. Fallback if backdrop window is unavailable: query keyboard.device KBD_READMATRIX. */
	if (keyDeviceOpened && keyIO) {
		keyIO->io_Command = KBD_READMATRIX;
		keyIO->io_Data = (APTR)keyMatrix;
		keyIO->io_Length = KEY_MATRIX_READ_LEN;
		keyIO->io_Flags = 0;
		DoIO((struct IORequest *)keyIO);
	}
}

BOOL initKeyboardDevice(void) {
	for (int i = 0; i < KEY_MATRIX_SIZE; i++) {
		idcmpKeyMatrix[i] = 0;
	}
	if ((keyMP = CreatePort(NULL, 0))) {
		if ((keyIO = (struct IOStdReq *) CreateExtIO(keyMP, sizeof(struct IOStdReq)))) {
			if (OpenDevice("keyboard.device", 0, (struct IORequest *) keyIO, 0) == 0) {
				keyDeviceOpened = TRUE;
				if ((keyMatrix = AllocMem(KEY_MATRIX_SIZE, MEMF_PUBLIC | MEMF_CLEAR))) {
					return TRUE;
				}
				dprintf("Cannot allocate keyboard buffer\n");
			} else {
				dprintf("keyboard.device did not open\n");
			}
		}
	}
	closeKeyboardDevice();
	return FALSE;
}

/**
 * Close keyboard device and cleanup.
 */
void closeKeyboardDevice(void) {
	if (keyDeviceOpened && keyIO) {
		if (!CheckIO((struct IORequest *) keyIO)) {
			AbortIO((struct IORequest *) keyIO);
			WaitIO((struct IORequest *) keyIO);
		}
		CloseDevice((struct IORequest *) keyIO);
		keyDeviceOpened = FALSE;
	}
	if (keyIO) {
		DeleteExtIO((struct IORequest *) keyIO);
		keyIO = NULL;
	}
	if (keyMP) {
		DeletePort(keyMP);
		keyMP = NULL;
	}
	if (keyMatrix) {
		FreeMem(keyMatrix, KEY_MATRIX_SIZE);
		keyMatrix = NULL;
	}
}

AmigaKey keyboardAbortCheck(void (*quit_callback)(void)) {
	pollKeyboardMatrix();

	//   dprintf("%i", (int)(keyMatrix[0x45/8] & (0x20)));
	if ((keyMatrix[0x45 >> 3] & (0x20)) && quit_callback != NULL) {
		(*quit_callback)();
	}
	if(keyMatrix[0x40 >> 3] & (1 << (0x40 % 8))) {
		return SPACE;
	} else if(keyMatrix[0x4C >> 3] & (1 << (0x4C % 8))) {
		return ARROW_UP;
	} else if(keyMatrix[0x4F >> 3] & (1 << (0x4F % 8))) {
		return ARROW_LEFT;
	} else if(keyMatrix[0x4D >> 3] & (1 << (0x4D % 8))) {
		return ARROW_DOWN;
	} else if(keyMatrix[0x4E >> 3] & (1 << (0x4E % 8))) {
		return ARROW_RIGHT;
	} else if (keyMatrix[0x50 >> 3] & (1 << (0x50 % 8))) {
		return F1;
	} else if (keyMatrix[0x51 >> 3] & (1 << (0x51 % 8))) {	
		return F2;
	} else if (keyMatrix[0x52 >> 3] & (1 << (0x52 % 8))) {
		return F3;
	} else if (keyMatrix[0x53 >> 3] & (1 << (0x53 % 8))) {
		return F4;
	} else if (keyMatrix[0x54 >> 3] & (1 << (0x54 % 8))) {
		return F5;
	} else if (keyMatrix[0x55 >> 3] & (1 << (0x55 % 8))) {
		return F6;
	} else if (keyMatrix[0x56 >> 3] & (1 << (0x56 % 8))) {
		return F7;
	} else if (keyMatrix[0x57 >> 3] & (1 << (0x57 % 8))) {
		return F8;
	} else if (keyMatrix[0x58 >> 3] & (1 << (0x58 % 8))) {
		return F9;
	} else if (keyMatrix[0x59 >> 3] & (1 << (0x59 % 8))) {
		return F10;
	} else {
		return NONE;
	}

}

/**
 * Reads keyboard controls for Player 1 (Left-Arrow, Right-Arrow, Space).
 * Returns a bitmask compatible with joyState (LEFT, RIGHT, FIRE).
 */
BYTE readKeyboardPlayer1(void) {
	if (!keyMatrix) {
		return 0;
	}

	pollKeyboardMatrix();

	BYTE kbdState = 0;

	/* Space bar: raw key 0x40 (FIRE) */
	if (keyMatrix[0x40 >> 3] & (1 << (0x40 % 8))) {
		kbdState |= (1UL << FIRE);
	}
	/* Up arrow: raw key 0x4C (UP) */
	if (keyMatrix[0x4C >> 3] & (1 << (0x4C % 8))) {
		kbdState |= (1UL << UP);
	}
	/* Left arrow: raw key 0x4F (LEFT) */
	if (keyMatrix[0x4F >> 3] & (1 << (0x4F % 8))) {
		kbdState |= (1UL << LEFT);
	}
	/* Right arrow: raw key 0x4E (RIGHT) */
	if (keyMatrix[0x4E >> 3] & (1 << (0x4E % 8))) {
		kbdState |= (1UL << RIGHT);
	}

	return kbdState;
}
