/**
 * ============================================================================
 *  Crusader - Computer opponent ("AI") for the castle paddles
 * ============================================================================
 *
 * Overview
 * --------
 * computerMove(castle) is called once per frame for every computer controlled
 * castle and returns a virtual joystick state (see ai.h for how that state is
 * consumed). The decision is made by a simple priority pipeline - the first
 * stage that "takes control" decides the output for this frame:
 *
 *   1. Pincer tactic     Both upper castles each hold a ball: they line up and
 *                        fire a coordinated double attack on a lower castle.
 *   2. Holding a ball    Keep it (damaging the enemy), wander, stall, or shoot.
 *   3. Mirror a holder   A neighbouring castle holds a ball and aims at us:
 *                        place the shield in its line of fire.
 *   4. Intercept         Track the most dangerous free ball approaching us.
 *   5. Return home       Park the paddle next to the castle corner.
 *
 * FIRE is held in every stage except when deliberately shooting. Holding FIRE
 * means that any ball touching the shield is caught automatically.
 *
 * Coordinate conventions
 * ----------------------
 *  - Ball positions are the top-left corner of the 32x32 ball BOB; the visible
 *    ball/collision core is roughly at +10..+22 in both directions.
 *  - Paddle positions (castle->posX/posY) are the top-left of the 16x16 shield
 *    BOB; the shield itself covers about +2..+13 (x) and +4..+15 (y).
 *  - All zone tests are written in a *castle relative* way ("distance from my
 *    own screen side", "moving towards me") so one implementation serves all
 *    four corners. See ballDistX()/ballDistY()/ballSpeedTowardsX/Y().
 *
 * Extending the AI
 * ----------------
 *  - Per-castle personality lives in aiProfiles[] (release/stall behaviour).
 *  - Reaction zones and offsets are the AI_* constants below.
 *  - To add a smarter interception (e.g. predicting where a ball crosses the
 *    rail, including wall bounces), replace findThreat(); everything else
 *    only needs a target rail position.
 *  - New tactics can be added as an additional stage in computerMove().
 */

#include <stdio.h>
#include "ai.h"
#include "system.h"
#include "castle.h"
#include "ball.h"
#include "joystick.h"
#include "game.h"

/* ========================================================================== */
/*  Tuning constants                                                          */
/* ========================================================================== */

/** Default stall length in frames (also the value 'level' is reset to). */
#define AI_DEFAULT_LEVEL         130

/** Rail positions closer than this to the target count as "arrived". Paddles
 *  move 2 units per frame, so a dead band avoids left/right jitter. */
#define AI_DEADBAND              2

/** Rail positions kept clear of the corner when targeting a specific arm,
 *  so the paddle does not flip back and forth between both arms. */
#define AI_CORNER_MARGIN         4

/** Home (idle) position: this many rail units from the corner, on the
 *  horizontal arm. */
#define AI_HOME_CORNER_OFFSET    6

/** Offsets that align the shield centre with the ball centre. */
#define AI_SHIELD_ALIGN_X        8
#define AI_SHIELD_ALIGN_Y        6

/** Emergency release threshold: if holding a ball while another free ball
 *  will arrive within this many frames, immediately fire to defend. */
#define AI_EMERGENCY_THREAT_TIME 18

/** Horizontal clearance (pixels) within which a vertical neighbour's shield
 *  is considered to be blocking a straight shot. */
#define AI_MIRROR_BLOCK_MARGIN   22

/** Alignment tolerance (pixels) for sniping a breached wall column. */
#define AI_SNIPE_TOLERANCE       10

/** Column threat: ball is within this many pixels of our vertical screen side
 *  and flies vertically towards us -> defend with the horizontal arm. */
#define AI_COLUMN_ZONE           100
/** ... but only react once the ball is closer than (resolutionY - this). */
#define AI_COLUMN_FAR_MARGIN     80

/** Row threat: ball is within this many pixels of our horizontal screen side
 *  and flies horizontally towards us -> defend with the vertical arm. */
#define AI_ROW_ZONE              66
/** ... but only react once the ball is closer than this horizontally. */
#define AI_ROW_REACT_DISTANCE    196

/** Bomb chance on release: 1 in (AI_BOMB_DICE + 1). */
#define AI_BOMB_DICE             10

/** Pincer tactic: shield X positions on the horizontal arm. */
#define AI_PINCER_UL_SHOOT_X     90   /* upper left shoots at lower right   */
#define AI_PINCER_UR_WAIT_X      300  /* upper right waits at far right     */
#define AI_PINCER_UR_SHOOT_X     209  /* upper right shoots at lower left   */
#define AI_PINCER_UL_WAIT_X      4    /* upper left waits at far left       */
/** Tolerance (rail units) for "in position" during the pincer. */
#define AI_PINCER_TOLERANCE      4
/** Follower fires at the latest this many frames after the shooter. */
#define AI_PINCER_TIMEOUT        250

/* ========================================================================== */
/*  Per-castle personality                                                    */
/* ========================================================================== */

/**
 * Behaviour while holding a ball. Every frame a die rnd(releaseDice) is rolled
 * (result 0..releaseDice):
 *   0          shoot straight
 *   1          shoot with RIGHT
 *   2          shoot with LEFT
 *   3          start a stall of 'level' frames (only if canStall and two balls
 *              are in play)
 *   otherwise  keep holding and wander: RIGHT if roll < wanderRightBelow,
 *              else LEFT.
 * A larger releaseDice therefore means the castle holds balls longer.
 */
typedef struct AiProfile {
	short releaseDice;
	short wanderRightBelow;
	BOOL  canStall;
	BOOL  canPincer;   /* may take part in the upper-castle pincer tactic */
} AiProfile;

static const AiProfile aiProfiles[4] = {
	/* CASTLE_LOWER_LEFT  (normally human) */ { 10, 6,  TRUE,  FALSE },
	/* CASTLE_LOWER_RIGHT                  */ { 15, 9,  FALSE, FALSE },
	/* CASTLE_UPPER_LEFT                   */ { 10, 11, TRUE,  TRUE  },
	/* CASTLE_UPPER_RIGHT                  */ { 10, 7,  TRUE,  TRUE  },
};

/* ========================================================================== */
/*  State                                                                     */
/* ========================================================================== */

short level = AI_DEFAULT_LEVEL;
BOOL aiBombRequest[4];

/** Remaining stall frames per castle (castle keeps holding while > 0). */
static short stallTimer[4];

/** Dynamic wander direction per castle (+1 = right / towards maxPos, -1 = left / towards minPos). */
static short wanderDir[4];

/** Number of consecutive frames castle c has held its current ball. */
static short holdFrames[4];

/** Per-castle frame counter used to give Stage 1 AI human-like paddle agility. */
static UBYTE aiInterceptTick[4];

/** Last release direction (-1, 0, +1) used by each castle. */
static short lastShotDir[4];

/** Pair-rally loop detector: tracks consecutive exchanges between the same two castles. */
static short lastShooter = CASTLE_NONE;
static short prevShooter = CASTLE_NONE;
static short pairRallyCount = 0;

typedef enum PincerPhase {
	PINCER_IDLE,            /* no tactic running                              */
	PINCER_POSITIONING,     /* both castles move to their slots, holding      */
	PINCER_SHOOTER_FIRED    /* shooter has fired, follower waits to fire      */
} PincerPhase;

/**
 * Coordinated double attack of both upper castles on one lower castle.
 * The "shooter" fires diagonally at the target, the "follower" waits until
 * that ball has crossed the middle of the screen and then fires straight down,
 * so two balls arrive at the target from different angles.
 */
static struct {
	PincerPhase phase;
	short target;        /* CASTLE_LOWER_LEFT or CASTLE_LOWER_RIGHT */
	short shooter;       /* castle number                           */
	short follower;      /* castle number                           */
	short shooterBall;   /* index into ball[] fired by the shooter  */
	short timer;         /* frames since the shooter fired          */
} pincer;

/* ========================================================================== */
/*  Small helpers                                                             */
/* ========================================================================== */

static inline BOOL isLeftCastle(short c) {
	return c == CASTLE_UPPER_LEFT || c == CASTLE_LOWER_LEFT;
}

/**
 * Progressive AI skill tier:
 *   0 = Stage 1 (roundNo == 0): approachable opening stage — no holder
 *       mirroring, no breach camping/sniping, direct ball tracking (no lead
 *       or bank-shot prediction), shorter reaction range, fewer bombs.
 *   1 = Stage 2 (roundNo == 1): gentle step up — guards own damaged wall when
 *       idle, half-lead ball tracking (no wide pre-reaction or bank folding),
 *       modest reaction range, no holder mirroring or breach sniping.
 *   2 = Stage 3 (roundNo == 2): intermediate — mirrors holders, guards and
 *       snipes breaches, full linear lead prediction (still vulnerable to bank
 *       shots), moderate bomb rate.
 *   3 = Stage 4+ (roundNo >= 3) & demo mode: full tactical AI — 1-bounce bank
 *       prediction, anti-mirroring feints, full reaction range.
 */
static inline short aiSkillTier(void) {
	if (demoModeActive || roundNo >= 3) return 3;
	if (roundNo <= 0) return 0;
	return roundNo;
}

static inline BOOL isTopCastle(short c) {
	return c == CASTLE_UPPER_LEFT || c == CASTLE_UPPER_RIGHT;
}

/** Castle on the same screen side (left/right), other row. */
static inline short verticalNeighbour(short c) {
	switch (c) {
	case CASTLE_UPPER_LEFT:  return CASTLE_LOWER_LEFT;
	case CASTLE_LOWER_LEFT:  return CASTLE_UPPER_LEFT;
	case CASTLE_UPPER_RIGHT: return CASTLE_LOWER_RIGHT;
	default:                 return CASTLE_UPPER_RIGHT;
	}
}

/** Castle in the same row (top/bottom), other side. */
static inline short horizontalNeighbour(short c) {
	switch (c) {
	case CASTLE_UPPER_LEFT:  return CASTLE_UPPER_RIGHT;
	case CASTLE_UPPER_RIGHT: return CASTLE_UPPER_LEFT;
	case CASTLE_LOWER_LEFT:  return CASTLE_LOWER_RIGHT;
	default:                 return CASTLE_LOWER_LEFT;
	}
}

static inline BOOL isComputer(short c) {
	InputType t = castles[c].inputType;
	return t == Computer2 || t == Computer3 || t == Computer4;
}

static inline short activeCastleCount(void) {
	short count = 0;
	for (short i = 0; i < 4; i++) {
		if (!castles[i].isDestroyed) count++;
	}
	return count;
}

/** Ball index i is currently part of the game (ballinplay = last index). */
static inline BOOL isBallActive(short i) {
	return i <= ballinplay;
}

/** Returns the index of the ball held by castle c, or -1. */
static short heldBall(short c) {
	for (short i = 0; i < NUMBER_OF_BALLS; i++) {
		if (isBallActive(i) && ball[i].hold == c) {
			return i;
		}
	}
	return -1;
}

/** Horizontal distance of a ball from castle c's own vertical screen side. */
static inline short ballDistX(short c, const struct Ball *b) {
	return isLeftCastle(c) ? b->posX : (short)(resolutionX - BALL_WIDTH - b->posX);
}

/** Vertical distance of a ball from castle c's own horizontal screen side. */
static inline short ballDistY(short c, const struct Ball *b) {
	return isTopCastle(c) ? b->posY : (short)(resolutionY - BALL_HEIGHT - b->posY);
}

/** > 0 if the ball moves horizontally towards castle c's side. */
static inline short ballSpeedTowardsX(short c, const struct Ball *b) {
	return isLeftCastle(c) ? -b->velocityX : b->velocityX;
}

/** > 0 if the ball moves vertically towards castle c's side. */
static inline short ballSpeedTowardsY(short c, const struct Ball *b) {
	return isTopCastle(c) ? -b->velocityY : b->velocityY;
}

/* ========================================================================== */
/*  Rail geometry                                                             */
/* ========================================================================== */
/*
 * Rail layout per castle (pos 0 .. length, corner at pos == edge):
 *   left castles : pos < edge = horizontal arm, pos > edge = vertical arm
 *   right castles: pos < edge = vertical arm,   pos > edge = horizontal arm
 * Horizontal arm: posX = xOffset + pos
 * Vertical arm  : posY = yOffset + pos      (yOffset >= 0)
 *                 posY = -yOffset - pos     (yOffset <  0)
 * (see calculatePaddlePosition() in castle.c)
 */

/** Clamps a rail position into the given arm, keeping clear of the corner. */
static short clampToArm(short c, short pos, PaddleAxis arm) {
	const struct Axises *a = &castles[c].axises;
	BOOL horizontalIsLow = isLeftCastle(c);
	BOOL lowArm = (arm == Horizontal) ? horizontalIsLow : !horizontalIsLow;
	short lo = lowArm ? 0 : (short)(a->edge + AI_CORNER_MARGIN);
	short hi = lowArm ? (short)(a->edge - AI_CORNER_MARGIN) : a->length;
	if (pos < lo) return lo;
	if (pos > hi) return hi;
	return pos;
}

/** Rail position on the horizontal arm where the paddle has posX == x. */
static short railPosForX(short c, short x) {
	return clampToArm(c, (short)(x - castles[c].axises.xOffset), Horizontal);
}

/** Rail position on the vertical arm where the paddle has posY == y. */
static short railPosForY(short c, short y) {
	short pos;
	const struct Axises *a = &castles[c].axises;
	switch (c) {
	case CASTLE_LOWER_LEFT:
		pos = (short)(a->edge + (y - a->yAxis));
		break;
	case CASTLE_UPPER_LEFT:
		pos = (short)(a->edge + (a->yAxis - y));
		break;
	case CASTLE_LOWER_RIGHT:
		pos = (short)(a->edge - (y - a->yAxis));
		break;
	case CASTLE_UPPER_RIGHT:
		pos = (short)(a->edge - (a->yAxis - y));
		break;
	default:
		pos = a->edge;
		break;
	}
	return clampToArm(c, pos, Vertical);
}

/**
 * Inspects a castle's defensive walls in playFieldTiles[] and finds the weakest
 * (lowest remaining health / breached) wall segment.
 * Returns the lowest combined column/row health score (0 = full breach,
 * 2*MAX_TILE_HEALTH = intact). Sets *outOnHorizontal, *outPixelX, *outPixelY
 * to the center of that weak segment.
 */
static short findWeakestWall(short target, BOOL *outOnHorizontal, short *outPixelX, short *outPixelY) {
	short maxCols = resolutionX / 16;
	short maxRows = resolutionY / 16;
	BOOL left = isLeftCastle(target);
	BOOL top  = isTopCastle(target);

	short bestScore = 2 * MAX_TILE_HEALTH + 1;
	BOOL bestHoriz = TRUE;
	short bestX = left ? 48 : (short)(resolutionX - 48);
	short bestY = top  ? 48 : (short)(resolutionY - 48);

	/* 1. Scan horizontal wall (2 brick rows thick) */
	short hColStart = left ? 0 : (short)(maxCols - 6);
	short hColEnd   = left ? 5 : (short)(maxCols - 1);
	short hRowA     = top  ? 2 : (short)(maxRows - 4);
	short hRowB     = top  ? 3 : (short)(maxRows - 3);

	for (short col = hColStart; col <= hColEnd; col++) {
		short h = (short)(playFieldTiles[hRowA][col].health + playFieldTiles[hRowB][col].health);
		/* Prioritize columns directly protecting the inner sanctum */
		BOOL sanctumCol = left ? (col <= 2) : (col >= maxCols - 3);
		short score = (h < 2 * MAX_TILE_HEALTH && sanctumCol) ? (short)(h - 10) : h;
		if (score < bestScore) {
			bestScore = score;
			bestHoriz = TRUE;
			bestX = (short)(col * 16 + 8);
			bestY = (short)(hRowA * 16 + 8);
		}
	}

	/* 2. Scan vertical wall (2 brick columns thick) */
	short vRowStart = top  ? 0 : (short)(maxRows - 4);
	short vRowEnd   = top  ? 3 : (short)(maxRows - 1);
	short vColA     = left ? 3 : (short)(maxCols - 6);
	short vColB     = left ? 4 : (short)(maxCols - 5);

	for (short row = vRowStart; row <= vRowEnd; row++) {
		short h = (short)(playFieldTiles[row][vColA].health + playFieldTiles[row][vColB].health);
		BOOL sanctumRow = top ? (row <= 1) : (row >= maxRows - 2);
		short score = (h < 2 * MAX_TILE_HEALTH && sanctumRow) ? (short)(h - 10) : h;
		if (score < bestScore) {
			bestScore = score;
			bestHoriz = FALSE;
			bestX = (short)(vColA * 16 + 8);
			bestY = (short)(row * 16 + 8);
		}
	}

	if (outOnHorizontal) *outOnHorizontal = bestHoriz;
	if (outPixelX) *outPixelX = bestX;
	if (outPixelY) *outPixelY = bestY;
	return bestScore;
}

/** Idle position: on Stage 2+ guard our own weakest/breached wall if damaged;
 *  otherwise (and always on Stage 1) park on the horizontal arm close to the corner. */
static short railPosHome(short c) {
	if (aiSkillTier() >= 1) {
		BOOL weakHoriz = TRUE;
		short weakX = 0, weakY = 0;
		short weakScore = findWeakestWall(c, &weakHoriz, &weakX, &weakY);

		if (weakScore < 2 * MAX_TILE_HEALTH) {
			if (weakHoriz) {
				return railPosForX(c, (short)(weakX - AI_SHIELD_ALIGN_X));
			} else {
				return railPosForY(c, (short)(weakY - AI_SHIELD_ALIGN_Y));
			}
		}
	}

	const struct Axises *a = &castles[c].axises;
	short pos = isLeftCastle(c) ? (short)(a->edge - AI_HOME_CORNER_OFFSET)
	                            : (short)(a->edge + AI_HOME_CORNER_OFFSET);
	return clampToArm(c, pos, Horizontal);
}

/** Presses RIGHT/LEFT to move castle c towards targetPos (keeps other bits). */
static BYTE steerTo(short c, short targetPos, BYTE joy) {
	short diff = targetPos - castles[c].axises.pos;
	if (diff > AI_DEADBAND)  return pressRight(joy);
	if (diff < -AI_DEADBAND) return pressLeft(joy);
	return joy;
}

static inline BOOL isAt(short c, short targetPos, short tolerance) {
	short diff = targetPos - castles[c].axises.pos;
	return diff >= -tolerance && diff <= tolerance;
}

/* ========================================================================== */
/*  Shooting                                                                  */
/* ========================================================================== */

/**
 * Builds the joystick state for releasing the held ball. FIRE is cleared;
 * dir < 0 = LEFT, dir > 0 = RIGHT, 0 = straight (Holdball() requires the
 * state to be exactly 0 for a straight shot). May request a bomb.
 */
static BYTE shoot(short c, short dir, BOOL allowBomb) {
	if (c == prevShooter && lastShooter != CASTLE_NONE && lastShooter != c) {
		pairRallyCount++;
	} else if (c != lastShooter) {
		pairRallyCount = 0;
	}
	prevShooter = lastShooter;
	lastShooter = c;
	lastShotDir[c] = dir;
	holdFrames[c] = 0;

	short tier = aiSkillTier();
	short bombDice = (tier == 0) ? 24 : ((tier == 1) ? 20 : ((tier == 2) ? 14 : AI_BOMB_DICE));
	if (allowBomb && rnd(bombDice) == 0) {
		aiBombRequest[c] = TRUE;
	}
	if (dir < 0) return pressLeft(0);
	if (dir > 0) return pressRight(0);
	return 0;
}

/* ========================================================================== */
/*  Stage 1: Pincer tactic (upper castles only)                               */
/* ========================================================================== */

static void pincerAbort(void) {
	pincer.phase = PINCER_IDLE;
}

/** Starts the pincer if both upper castles are computers holding one ball each. */
static void pincerTryStart(void) {
	if (pincer.phase != PINCER_IDLE) return;

	const short ul = CASTLE_UPPER_LEFT, ur = CASTLE_UPPER_RIGHT;
	if (castles[ul].isDestroyed || castles[ur].isDestroyed) return;
	if (!isComputer(ul) || !isComputer(ur)) return;
	if (!aiProfiles[ul].canPincer || !aiProfiles[ur].canPincer) return;

	short ulBall = heldBall(ul);
	short urBall = heldBall(ur);
	if (ulBall < 0 || urBall < 0) return;

	BOOL llAlive = !castles[CASTLE_LOWER_LEFT].isDestroyed;
	BOOL lrAlive = !castles[CASTLE_LOWER_RIGHT].isDestroyed;
	if (llAlive && lrAlive) {
		pincer.target = rnd(1) ? CASTLE_LOWER_LEFT : CASTLE_LOWER_RIGHT;
	} else if (llAlive) {
		pincer.target = CASTLE_LOWER_LEFT;
	} else if (lrAlive) {
		pincer.target = CASTLE_LOWER_RIGHT;
	} else {
		return;
	}

	/* The castle diagonally opposite the target shoots first (diagonal
	 * shot), the castle above the target follows with a straight shot. */
	if (pincer.target == CASTLE_LOWER_LEFT) {
		pincer.shooter = ur;  pincer.follower = ul;  pincer.shooterBall = urBall;
	} else {
		pincer.shooter = ul;  pincer.follower = ur;  pincer.shooterBall = ulBall;
	}
	pincer.timer = 0;
	pincer.phase = PINCER_POSITIONING;
	stallTimer[ul] = 0;
	stallTimer[ur] = 0;
}

/** Slot (rail position) castle c moves to during the pincer. */
static short pincerSlot(short c) {
	short x;
	if (pincer.target == CASTLE_LOWER_LEFT) {
		x = (c == CASTLE_UPPER_RIGHT) ? AI_PINCER_UR_SHOOT_X : AI_PINCER_UL_WAIT_X;
	} else {
		x = (c == CASTLE_UPPER_LEFT) ? AI_PINCER_UL_SHOOT_X : AI_PINCER_UR_WAIT_X;
	}
	return railPosForX(c, x);
}

/**
 * Runs the pincer for castle c. Returns TRUE and sets *joy if the tactic
 * controls this castle in the current frame.
 */
static BOOL pincerControl(short c, BYTE *joy) {
	if (pincer.phase == PINCER_IDLE) return FALSE;
	if (c != pincer.shooter && c != pincer.follower) return FALSE;

	/* Abort if a participant or the target is gone. */
	if (castles[pincer.shooter].isDestroyed || castles[pincer.follower].isDestroyed ||
	    castles[pincer.target].isDestroyed || heldBall(pincer.follower) < 0) {
		pincerAbort();
		return FALSE;
	}

	if (pincer.phase == PINCER_POSITIONING) {
		if (heldBall(pincer.shooter) < 0) {   /* lost the ball somehow */
			pincerAbort();
			return FALSE;
		}
		BOOL shooterReady  = isAt(pincer.shooter,  pincerSlot(pincer.shooter),  AI_PINCER_TOLERANCE);
		BOOL followerReady = isAt(pincer.follower, pincerSlot(pincer.follower), AI_PINCER_TOLERANCE);

		if (c == pincer.shooter && shooterReady && followerReady) {
			/* Fire diagonally towards the target castle. */
			*joy = shoot(c, isLeftCastle(pincer.target) ? -1 : 1, FALSE);
			pincer.phase = PINCER_SHOOTER_FIRED;
			pincer.timer = 0;
			return TRUE;
		}
		*joy = steerTo(c, pincerSlot(c), pressFire(0));
		return TRUE;
	}

	/* PINCER_SHOOTER_FIRED: the shooter is free again (normal AI). */
	if (c != pincer.follower) return FALSE;

	pincer.timer++;
	if (ball[pincer.shooterBall].posY > resolutionY / 2 || pincer.timer > AI_PINCER_TIMEOUT) {
		*joy = shoot(c, 0, FALSE);   /* straight down */
		pincerAbort();
		return TRUE;
	}
	*joy = steerTo(c, pincerSlot(c), pressFire(0));
	return TRUE;
}

/* ========================================================================== */
/*  Stage 2: Holding a ball                                                   */
/* ========================================================================== */

/**
 * Wanders smoothly back and forth along the horizontal arm while holding a ball.
 */
static BYTE wanderArm(short c, BYTE joy) {
	const struct Castle *castle = &castles[c];
	const struct Axises *a = &castle->axises;

	/* If on the vertical arm, move towards home to get onto the horizontal arm first. */
	if (castle->actualAxis == Vertical) {
		return steerTo(c, railPosHome(c), joy);
	}

	short minPos = clampToArm(c, 0, Horizontal);
	short maxPos = clampToArm(c, a->length, Horizontal);

	if (wanderDir[c] == 0) {
		wanderDir[c] = (rnd(1) == 0) ? -1 : 1;
	}

	if (castle->axises.pos <= minPos + AI_DEADBAND) {
		wanderDir[c] = 1;
	} else if (castle->axises.pos >= maxPos - AI_DEADBAND) {
		wanderDir[c] = -1;
	} else if (rnd(50) == 0) {
		wanderDir[c] = -wanderDir[c];
	}

	short targetPos = (wanderDir[c] > 0) ? maxPos : minPos;
	return steerTo(c, targetPos, joy);
}

/* Forward declaration so holdBall() can react to a second incoming ball. */
static BOOL findThreat(short c, short *targetPos, short *outBestTime);

/**
 * Behaviour while castle c holds a ball: emergency defense, breach sniping,
 * anti-mirroring feints, stalling, wandering, or shooting.
 */
static BYTE holdBall(short c) {
	const AiProfile *p = &aiProfiles[c];
	const struct Castle *castle = &castles[c];
	BYTE joy = pressFire(0);

	holdFrames[c]++;

	/* Emergency release: if a second free ball is about to hit our castle,
	 * immediately fire the held ball so we can defend on the next frame. */
	if (ballinplay >= 1) {
		short threatPos = 0;
		short threatTime = 999;
		if (findThreat(c, &threatPos, &threatTime) && threatTime <= AI_EMERGENCY_THREAT_TIME) {
			stallTimer[c] = 0;
			short inwardDir = isLeftCastle(c) ? 1 : -1;
			return shoot(c, (castle->actualAxis == Horizontal) ? inwardDir : 0, TRUE);
		}
	}

	/* Stalling: keep holding the ball and wander dynamically along the arm. */
	if (stallTimer[c] > 0) {
		stallTimer[c]--;
		return wanderArm(c, joy);
	}

	/* In demo mode, break repetitive back-and-forth rallies between two castles:
	 * reposition along the horizontal arm for a moment, then fire diagonally
	 * in a different direction than the castle's previous shot. */
	if (demoModeActive && pairRallyCount >= 2) {
		if (holdFrames[c] < 12 || castle->actualAxis == Vertical) {
			return wanderArm(c, joy);
		}
		short dir = (lastShotDir[c] > 0) ? -1 : 1;
		BYTE res = shoot(c, dir, TRUE);
		pairRallyCount = 0;
		return res;
	}

	/* Faster release in demo mode to keep gameplay active and avoid stalling,
	 * while still allowing brief wandering so shots come from varied positions. */
	short tier = aiSkillTier();
	short releaseDice = demoModeActive ? 8 : ((tier == 0) ? 7 : p->releaseDice);

	short roll = rnd(releaseDice);

	/* On the vertical arm: on Stage 3+ check if horizontal neighbour has an
	 * unguarded vertical breach to snipe; otherwise shoot or round the corner. */
	if (castle->actualAxis == Vertical) {
		short hn = horizontalNeighbour(c);
		if (tier >= 2 && !castles[hn].isDestroyed) {
			BOOL weakHoriz = TRUE;
			short weakX = 0, weakY = 0;
			short weakScore = findWeakestWall(hn, &weakHoriz, &weakX, &weakY);
			short targetY = (short)(weakY - AI_SHIELD_ALIGN_Y);
			short diffY = castle->posY - targetY;
			if (diffY < 0) diffY = -diffY;
			short shieldDiffY = castles[hn].posY - castle->posY;
			if (shieldDiffY < 0) shieldDiffY = -shieldDiffY;
			BOOL hnBlocking = (castles[hn].actualAxis == Vertical && shieldDiffY < AI_MIRROR_BLOCK_MARGIN);

			if (!weakHoriz && weakScore < MAX_TILE_HEALTH && diffY <= AI_SNIPE_TOLERANCE && !hnBlocking && holdFrames[c] >= 4) {
				return shoot(c, 0, TRUE);
			}
		}
		if (demoModeActive) {
			if (roll == 0) {
				short dir = (rnd(1) == 0) ? -1 : 1;
				return shoot(c, dir, TRUE);
			}
			return steerTo(c, railPosHome(c), joy);
		}
		if (roll == 0) {
			return shoot(c, 0, TRUE);
		}
		return steerTo(c, railPosHome(c), joy);
	}

	/* Horizontal arm tactical targeting against our vertical neighbour */
	short vn = verticalNeighbour(c);
	short inwardDir = isLeftCastle(c) ? 1 : -1;
	short bankDir   = isLeftCastle(c) ? -1 : 1;
	BOOL vnAlive    = !castles[vn].isDestroyed;
	BOOL vnMirroring = FALSE;

	if (vnAlive && tier >= 2) {
		short shieldDiffX = castles[vn].posX - castle->posX;
		if (shieldDiffX < 0) shieldDiffX = -shieldDiffX;
		vnMirroring = (castles[vn].actualAxis == Horizontal && shieldDiffX < AI_MIRROR_BLOCK_MARGIN);

		/* Check if vertical neighbour has a horizontal breach or weakened wall */
		BOOL weakHoriz = TRUE;
		short weakX = 0, weakY = 0;
		short weakScore = findWeakestWall(vn, &weakHoriz, &weakX, &weakY);

		if (weakHoriz && weakScore < 2 * MAX_TILE_HEALTH) {
			short snipeX = (short)(weakX - AI_SHIELD_ALIGN_X);
			short diffX = castle->posX - snipeX;
			if (diffX < 0) diffX = -diffX;

			/* If lined up with the breach and unblocked, snipe immediately! */
			if (diffX <= AI_SNIPE_TOLERANCE && !vnMirroring && holdFrames[c] >= 4) {
				return shoot(c, 0, TRUE);
			}

			/* Steer toward the breach for a brief aim window before releasing */
			if (!vnMirroring && holdFrames[c] < 24) {
				return steerTo(c, railPosForX(c, snipeX), joy);
			}
		}

		/* Anti-mirroring feint (Stage 4+ / demo): if the opponent is mirroring our
		 * straight lane, release diagonally / bank off the side wall instead of
		 * firing straight into their waiting shield. */
		if (tier >= 3 && vnMirroring && holdFrames[c] >= 6) {
			if (roll == 0) {
				return shoot(c, (rnd(2) == 0) ? bankDir : inwardDir, TRUE);
			}
		}
	}

	switch (roll) {
	case 0:
		/* Don't fire straight into a destroyed neighbour or a mirroring shield */
		if (!vnAlive) {
			return shoot(c, inwardDir, TRUE);
		}
		if (vnMirroring) {
			return shoot(c, (rnd(1) == 0) ? inwardDir : bankDir, TRUE);
		}
		return shoot(c, 0, TRUE);
	case 1: return shoot(c, 1, TRUE);
	case 2: return shoot(c, -1, TRUE);
	case 3:
		if (!demoModeActive && p->canStall && ballinplay >= 1) {
			stallTimer[c] = level;
			return wanderArm(c, joy);
		}
		if (demoModeActive) {
			break; /* keep wandering instead of biasing towards straight shots */
		}
		return shoot(c, vnAlive && !vnMirroring ? 0 : inwardDir, TRUE);
	default:
		break;
	}

	/* Keep holding and wander dynamically along the horizontal arm. */
	return wanderArm(c, joy);
}

/* ========================================================================== */
/*  Stage 3: Mirror a neighbour that holds a ball                             */
/* ========================================================================== */

/**
 * A ball held by a neighbouring castle will be shot along that paddle's
 * line: straight vertically from a horizontal arm, straight horizontally
 * from a vertical arm. Put our shield into that line.
 */
static BOOL mirrorHolder(short c, BYTE *joy) {
	short vn = verticalNeighbour(c);
	if (!castles[vn].isDestroyed && heldBall(vn) >= 0 &&
	    castles[vn].actualAxis == Horizontal) {
		*joy = steerTo(c, railPosForX(c, castles[vn].posX), *joy);
		return TRUE;
	}

	short hn = horizontalNeighbour(c);
	if (!castles[hn].isDestroyed && heldBall(hn) >= 0 &&
	    castles[hn].actualAxis == Vertical) {
		*joy = steerTo(c, railPosForY(c, castles[hn].posY), *joy);
		return TRUE;
	}
	return FALSE;
}

/* ========================================================================== */
/*  Stage 4: Intercept incoming balls                                         */
/* ========================================================================== */

/**
 * Folds a projected coordinate once across [minBound, maxBound] to predict
 * single-bounce bank shots off the arena edges.
 */
static short foldWallBounce(short coord, short minBound, short maxBound) {
	if (coord < minBound) {
		coord = (short)(2 * minBound - coord);
		if (coord > maxBound) coord = maxBound;
	} else if (coord > maxBound) {
		coord = (short)(2 * maxBound - coord);
		if (coord < minBound) coord = minBound;
	}
	return coord;
}

/**
 * Finds the most dangerous free ball for castle c and the rail position to
 * block it. Returns FALSE if no ball is a threat.
 *
 * Uses one-bounce wall prediction for bank shots and ranks multiple threats by
 * effective time-to-impact (accounting for double-speed thrown fireballs where
 * b->release == 1).
 */
static BOOL findThreat(short c, short *targetPos, short *outBestTime) {
	short bestTime = 0x7fff;
	short bestDist = 0x7fff;
	BOOL found = FALSE;

	short tier = aiSkillTier();
	short rowReactDist = (tier == 0) ? 108
	                   : ((tier == 1) ? 158
	                   : ((tier == 2) ? 175 : AI_ROW_REACT_DISTANCE));
	short colMaxDy     = (tier == 0) ? 96
	                   : ((tier == 1) ? (short)(resolutionY / 2 + 16)
	                   : ((tier == 2) ? (short)(resolutionY - AI_COLUMN_FAR_MARGIN - 12)
	                                  : (short)(resolutionY - AI_COLUMN_FAR_MARGIN)));
	short colZone = AI_COLUMN_ZONE;

	for (short i = 0; i < NUMBER_OF_BALLS; i++) {
		const struct Ball *b = &ball[i];
		if (!isBallActive(i) || b->hold != CASTLE_NONE) continue;

		short dx = ballDistX(c, b);
		short dy = ballDistY(c, b);
		short pos;

		BOOL headingY = (ballSpeedTowardsY(c, b) > 0);
		BOOL headingX = (ballSpeedTowardsX(c, b) > 0);

		if (!headingY && !headingX) continue;

		/* Double-speed thrown fireballs (release == 1) step twice per frame */
		short speedMult = (b->release == 1) ? 2 : 1;
		short absVx = (b->velocityX < 0) ? (short)(-b->velocityX) : b->velocityX;
		short absVy = (b->velocityY < 0) ? (short)(-b->velocityY) : b->velocityY;
		short effVx = (short)(absVx * speedMult);
		short effVy = (short)(absVy * speedMult);

		/* Calculate arrival times and rail intercept coordinates:
		 *   Tier 0 (Stage 1): direct ball tracking (no lead or bank prediction)
		 *   Tier 1 (Stage 2): half-lead projection (no wide zone or bank folding)
		 *   Tier 2 (Stage 3): full linear lead projection (no bank-shot folding)
		 *   Tier 3 (Stage 4+ / demo): full lead + 1-bounce bank prediction */
		short railY = castles[c].axises.yAxis;
		short distY = (railY > b->posY) ? (short)(railY - b->posY) : (short)(b->posY - railY);
		short predX = (short)(b->posX + AI_SHIELD_ALIGN_X);
		if (tier >= 1 && absVy != 0) {
			short leadX = (short)((b->velocityX * distY) / absVy);
			if (tier == 1) leadX = (short)(leadX / 2);
			predX = (short)(predX + leadX);
			if (tier >= 3) {
				predX = foldWallBounce(predX, 16, (short)(resolutionX - 16));
			}
		}

		short railX = castles[c].axises.xAxis;
		short distX = (railX > b->posX) ? (short)(railX - b->posX) : (short)(b->posX - railX);
		short predY = (short)(b->posY + AI_SHIELD_ALIGN_Y);
		if (tier >= 1 && absVx != 0) {
			short leadY = (short)((b->velocityY * distX) / absVx);
			if (tier == 1) leadY = (short)(leadY / 2);
			predY = (short)(predY + leadY);
			if (tier >= 3) {
				predY = foldWallBounce(predY, 16, (short)(resolutionY - 16));
			}
		}

		/* Effective arrival time (in frames) to each arm */
		short timeY = (headingY && effVy != 0) ? (short)(distY / effVy) : 999;
		short timeX = (headingX && effVx != 0) ? (short)(distX / effVx) : 999;

		BOOL hitHorizontal = headingY && (dy < colMaxDy) &&
		                     ((dx < colZone) || (tier >= 2 && (isLeftCastle(c) ? (predX < 135) : (predX > (short)(resolutionX - 135)))));
		BOOL hitVertical = headingX && (dx < rowReactDist) &&
		                   ((dy < AI_ROW_ZONE) || (tier >= 2 && (isTopCastle(c) ? (predY < 125) : (predY > (short)(resolutionY - 125)))));

		short arrivalTime;
		if (hitHorizontal && hitVertical) {
			/* Ball reaches one arm first */
			if (timeY <= timeX) {
				pos = railPosForX(c, predX);
				arrivalTime = timeY;
			} else {
				pos = railPosForY(c, predY);
				arrivalTime = timeX;
			}
		} else if (hitHorizontal) {
			pos = railPosForX(c, predX);
			arrivalTime = timeY;
		} else if (hitVertical) {
			pos = railPosForY(c, predY);
			arrivalTime = timeX;
		} else {
			continue;
		}

		short dist = (short)(dx + dy);
		if (arrivalTime < bestTime || (arrivalTime == bestTime && dist < bestDist)) {
			bestTime = arrivalTime;
			bestDist = dist;
			*targetPos = pos;
			found = TRUE;
		}
	}

	if (found && outBestTime) {
		*outBestTime = bestTime;
	}
	return found;
}

/* ========================================================================== */
/*  Main entry points                                                         */
/* ========================================================================== */

BYTE computerMove(short c) {
	if (c < 0 || c > 3 || castles[c].isDestroyed) {
		return 0;
	}
	aiBombRequest[c] = FALSE;

	/* 1. Coordinated tactic of both upper castles. */
	BYTE joy = 0;
	if (aiProfiles[c].canPincer) {
		pincerTryStart();
		if (pincerControl(c, &joy)) {
			return joy;
		}
	}

	/* 2. We hold a ball ourselves. */
	if (heldBall(c) >= 0) {
		return holdBall(c);
	}
	holdFrames[c] = 0;

	/* From here on FIRE stays pressed to catch any ball touching the shield. */
	joy = pressFire(0);

	/* 3. Block a neighbour that is about to shoot (Stage 3+ / demo). */
	if (aiSkillTier() >= 2 && mirrorHolder(c, &joy)) {
		return joy;
	}

	/* 4. Intercept the most dangerous free ball. */
	short targetPos;
	if (findThreat(c, &targetPos, NULL)) {
		/* Stage 1 (tier 0): throttle intercept steering to 2/3 speed so fast
		 * angled shots can beat the defender and keep Level 1 brisk. */
		if (aiSkillTier() == 0) {
			aiInterceptTick[c]++;
			if ((aiInterceptTick[c] % 3) == 0) {
				return joy;
			}
		}
		return steerTo(c, targetPos, joy);
	}

	/* 5. Nothing to do: park next to the corner. */
	return steerTo(c, railPosHome(c), joy);
}

BYTE computerMoveLowerLeft(void) {
	return computerMove(CASTLE_LOWER_LEFT);
}

BYTE computerMoveLowerRight(void) {
	return computerMove(CASTLE_LOWER_RIGHT);
}

BYTE computerMoveUpperLeft(void) {
	return computerMove(CASTLE_UPPER_LEFT);
}

BYTE computerMoveUpperRight(void) {
	return computerMove(CASTLE_UPPER_RIGHT);
}

void resetAI(void) {
	pincer.phase = PINCER_IDLE;
	lastShooter = CASTLE_NONE;
	prevShooter = CASTLE_NONE;
	pairRallyCount = 0;
	for (short i = 0; i < 4; i++) {
		stallTimer[i] = 0;
		wanderDir[i] = 0;
		holdFrames[i] = 0;
		aiInterceptTick[i] = 0;
		lastShotDir[i] = 0;
		aiBombRequest[i] = FALSE;
	}
	/* 'level' is intentionally NOT reset here: resetGame() calls this at
	 * the start of every round, right after roundWon() raised the level. */
}

void resetAIDifficulty(void) {
	level = AI_DEFAULT_LEVEL;
}
