#ifndef _DEBUG_H
#define _DEBUG_H

#include <exec/types.h>

extern BOOL debugMode;

int dprintf(const char *format, ...);
void closeDebugLog(void);

#endif
