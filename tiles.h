#ifndef _TILES_H_
#define _TILES_H_
#include <stdlib.h>
#include <exec/types.h>
#include "system.h"

#define TILESET_GRASS 11

/* Rubble tiles (passable, no collision) */
#define TILESET_RUBBLE_BASE          50
#define TILESET_RUBBLE_LAVA_BASE     54
#define TILESET_RUBBLE_WINTER_BASE   32
#define TILESET_RUBBLE_DESERT_BASE   36
#define NUM_RUBBLE_TILES             4

/* Damaged edge castle wall tiles */
#define TILESET_DAMAGED_RIGHT        40
#define TILESET_DAMAGED_LEFT         41
#define TILESET_DAMAGED_TOP          42
#define TILESET_DAMAGED_BOTTOM       43
#define TILESET_DAMAGED_TOP_RIGHT    44
#define TILESET_DAMAGED_TOP_LEFT     45
#define TILESET_DAMAGED_BOTTOM_RIGHT 46
#define TILESET_DAMAGED_BOTTOM_LEFT  47
#define TILESET_DAMAGED_LEFT_RIGHT   48
#define TILESET_DAMAGED_TOP_BOTTOM   49

/* 3D Mound Plateau & Prominent Slope Terrain tiles (passable, no collision) */
#define TILESET_MOUND_PLAT_A         2
#define TILESET_MOUND_PLAT_B         3
#define TILESET_SLOPE_SOUTH_1        4
#define TILESET_SLOPE_SOUTH_2        5
#define TILESET_SLOPE_SOUTH_3        8
#define TILESET_SLOPE_NORTH_1        10
#define TILESET_SLOPE_NORTH_2        12
#define TILESET_SLOPE_EAST_1         14
#define TILESET_SLOPE_EAST_2         15
#define TILESET_SLOPE_WEST_1         25
#define TILESET_SLOPE_WEST_2         26
#define TILESET_SLOPE_CORNER_SE      28
#define TILESET_SLOPE_CORNER_SW      29
#define TILESET_SLOPE_CORNER_NE      30
#define TILESET_SLOPE_CORNER_NW      31

/* Edge damage direction bitmasks */
#define DAMAGE_EDGE_RIGHT  (1 << 0)
#define DAMAGE_EDGE_LEFT   (1 << 1)
#define DAMAGE_EDGE_TOP    (1 << 2)
#define DAMAGE_EDGE_BOTTOM (1 << 3)

#define MAX_TILE_HEALTH 20

/* Direction from which damage hit the tile */
#define DAMAGE_DIR_BOTTOM 0
#define DAMAGE_DIR_TOP    1
#define DAMAGE_DIR_RIGHT  2
#define DAMAGE_DIR_LEFT   3

typedef struct TileDescription {
	int tileNumber;
	Box collisionArea;
	int initialHealth;
} TileDescription;

typedef struct Tile {
	int x;
	int y;
	int health;
	int baseTileNumber;
	UBYTE damageDir;
	TileDescription description;
} Tile;

extern Tile playFieldTiles[16][20];
extern struct BitMap landscapeBitMap;

BOOL initTiles();
void closeTiles();
BOOL loadLandscape(int biome);
BOOL isLandscapeBlitterActive(void);
void freeLandscape();
void copyLandscapeRect(WORD x, WORD y, WORD width, WORD height, struct RastPort *rp);
void drawTile(Tile *tile);
void drawTileTo(Tile *tile, struct RastPort *rp);
void refreshPlayfieldTiles(struct RastPort *rp);
void drawTiles(struct RastPort *rp);
void restoreTilesArea(WORD x, WORD y, WORD width, WORD height, struct RastPort *rp);
void restoreDirtyTileMask(const ULONG *tileMask, struct RastPort *rp);
Tile *checkCollision(Box *collisionObject);
TileDescription *getTileDescription(int tileNumber);
void destroyTile(Tile *tile);
void damageTile(Tile *tile, int damageAmount, UBYTE direction);
void updateAdjacentTileDamage(int col, int row);
int getRubbleBaseTile();

#endif /* _TILES_H_ */

