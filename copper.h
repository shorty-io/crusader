#ifndef _COPPER_H
#define _COPPER_H
#include <stdio.h>
#include <exec/types.h>

void rainbow(int pen);

/* Biome Copper Horizon Gradients */
void setBiomeCopperGradient(int biome);
void removeBiomeCopperGradient(void);
void suspendBiomeCopperGradient(void);
void resumeBiomeCopperGradient(void);

/* Screen Quake System */
void startScreenQuake(WORD intensityFrames);
void updateScreenQuake(void);
void stopScreenQuake(void);
WORD getScreenShakeX(void);
WORD getScreenShakeY(void);
BOOL isScreenQuakeActive(void);

#endif
