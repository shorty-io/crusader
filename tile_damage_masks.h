/* Tile degradation mask tables (loaded from assets/core_gfx.dat) */
#ifndef _TILE_DAMAGE_MASKS_H_
#define _TILE_DAMAGE_MASKS_H_

#include <exec/types.h>

extern const UWORD (*foundationTilePlanes)[16];

#define grassTilePlanes foundationTilePlanes

/* damageErodedMask[4 directions][21 stages][16 lines] */
extern const UWORD (*damageErodedMask)[21][16];

/* damageCrackMask[4 directions][21 stages][16 lines] */
extern const UWORD (*damageCrackMask)[21][16];

#endif /* _TILE_DAMAGE_MASKS_H_ */
