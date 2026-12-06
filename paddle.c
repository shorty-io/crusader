#include <exec/types.h>
#include <graphics/gfxbase.h>
#include <graphics/sprite.h>
#include <exec/memory.h>
#include <exec/devices.h>
#include <graphics/gels.h>
#include <graphics/gfx.h>
#include <graphics/gfxmacros.h>
#include <hardware/custom.h>
#include <hardware/dmabits.h>
#include "joystick.h"
#include "castle.h"

extern struct Custom custom;
volatile UBYTE *pot1reg = (UBYTE*) 0xdff012;
volatile UBYTE *pot2reg = (UBYTE*) 0xdff013;
volatile UBYTE *pot3reg = (UBYTE*) 0xdff014;
volatile UBYTE *pot4reg = (UBYTE*) 0xdff015;
UBYTE pot1, pot2, pot3, pot4, pot1Previous, pot2Previous, pot3Previous, pot4Previous;


void readPaddle(InputType paddle) {

	switch(paddle) {
	case Paddle1:
		pot1Previous = pot1;
		pot1 = *pot1reg;
		if (pot1 > 147) {
			pot1 = 147;
		}
		castles[CASTLE_LOWER_LEFT].axises.pos = ((short)pot1 * castles[CASTLE_LOWER_LEFT].axises.length) / 147;
		castles[CASTLE_LOWER_LEFT].joyState = clearFire(castles[CASTLE_LOWER_LEFT].joyState);
		if (*joy1 & 512) {
			castles[CASTLE_LOWER_LEFT].joyState = pressFire(castles[CASTLE_LOWER_LEFT].joyState);
		}
		break;
	case Paddle2:
		pot2Previous = pot2;
		pot2 = *pot2reg;
		if (pot2 > 147) {
			pot2 = 147;
		}
		castles[CASTLE_LOWER_RIGHT].axises.pos = ((short)pot2 * castles[CASTLE_LOWER_RIGHT].axises.length) / 147;
		castles[CASTLE_LOWER_RIGHT].joyState = clearFire(castles[CASTLE_LOWER_RIGHT].joyState);
		if (*joy1 & 2) {
			castles[CASTLE_LOWER_RIGHT].joyState = pressFire(castles[CASTLE_LOWER_RIGHT].joyState);
		}
		break;
	case Paddle3:
		pot3Previous = pot3;
		pot3 = *pot3reg;
		if (pot3 > 147) {
			pot3 = 147;
		}
		castles[CASTLE_UPPER_LEFT].axises.pos = ((short)pot3 * castles[CASTLE_UPPER_LEFT].axises.length) / 147;
		castles[CASTLE_UPPER_LEFT].joyState = clearFire(castles[CASTLE_UPPER_LEFT].joyState);
		if (*joy & 512) {
			castles[CASTLE_UPPER_LEFT].joyState = pressFire(castles[CASTLE_UPPER_LEFT].joyState);
		}
		break;
	case Paddle4:
		pot4Previous = pot4;
		pot4 = *pot4reg;
		if (pot4 > 147) {
			pot4 = 147;
		}
		castles[CASTLE_UPPER_RIGHT].axises.pos = ((short)pot4 * castles[CASTLE_UPPER_RIGHT].axises.length) / 147;
		castles[CASTLE_UPPER_RIGHT].joyState = clearFire(castles[CASTLE_UPPER_RIGHT].joyState);
		if (*joy & 2) {
			castles[CASTLE_UPPER_RIGHT].joyState = pressFire(castles[CASTLE_UPPER_RIGHT].joyState);
		}
		break;
	}
	custom.potgo = 0x0001;
}
