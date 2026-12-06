#ifndef _JOYSTICK_H_
#define _JOYSTICK_H_

#include <exec/types.h>

#define DOWN 0
#define RIGHT 1
#define LEFT 2
#define UP 3
#define FIRE 4

/* Amiga game port hardware registers:
 *   Port 1 (Mouse port):    JOY0DAT = 0xdff00a, CIAAPRA bit 6 (0x40) = FIR0, POTINP bit 10 (0x0400) = RMB
 *   Port 2 (Joystick port): JOY1DAT = 0xdff00c, CIAAPRA bit 7 (0x80) = FIR1
 */
#define JOY0DAT_ADDR 0xdff00a
#define JOY1DAT_ADDR 0xdff00c
#define POTINP_ADDR  0xdff016
#define POTGO_ADDR   0xdff034
#define CIAAPRA_ADDR 0xbfe001
#define FIR0_MASK    0x40
#define FIR1_MASK    0x80
#define RMB0_MASK    0x0400

extern volatile short *joy;   /* Port 2 (JOY1DAT, Player 1 joystick) */
extern volatile short *joy1;  /* Port 1 (JOY0DAT, Player 2 joystick) */

BYTE readjoystick1();
BYTE readjoystick2();
void resetMousePlayer1(void);
BYTE readMousePlayer1(WORD *outDx);

BOOL leftPressed(BYTE joyState);
BOOL rightPressed(BYTE joyState);
BOOL upPressed(BYTE joyState);
BOOL downPressed(BYTE joyState);
BOOL firePressed(BYTE joyState);

BYTE pressFire(BYTE currentState);
BYTE clearFire(BYTE currentState);
BYTE pressRight(BYTE currentState);
BYTE pressLeft(BYTE currentState);

#endif /* JOYSTICK_H_ */
