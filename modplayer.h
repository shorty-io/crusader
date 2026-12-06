#ifndef _MODPLAYER_H
#define _MODPLAYER_H
#include <stdlib.h>
#include "module.h"

void initModPlayer();
void closeModPlayer();
BOOL playMod(int modNumber);
void stopMod();
BOOL loadModFromDisk(STRPTR filename, short modNumber);
BOOL unloadMod(int modNumber);

#endif
