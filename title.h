#ifndef _TITLE_H
#define _TITLE_H
#include <exec/types.h>

#define COLOR_RED 2
#define COLOR_YELLOW 6
#define COLOR_BLUE 11

typedef enum {
	TITLE_ACTION_PLAY = 0,
	TITLE_ACTION_DEMO = 1
} TitleAction;

extern BOOL use25FpsMode;

void initCpuDetection(void);
TitleAction showTitle(void);
void optionScreen(void);

#endif
