#ifndef _PADDLE_IMAGES_H
#define _PADDLE_IMAGES_H

#include <exec/types.h>

#define PADDLE_WIDTH 16
#define PADDLE_HEIGHT 20
#define PADDLE_DEPTH 5
#define PADDLE_WORD_WIDTH 2
#define PADDLE_PLANE_WORDS (PADDLE_WORD_WIDTH * PADDLE_HEIGHT)
#define PADDLE_FRAME_WORDS (PADDLE_PLANE_WORDS * PADDLE_DEPTH)
#define PADDLE_FRAME_BYTES (PADDLE_FRAME_WORDS * sizeof(UWORD))

extern const UWORD *horizontalPaddleImage;
extern const UWORD *verticalPaddleImage;
extern const UWORD *horizontalWinterPaddleImage;
extern const UWORD *verticalWinterPaddleImage;
extern const UWORD *skullImage;
extern const UWORD *emptyPaddleImage;

#endif /* _PADDLE_IMAGES_H */
