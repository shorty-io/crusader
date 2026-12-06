#ifndef _KEYBOARD_INPUT_H
#define _KEYBOARD_INPUT_H

#include <stdio.h>
#include <exec/types.h>

/* Keyboard device */
extern struct MsgPort  *KeyMP;         /* Pointer for Message Port */
extern struct IOStdReq *KeyIO;         /* Pointer for I/O request */
extern UBYTE    *keyMatrix;

typedef enum AMIGAKEY {
	NONE,
	ESC,
	F1,
	F2,
	F3,
	F4,
	F5,
	F6,
	F7,
	F8,
	F9,
	F10,
	SPACE,
	ARROW_UP,
	ARROW_LEFT,
	ARROW_RIGHT,
	ARROW_DOWN
} AmigaKey;

BOOL initKeyboardDevice(void);
AmigaKey keyboardAbortCheck(void (*quit_callback)(void));
BYTE readKeyboardPlayer1(void);
void closeKeyboardDevice(void);

#endif
