#include "debug.h"
#include <stdio.h>
#include <stdarg.h>

BOOL debugMode = FALSE;
static FILE *debugLog = NULL;

int dprintf(const char *restrict format, ...) {
	if (!debugMode) {
		return 0;
	}
	if (debugLog == NULL) {
		debugLog = fopen("debug.log", "w");
		if (!debugLog) {
			return 1;
		}
	}
	va_list args;
	va_start(args, format);
	int rc = vfprintf(debugLog, format, args);
	va_end(args);
	fflush(debugLog);
	return rc;
}

void closeDebugLog(void) {
	if (debugLog != NULL) {
		fclose(debugLog);
		debugLog = NULL;
	}
}
