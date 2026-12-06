#ifndef _EXPLOSION_IMAGES_H
#define _EXPLOSION_IMAGES_H

#include <exec/types.h>

#define EXPL_FIRE_WIDTH       32
#define EXPL_FIRE_HEIGHT      32
#define EXPL_FIRE_DEPTH       5
#define EXPL_FIRE_WORD_WIDTH  3
#define EXPL_FIRE_FRAMES      10
#define EXPL_FIRE_FRAME_WORDS 480
#define EXPL_FIRE_FRAME_BYTES (480 * 2)

extern const UWORD (*explFireballFrames)[EXPL_FIRE_FRAME_WORDS];

#endif /* _EXPLOSION_IMAGES_H */
