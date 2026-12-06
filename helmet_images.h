#ifndef _HELMET_IMAGES_H
#define _HELMET_IMAGES_H

#include <exec/types.h>

#define HELMET_WIDTH 24
#define HELMET_HEIGHT 20
#define HELMET_DEPTH 5
#define HELMET_WORD_WIDTH 2
#define HELMET_PLANE_WORDS (HELMET_WORD_WIDTH * HELMET_HEIGHT)
#define HELMET_FRAME_WORDS (HELMET_PLANE_WORDS * HELMET_DEPTH)

#define WOOD_FLOOR_WIDTH 48
#define WOOD_FLOOR_HEIGHT 32
#define WOOD_FLOOR_DEPTH 5
#define WOOD_FLOOR_WORD_WIDTH 3
#define WOOD_FLOOR_PLANE_WORDS (WOOD_FLOOR_WORD_WIDTH * WOOD_FLOOR_HEIGHT)
#define WOOD_FLOOR_FRAME_WORDS (WOOD_FLOOR_PLANE_WORDS * WOOD_FLOOR_DEPTH)

#define BURNED_FLOOR_WIDTH 48
#define BURNED_FLOOR_HEIGHT 32
#define BURNED_FLOOR_DEPTH 5
#define BURNED_FLOOR_PLANE_WORDS (3 * 32)
#define BURNED_FLOOR_FRAME_WORDS (BURNED_FLOOR_PLANE_WORDS * BURNED_FLOOR_DEPTH)

extern const UWORD *helmetImage0;
extern const UWORD *helmetImage1;
extern const UWORD *helmetImage2;
extern const UWORD *helmetImage3;
extern const UWORD *helmetImages[4];

extern const UWORD *woodFloorImage;
extern const UBYTE (*woodFloorPixels)[48];

extern const UWORD (*burnedFloorImage)[BURNED_FLOOR_FRAME_WORDS];
extern const UWORD (*burnedFloorMask)[BURNED_FLOOR_PLANE_WORDS];

#endif /* _HELMET_IMAGES_H */
