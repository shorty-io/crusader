#ifndef _SFX_H
#define _SFX_H

#include <exec/types.h>
#include "ptplayer.h"

extern BOOL inGameMusic;

BOOL initSoundFX();
BOOL loadSample(STRPTR filename, SfxStructure* sn, long offset, long length, long hertz, short prio);
BOOL loadSampleDecimated(STRPTR filename, SfxStructure* sn, long offset, long length, long hertz, short prio, int decimateFactor);
void closeSoundFX();
void playBoing();		// Plays shield/fireball deflection sound effect.
void playRicochet();	// Plays stone ricochet sound effect on arena border bounce.
void playHit(); 		// Plays short explosion on channel 2.
void playExplosion();	// Plays explosion on channel 2.
void playThunder();		// Plays thunder sound effect.
void playFastThrow();	// Plays fiery whoosh/whine when throwing a fireball at double speed.
void startTitleMusic(); // Starts title music on channel 1 and 2.
void stopTitleMusic();  // Stops title music.
void playBell();        // Plays a short bell sound on channel 1.
void startVictoryMusic();// Plays victory music on round won screen.
void stopVictoryMusic(); // Stops playing victory music.
void startGameOverMusic();// Plays game over music on channel 1 and 2.
void stopGameOverMusic(); // Stops playing victory music.
void startGameMusic(); 	// Starts in game music.
void startValkyrieMusic(); // Starts secondary in-game music (Ride of the Valkyries).
void startMedievalTechnoMusic(); // Starts Medieval Techno in-game music.
void startRiversideTavernMusic(); // Starts Riverside Tavern in-game music.
void startSteamCityMusic(); // Starts Steam City (Celtic x Steampunk) in-game music.
void startWinterMarketMusic(); // Starts Winter Market (Upbeat Celtic Folk) in-game music.
void startNordicSnowfieldsMusic(); // Starts Nordic Snowfields (Celtic-Nordic Folk) in-game music.
void startBardcoreRaveMusic(); // Starts Bardcore Rave (Bardcore x Techno) in-game music.
void startBeTheGalMusic(); // Starts Be the GAL (Harajuku-Core / Kawaii Metalcore) in-game music.
void startOsakiNiMusic(); // Starts Osaki Ni (Japanese Matsuri x Metalcore) in-game music.
void startRatatataMusic(); // Starts RATATATA (Electronicore / Kawaii Metal-Rave) in-game music.
void startOneNightInTokyoMusic(); // Starts One Night In Tokyo (80s Italo-Disco / Cyberpunk Power Metal) in-game music.
void startPirateCodeMusic(); // Starts Le Code des Pirates (Epic Pirate Sea Shanty) in-game music.
void startDreamcatcherMusic(); // Starts Dreamcatcher (Dreamwave / Synthwave AMV) in-game music.
void startPiratesBellsMusic(); // Starts Pirate's Bells (Pirates of the Caribbean x Carol of the Bells) in-game music.
void startLittleFlowerMusic(); // Starts Little Flower (1980s Italo-Disco Hardware Synth) in-game music.
void startToccataTechnoMusic(); // Starts Toccata Techno (Bach BWV 565 Cathedral Melodic Techno) in-game music.
void startAlphaCosmosMusic(); // Starts Alpha Cosmos (Vangelis / Ed Starink Space-Synth Odyssey) in-game music.
void stopGameMusic();   // Stops in game music.
UWORD hardwarePeriod(long hertz);

#endif
